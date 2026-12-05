// Copyright TheChiBaCity. All Rights Reserved.

#include "TCCombatAIComponent.h"
#include "TCTurnManagerSubsystem.h"
#include "TCCombatMovementComponent.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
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

	const bool bRangedUnit = SelfASC && SelfASC->HasMatchingGameplayTag(TCTags::Combat::Ranged);
	const int32 AttackReachCells = bRangedUnit ? 8 : 1;
	const FName PrimaryAttackId = bRangedUnit ? FName(TEXT("RangedAttack"))
		: (CurrentEntityId.Id == FName(TEXT("NPC_DockGuard_01")) ? FName(TEXT("PowerStrike")) : FName(TEXT("Attack")));

	// 选定最优敌对存活目标（优先当前可见或距离最近）
	AActor* BestTarget = nullptr;
	float BestScore = -TNumericLimits<float>::Max();
	const float SelfHalfHeight = ResolveHalfHeight(SelfActor);
	const FVector SelfFoot = SelfActor->GetActorLocation() - FVector(0.f, 0.f, SelfHalfHeight);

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
		if (Score > BestScore)
		{
			BestScore = Score;
			BestTarget = Candidate;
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
	const FTCCellCoord SelfCell = Grid->WorldToCell(SelfFoot);
	const FTCCellCoord TargetCell = Grid->WorldToCell(TargetFoot);
	const ITCCombatant* TargetCombatant = Cast<ITCCombatant>(BestTarget);
	const FTCEntityId TargetEntityId = TargetCombatant ? TargetCombatant->GetEntityId() : FTCEntityId();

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
				FTCCombatActionProposal ShoveProp;
				ShoveProp.ActorId = CurrentEntityId;
				ShoveProp.AbilityId = FName(TEXT("Shove"));
				ShoveProp.TargetEntityId = TargetEntityId;
				TurnManager->SubmitProposal(ShoveProp, -1);
			}
		}
	}

	FinishTurnWithBeat(TargetEntityId, PrimaryAttackId);
}
