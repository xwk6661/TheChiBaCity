// Copyright TheChiBaCity. All Rights Reserved.

#include "TCCombatAIComponent.h"
#include "TCTurnManagerSubsystem.h"
#include "TCCombatMovementComponent.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCCombatActionCatalog.h"
#include "TCStatusRuleCatalog.h"
#include "TCServiceRegistry.h"
#include "TCGameplayTags.h"
#include "TCLog.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "Components/CapsuleComponent.h"
#include "Misc/CommandLine.h"
#include "TimerManager.h"

namespace
{
	float ResolveHalfHeight(const AActor* Actor)
	{
		if (const ACharacter* Char = Cast<ACharacter>(Actor))
		{
			if (const UCapsuleComponent* Cap = Char->GetCapsuleComponent())
			{
				return Cap->GetUnscaledCapsuleHalfHeight();
			}
		}
		return 96.f;
	}
}

UTCCombatAIComponent::UTCCombatAIComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTCCombatAIComponent::BeginAITurn(const FTCEntityId& EntityId)
{
	CurrentEntityId = EntityId;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TurnTimer);
		World->GetTimerManager().ClearTimer(PostActionTimer);
		const bool bHeadless = FParse::Param(FCommandLine::Get(), TEXT("nullrhi"));
		// 敌方回合起手：从 0.48s 收紧到 0.26s。原来每回合先空转半秒，
		// 玩家在等一个"什么都没发生"的停顿，是回合制体感发闷的主要来源之一。
		World->GetTimerManager().SetTimer(TurnTimer, this, &UTCCombatAIComponent::ExecuteTurn, bHeadless ? 0.05f : 0.26f, false);
	}
}

void UTCCombatAIComponent::FinishTurnWithBeat(const FTCEntityId& TargetEntityId, FName AttackAbilityId)
{
	UWorld* World = GetWorld();
	UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
	if (!World || !TurnManager || !TurnManager->IsInCombat())
	{
		return;
	}

	if (TargetEntityId.IsValid())
	{
		FTCCombatActionProposal AttackProposal;
		AttackProposal.ActorId = CurrentEntityId;
		AttackProposal.AbilityId = AttackAbilityId;
		AttackProposal.TargetEntityId = TargetEntityId;
		TurnManager->SubmitProposal(AttackProposal, -1);
	}

	if (!TurnManager->IsInCombat())
	{
		return;
	}

	const bool bHeadless = FParse::Param(FCommandLine::Get(), TEXT("nullrhi"));
	if (bHeadless)
	{
		TurnManager->ForceEndActiveTurn();
		return;
	}

	TWeakObjectPtr<UTCTurnManagerSubsystem> WeakTM(TurnManager);
	World->GetTimerManager().ClearTimer(PostActionTimer);
	World->GetTimerManager().SetTimer(PostActionTimer, [WeakTM]()
	{
		if (UTCTurnManagerSubsystem* TM = WeakTM.Get())
		{
			if (TM->IsInCombat())
			{
				TM->ForceEndActiveTurn();
			}
		}
	}, 0.30f, false);
}

void UTCCombatAIComponent::ExecuteTurn()
{
	UWorld* World = GetWorld();
	UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	ITCGridQueryService* Grid = TCGetGridQueryService(this);

	if (!TurnManager || !Registry || !Grid || !TurnManager->IsInCombat())
	{
		return;
	}

	AActor* SelfActor = Registry->FindCharacter(CurrentEntityId);
	const ITCCombatant* SelfCombatant = Cast<ITCCombatant>(SelfActor);
	const UTCAbilitySystemComponent* SelfASC = Registry->FindAbilitySystem(CurrentEntityId);
	const UTCAttributeSet* SelfAttrs = Registry->FindAttributeSet(CurrentEntityId);
	if (!SelfActor || !SelfCombatant)
	{
		return;
	}
	if (UTCStatusRuleCatalog::FindBlockingActionRule(SelfASC))
	{
		TurnManager->ForceEndActiveTurn();
		return;
	}

	const bool bRangedUnit = SelfASC && SelfASC->HasMatchingGameplayTag(TCTags::Combat::Ranged);
	const TArray<FTCCombatActionDef> Actions = UTCCombatActionCatalog::GetActionsForEntity(this, CurrentEntityId);
	const FTCCombatActionDef* PrimaryAttackDef = nullptr;
	int32 PrimaryAttackScore = TNumericLimits<int32>::Lowest();
	for (const FTCCombatActionDef& Def : Actions)
	{
		if (Def.ExecutionKind != ETCAbilityExecutionKind::GasAttack || Def.bRangedAttack != bRangedUnit)
		{
			continue;
		}
		const int32 Score = (Def.HitStatusId.IsNone() ? 0 : 20) + Def.RangeCells;
		if (Score > PrimaryAttackScore)
		{
			PrimaryAttackScore = Score;
			PrimaryAttackDef = &Def;
		}
	}
	for (const FTCCombatActionDef& Def : Actions)
	{
		if (!PrimaryAttackDef && Def.ExecutionKind == ETCAbilityExecutionKind::GasAttack)
		{
			PrimaryAttackDef = &Def;
			break;
		}
	}
	const FName PrimaryAttackId = PrimaryAttackDef ? PrimaryAttackDef->AbilityId : NAME_None;
	const int32 AttackReachCells = PrimaryAttackDef
		? FMath::Max(1, PrimaryAttackDef->RangeCells)
		: (bRangedUnit ? 8 : 1);
	UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>();

	// 自我保全：生命低于 40% 且自身容器里还有治疗药水，用附赠动作自愈。
	// 消耗品经 ResolveItemContainer 从自身容器扣减，不会误用队伍共享背包里的物资。
	if (SelfAttrs && SelfAttrs->GetBonusActionPoints() >= 1.f && SelfAttrs->GetMaxHealth() > 0.f
		&& (SelfAttrs->GetHealth() / SelfAttrs->GetMaxHealth()) <= 0.4f)
	{
		const FName OwnContainer = TurnManager->ResolveItemContainer(CurrentEntityId);
		const FTCCombatActionDef* PotionDef = nullptr;
		for (const FTCCombatActionDef& Def : Actions)
		{
			if (Def.ExecutionKind == ETCAbilityExecutionKind::SelfHeal
				&& !Def.RequiredItemId.IsNone()
				&& Ledger && Ledger->GetItemCount(OwnContainer, Def.RequiredItemId) > 0)
			{
				PotionDef = &Def;
				break;
			}
		}
		if (PotionDef)
		{
			FTCCombatActionProposal PotionProp;
			PotionProp.ActorId = CurrentEntityId;
			PotionProp.AbilityId = PotionDef->AbilityId;
			PotionProp.TargetEntityId = CurrentEntityId;
			TurnManager->SubmitProposal(PotionProp, -1);
		}
	}

	// 选定最优敌对存活目标（优先当前可见或距离最近）
	AActor* BestTarget = nullptr;
	float BestScore = -TNumericLimits<float>::Max();
	const float SelfHalfHeight = ResolveHalfHeight(SelfActor);
	const FVector SelfFoot = SelfActor->GetActorLocation() - FVector(0.f, 0.f, SelfHalfHeight);
	const FTCCellCoord SelfCell = Grid->WorldToCell(SelfFoot);

	for (const FTCInitiativeEntry& Entry : TurnManager->GetInitiativeOrder())
	{
		if (Entry.EntityId == CurrentEntityId || !Entry.bAlive)
		{
			continue;
		}

		AActor* Candidate = Registry->FindCharacter(Entry.EntityId);
		const ITCCombatant* CandidateCombatant = Cast<ITCCombatant>(Candidate);
		if (!Candidate || !CandidateCombatant || !CandidateCombatant->IsCombatAlive())
		{
			continue;
		}

		if (CandidateCombatant->GetFactionTag() == SelfCombatant->GetFactionTag())
		{
			continue;
		}

		const float Distance = FVector::Dist(SelfActor->GetActorLocation(), Candidate->GetActorLocation());
		const FVector CandFoot = Candidate->GetActorLocation() - FVector(0.f, 0.f, ResolveHalfHeight(Candidate));
		const FTCVisionResult Vis = Grid->QueryVisionAndCover(SelfFoot, CandFoot);

		float Score = -Distance * 0.01f;
		if (Vis.bHasLineOfSight && Vis.Cover != ETCCoverLevel::Total)
		{
			Score += 25.f;
		}
		if (Vis.bHighGroundBonus)
		{
			Score += 10.f;
		}
		// 集火：优先攻击已受伤的目标，避免多目标平摊伤害（D&D 里"打残即废"比铺伤害更划算）
		if (const UTCAttributeSet* CandAttrs = Registry->FindAttributeSet(Entry.EntityId))
		{
			const float CandMax = CandAttrs->GetMaxHealth();
			if (CandMax > 0.f)
			{
				Score += (1.f - FMath::Clamp(CandAttrs->GetHealth() / CandMax, 0.f, 1.f)) * 12.f;
			}
		}
		if (Score > BestScore)
		{
			BestScore = Score;
			BestTarget = Candidate;
		}
	}

	// 补刀：只有当没有任何清醒敌对目标处于近战触及内时，才会对「已失败 2 次豁免」的倒地队员补刀。
	// 这条限制避免 AI 在正常交火中舍弃可攻击目标、转而反复鞭尸，保留单人体验的公平性。
	bool bConsciousHostileInReach = false;
	if (SelfCell.IsValid())
	{
		for (const FTCInitiativeEntry& Entry : TurnManager->GetInitiativeOrder())
		{
			if (Entry.EntityId == CurrentEntityId || !Entry.bAlive)
			{
				continue;
			}
			const AActor* Candidate = Registry->FindCharacter(Entry.EntityId);
			const ITCCombatant* CandidateCombatant = Cast<ITCCombatant>(Candidate);
			if (!Candidate || !CandidateCombatant
				|| CandidateCombatant->GetFactionTag() == SelfCombatant->GetFactionTag()
				|| !CandidateCombatant->IsCombatAlive())
			{
				continue;
			}

			const FVector CandidateFoot = Candidate->GetActorLocation() - FVector(0.f, 0.f, ResolveHalfHeight(Candidate));
			const FTCCellCoord CandidateCell = Grid->WorldToCell(CandidateFoot);
			const int32 DistCheb = (CandidateCell.IsValid())
				? FMath::Max(FMath::Abs(SelfCell.X - CandidateCell.X), FMath::Abs(SelfCell.Y - CandidateCell.Y))
				: TNumericLimits<int32>::Max();
			if (DistCheb <= AttackReachCells
				&& Grid->QueryVisionAndCover(SelfFoot, CandidateFoot).bHasLineOfSight)
			{
				bConsciousHostileInReach = true;
				break;
			}
		}
	}

	if (!bRangedUnit && !bConsciousHostileInReach && SelfAttrs && SelfAttrs->GetActionPoints() >= 1.f && SelfCell.IsValid())
	{
		FTCEntityId DownedTargetId;
		float BestDownedDistance = TNumericLimits<float>::Max();
		for (const FTCInitiativeEntry& Entry : TurnManager->GetInitiativeOrder())
		{
			if (Entry.PlayerIndex < 0)
			{
				continue;
			}

			AActor* Candidate = Registry->FindCharacter(Entry.EntityId);
			const ITCCombatant* CandidateCombatant = Cast<ITCCombatant>(Candidate);
			if (!Candidate || !CandidateCombatant
				|| CandidateCombatant->GetFactionTag() == SelfCombatant->GetFactionTag()
				|| CandidateCombatant->GetAssignedPlayerIndex() < 0
				|| !CandidateCombatant->IsDowned()
				|| CandidateCombatant->GetDeathSaveFailures() < 2)
			{
				continue;
			}

			const FVector CandidateFoot = Candidate->GetActorLocation() - FVector(0.f, 0.f, ResolveHalfHeight(Candidate));
			const FTCCellCoord CandidateCell = Grid->WorldToCell(CandidateFoot);
			if (!CandidateCell.IsValid())
			{
				continue;
			}
			const int32 DistCheb = FMath::Max(FMath::Abs(SelfCell.X - CandidateCell.X), FMath::Abs(SelfCell.Y - CandidateCell.Y));
			if (DistCheb > 1 || !Grid->QueryVisionAndCover(SelfFoot, CandidateFoot).bHasLineOfSight)
			{
				continue;
			}

			const float Distance = FVector::Dist(SelfFoot, CandidateFoot);
			if (Distance < BestDownedDistance)
			{
				BestDownedDistance = Distance;
				DownedTargetId = CandidateCombatant->GetEntityId();
			}
		}

		if (DownedTargetId.IsValid() && TurnManager->TryFinishDownedTarget(CurrentEntityId, DownedTargetId))
		{
			FinishTurnWithBeat(FTCEntityId(), NAME_None);
			return;
		}
	}

	if (!BestTarget)
	{
		if (TurnManager->IsInCombat())
		{
			TurnManager->ForceEndActiveTurn();
		}
		return;
	}

	const float TargetHalfHeight = ResolveHalfHeight(BestTarget);
	const FVector TargetFoot = BestTarget->GetActorLocation() - FVector(0.f, 0.f, TargetHalfHeight);
	const FTCCellCoord TargetCell = Grid->WorldToCell(TargetFoot);
	const ITCCombatant* TargetCombatant = Cast<ITCCombatant>(BestTarget);
	const FTCEntityId TargetEntityId = TargetCombatant ? TargetCombatant->GetEntityId() : FTCEntityId();

	// 手雷战术：若自身容器里还有炸弹，且至少 2 名敌人聚在 1 格爆炸半径内（且不误伤自身/友军），
	// 优先投掷炸弹覆盖群体，比对单一目标平砍更高效。炸弹同样从自身容器扣减。
	if (SelfAttrs && SelfAttrs->GetActionPoints() >= 1.f && Ledger && SelfCell.IsValid())
	{
		const FName OwnContainer = TurnManager->ResolveItemContainer(CurrentEntityId);
		const FTCCombatActionDef* BombDef = nullptr;
		for (const FTCCombatActionDef& Def : Actions)
		{
			if (Def.ExecutionKind == ETCAbilityExecutionKind::ThrownAoE
				&& (Def.RequiredItemId.IsNone() || Ledger->GetItemCount(OwnContainer, Def.RequiredItemId) > 0))
			{
				BombDef = &Def;
				break;
			}
		}
		if (BombDef)
		{
			FTCCellCoord BestCenter;
			int32 BestCluster = 1;
			for (const FTCInitiativeEntry& CenterEntry : TurnManager->GetInitiativeOrder())
			{
				if (CenterEntry.EntityId == CurrentEntityId || !CenterEntry.bAlive)
				{
					continue;
				}
				const AActor* CenterActor = Registry->FindCharacter(CenterEntry.EntityId);
				const ITCCombatant* CenterC = Cast<ITCCombatant>(CenterActor);
				if (!CenterActor || !CenterC || CenterC->GetFactionTag() == SelfCombatant->GetFactionTag() || !CenterC->IsCombatAlive())
				{
					continue;
				}
				const FTCCellCoord CenterCell = Grid->WorldToCell(CenterActor->GetActorLocation() - FVector(0.f, 0.f, ResolveHalfHeight(CenterActor)));
				if (!CenterCell.IsValid())
				{
					continue;
				}
				const int32 SelfToCenter = FMath::Max(FMath::Abs(CenterCell.X - SelfCell.X), FMath::Abs(CenterCell.Y - SelfCell.Y));
				if (SelfToCenter > BombDef->RangeCells)
				{
					continue;
				}

				int32 Cluster = 0;
				bool bHitsAllyOrSelf = false;
				for (const FTCInitiativeEntry& BlastEntry : TurnManager->GetInitiativeOrder())
				{
					if (!BlastEntry.bAlive)
					{
						continue;
					}
					const AActor* BlastActor = Registry->FindCharacter(BlastEntry.EntityId);
					const ITCCombatant* BlastC = Cast<ITCCombatant>(BlastActor);
					if (!BlastActor || !BlastC)
					{
						continue;
					}
					const FTCCellCoord BlastCell = Grid->WorldToCell(BlastActor->GetActorLocation() - FVector(0.f, 0.f, ResolveHalfHeight(BlastActor)));
					const int32 BlastDist = FMath::Max(FMath::Abs(BlastCell.X - CenterCell.X), FMath::Abs(BlastCell.Y - CenterCell.Y));
					if (BlastDist > BombDef->AoERadiusCells)
					{
						continue;
					}
					if (BlastC->GetFactionTag() == SelfCombatant->GetFactionTag())
					{
						bHitsAllyOrSelf = true;
					}
					else if (BlastC->IsCombatAlive())
					{
						++Cluster;
					}
				}

				if (!bHitsAllyOrSelf && Cluster > BestCluster)
				{
					BestCluster = Cluster;
					BestCenter = CenterCell;
				}
			}

			if (BestCenter.IsValid() && BestCluster >= 2)
			{
				FTCCombatActionProposal BombProp;
				BombProp.ActorId = CurrentEntityId;
				BombProp.AbilityId = BombDef->AbilityId;
				BombProp.TargetCell = BestCenter;
				if (TurnManager->SubmitProposal(BombProp, -1))
				{
					FinishTurnWithBeat(FTCEntityId(), NAME_None);
					return;
				}
			}
		}
	}

	if (SelfCell.IsValid() && TargetCell.IsValid())
	{
		const int32 CurrentCheb = FMath::Max(FMath::Abs(SelfCell.X - TargetCell.X), FMath::Abs(SelfCell.Y - TargetCell.Y));
		const FTCVisionResult CurrentVision = Grid->QueryVisionAndCover(SelfFoot, TargetFoot);
		const bool bHasClearShotNow = CurrentVision.bHasLineOfSight && CurrentVision.Cover != ETCCoverLevel::Total;
		const bool bNeedReposition = (CurrentCheb > AttackReachCells) || (bRangedUnit && !bHasClearShotNow);

		if (bNeedReposition)
		{
			const int32 Budget = SelfAttrs ? FMath::Max(10, FMath::RoundToInt(SelfAttrs->GetMovementBudgetUnits())) : 60;
			FTCGridPathFilter Filter;
			Filter.IgnoredEntities.Add(CurrentEntityId);

			const TArray<FTCReachableCellInfo> Reachable = Grid->QueryReachableCells(SelfCell, Budget, Filter);
			FTCCellCoord BestMoveCell = SelfCell;
			float BestCellScore = -TNumericLimits<float>::Max();

			for (const FTCReachableCellInfo& Info : Reachable)
			{
				if (Info.Cell == SelfCell)
				{
					continue;
				}
				const FVector CellFoot = Grid->CellToWorld(Info.Cell);
				const int32 DistCheb = FMath::Max(FMath::Abs(Info.Cell.X - TargetCell.X), FMath::Abs(Info.Cell.Y - TargetCell.Y));
				const FTCVisionResult CellVis = Grid->QueryVisionAndCover(CellFoot, TargetFoot);
				const bool bClearShot = CellVis.bHasLineOfSight && CellVis.Cover != ETCCoverLevel::Total;

				float CellScore = 0.f;
				if (bRangedUnit)
				{
					// 远程 AI 优先：有清晰射界 > 高地 > 射程内保持距离
					CellScore += (DistCheb <= AttackReachCells && bClearShot) ? 100.f : 0.f;
					CellScore += CellVis.bHighGroundBonus ? 30.f : 0.f;
					CellScore += (DistCheb >= 3 && DistCheb <= AttackReachCells) ? 15.f : 0.f;
					CellScore -= static_cast<float>(DistCheb) * 1.5f;
					CellScore -= static_cast<float>(Info.CostUnits) * 0.05f;
				}
				else
				{
					// 近战 AI 优先：贴近敌人并保证无遮挡，尽量少走弯路
					CellScore -= static_cast<float>(DistCheb) * 20.f;
					CellScore += (DistCheb <= 1 && bClearShot) ? 50.f : 0.f;
					CellScore -= FVector::Dist2D(CellFoot, TargetFoot) * 0.01f;
				}

				if (CellScore > BestCellScore)
				{
					BestCellScore = CellScore;
					BestMoveCell = Info.Cell;
				}
			}

			if (!(BestMoveCell == SelfCell))
			{
				FTCCombatActionProposal Proposal;
				Proposal.ActorId = CurrentEntityId;
				Proposal.AbilityId = FName(TEXT("Move"));
				Proposal.TargetCell = BestMoveCell;
				Proposal.TargetEntityId = TargetEntityId;

				if (TurnManager->SubmitProposal(Proposal, -1))
				{
					if (UTCCombatMovementComponent* Movement = SelfActor->FindComponentByClass<UTCCombatMovementComponent>())
					{
						TWeakObjectPtr<UTCCombatAIComponent> WeakAI(this);
						Movement->OnPathFinished.RemoveAll(this);
						Movement->OnPathFinished.AddWeakLambda(this, [WeakAI, TargetEntityId, PrimaryAttackId](bool /*bCompleted*/)
						{
							if (UTCCombatAIComponent* SelfAI = WeakAI.Get())
							{
								SelfAI->FinishTurnWithBeat(TargetEntityId, PrimaryAttackId);
							}
						});
						return;
					}
				}
			}
		}
	}

	// 近战守卫如果已经贴脸且有附赠动作，可顺手推撞或直接猛击
	if (!bRangedUnit && SelfAttrs && SelfAttrs->GetBonusActionPoints() >= 1.f && TargetEntityId.IsValid())
	{
		if (const UTCAbilitySystemComponent* TargetASC = Registry->FindAbilitySystem(TargetEntityId))
		{
			if (!TargetASC->HasMatchingGameplayTag(TCTags::State::Prone) && FVector::Dist2D(SelfFoot, TargetFoot) <= 230.f)
			{
				const FTCCombatActionDef* ShoveDef = nullptr;
				for (const FTCCombatActionDef& Def : Actions)
				{
					if (Def.ExecutionKind == ETCAbilityExecutionKind::OpposedSkill
						&& Def.CostType == ETCActionCostType::BonusAction
						&& Def.RequiredItemId.IsNone())
					{
						ShoveDef = &Def;
						break;
					}
				}
				if (ShoveDef)
				{
					FTCCombatActionProposal ShoveProp;
					ShoveProp.ActorId = CurrentEntityId;
					ShoveProp.AbilityId = ShoveDef->AbilityId;
					ShoveProp.TargetEntityId = TargetEntityId;
					TurnManager->SubmitProposal(ShoveProp, -1);
				}
			}
		}
	}

	// 无法形成有效攻击（够不着 / 无射界 / 移动后仍被挡住）：用「回避」自保，而不是空转结束回合。
	// 这是纯自增益、不消耗任何共享道具，避免敌人误用队伍背包里的药水 / 炸弹。
	{
		bool bCanAttack = false;
		if (SelfCell.IsValid() && TargetCell.IsValid())
		{
			const int32 DistCheb = FMath::Max(FMath::Abs(SelfCell.X - TargetCell.X), FMath::Abs(SelfCell.Y - TargetCell.Y));
			const FTCVisionResult FinalVision = Grid->QueryVisionAndCover(SelfFoot, TargetFoot);
			bCanAttack = (DistCheb <= AttackReachCells)
				&& FinalVision.bHasLineOfSight && FinalVision.Cover != ETCCoverLevel::Total;
		}

		if (!bCanAttack && SelfAttrs && SelfAttrs->GetActionPoints() >= 1.f)
		{
			const FTCCombatActionDef* GuardDef = nullptr;
			for (const FTCCombatActionDef& Def : Actions)
			{
				if (Def.ExecutionKind == ETCAbilityExecutionKind::SelfStatus
					&& Def.AppliedStatusId == FName(TEXT("Dodging")))
				{
					GuardDef = &Def;
					break;
				}
			}
			FTCCombatActionProposal GuardProp;
			GuardProp.ActorId = CurrentEntityId;
			GuardProp.AbilityId = GuardDef ? GuardDef->AbilityId : NAME_None;
			if (!GuardProp.AbilityId.IsNone() && TurnManager->SubmitProposal(GuardProp, -1))
			{
				// 已把行动点转为防御姿态，本回合不再徒劳出手
				FinishTurnWithBeat(FTCEntityId(), NAME_None);
				return;
			}
		}
	}

	FinishTurnWithBeat(TargetEntityId, PrimaryAttackId);
}
