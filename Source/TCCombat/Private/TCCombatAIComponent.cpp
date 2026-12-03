// Copyright TheChiBaCity. All Rights Reserved.

#include "TCCombatAIComponent.h"
#include "TCTurnManagerSubsystem.h"
#include "TCCombatMovementComponent.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCServiceRegistry.h"
#include "TCLog.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "Components/CapsuleComponent.h"
#include "TimerManager.h"

UTCCombatAIComponent::UTCCombatAIComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTCCombatAIComponent::BeginAITurn(const FTCEntityId& EntityId)
{
	CurrentEntityId = EntityId;

	if (UWorld* World = GetWorld())
	{
		// 0.45s > 吸格归位 0.3s：等所有人精确落到格心再行动，避免"边归位边移动"
		World->GetTimerManager().SetTimer(TurnTimer, this, &UTCCombatAIComponent::ExecuteTurn, 0.45f, false);
	}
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
	if (!SelfActor || !SelfCombatant)
	{
		return;
	}

	const bool bRangedUnit = SelfASC && SelfASC->HasMatchingGameplayTag(
		FGameplayTag::RequestGameplayTag(FName(TEXT("Combat.Range.Ranged")), false));
	const int32 AttackReachCells = bRangedUnit ? 8 : 1;

	// 选最近的敌对存活目标
	AActor* BestTarget = nullptr;
	float BestDistance = TNumericLimits<float>::Max();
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
		if (Distance < BestDistance)
		{
			BestDistance = Distance;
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

	float HalfHeight = 96.f;
	if (const ACharacter* Character = Cast<ACharacter>(SelfActor))
	{
		HalfHeight = Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	}

	const FTCCellCoord SelfCell = Grid->WorldToCell(SelfActor->GetActorLocation() - FVector(0.f, 0.f, HalfHeight));
	const FTCCellCoord TargetCell = Grid->WorldToCell(BestTarget->GetActorLocation() - FVector(0.f, 0.f, HalfHeight));
	const ITCCombatant* TargetCombatant = Cast<ITCCombatant>(BestTarget);
	const FTCEntityId TargetEntityId = TargetCombatant ? TargetCombatant->GetEntityId() : FTCEntityId();

	auto TrySubmitAttack = [TurnManager, this, &TargetEntityId]() -> bool
	{
		if (!TargetEntityId.IsValid() || !TurnManager->IsInCombat())
		{
			return false;
		}
		FTCCombatActionProposal AttackProposal;
		AttackProposal.ActorId = CurrentEntityId;
		AttackProposal.AbilityId = FName(TEXT("Attack"));
		AttackProposal.TargetEntityId = TargetEntityId;
		return TurnManager->SubmitProposal(AttackProposal, -1);
	};

	if (SelfCell.IsValid() && TargetCell.IsValid())
	{
		const int32 Chebyshev = FMath::Max(FMath::Abs(SelfCell.X - TargetCell.X), FMath::Abs(SelfCell.Y - TargetCell.Y));
		if (Chebyshev > AttackReachCells)
		{
			const UTCAttributeSet* SelfAttrs = Registry->FindAttributeSet(CurrentEntityId);
			const int32 Budget = SelfAttrs ? FMath::Max(10, FMath::RoundToInt(SelfAttrs->GetMovementBudgetUnits())) : 60;
			FTCGridPathFilter Filter;
			Filter.IgnoredEntities.Add(CurrentEntityId);

			const TArray<FTCReachableCellInfo> Reachable = Grid->QueryReachableCells(SelfCell, Budget, Filter);
			FTCCellCoord BestMoveCell = SelfCell;
			int32 BestChebyshev = Chebyshev;
			float BestWorldDistSq = FVector::DistSquared(Grid->CellToWorld(SelfCell), BestTarget->GetActorLocation());
			int32 BestCost = MAX_int32;

			for (const FTCReachableCellInfo& Info : Reachable)
			{
				if (Info.Cell == SelfCell)
				{
					continue;
				}
				const int32 DistCheb = FMath::Max(FMath::Abs(Info.Cell.X - TargetCell.X), FMath::Abs(Info.Cell.Y - TargetCell.Y));
				const float WorldDistSq = FVector::DistSquared(Grid->CellToWorld(Info.Cell), BestTarget->GetActorLocation());
				const bool bBetterCheb = (DistCheb < BestChebyshev);
				const bool bSameChebCloser = (DistCheb == BestChebyshev && (WorldDistSq < BestWorldDistSq - 1.f || (FMath::IsNearlyEqual(WorldDistSq, BestWorldDistSq, 1.f) && Info.CostUnits < BestCost)));
				if (bBetterCheb || bSameChebCloser)
				{
					BestMoveCell = Info.Cell;
					BestChebyshev = DistCheb;
					BestWorldDistSq = WorldDistSq;
					BestCost = Info.CostUnits;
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
						TWeakObjectPtr<UTCTurnManagerSubsystem> WeakTurnManager(TurnManager);
						Movement->OnPathFinished.RemoveAll(this);
						Movement->OnPathFinished.AddWeakLambda(this, [WeakAI, WeakTurnManager, TargetEntityId](bool /*bCompleted*/)
						{
							UTCCombatAIComponent* SelfAI = WeakAI.Get();
							UTCTurnManagerSubsystem* Manager = WeakTurnManager.Get();
							if (!SelfAI || !Manager || !Manager->IsInCombat())
							{
								return;
							}
							if (TargetEntityId.IsValid())
							{
								FTCCombatActionProposal AttackProposal;
								AttackProposal.ActorId = SelfAI->CurrentEntityId;
								AttackProposal.AbilityId = FName(TEXT("Attack"));
								AttackProposal.TargetEntityId = TargetEntityId;
								Manager->SubmitProposal(AttackProposal, -1);
							}
							if (Manager->IsInCombat())
							{
								Manager->ForceEndActiveTurn();
							}
						});
						return;
					}
				}
			}
		}
	}

	TrySubmitAttack();

	if (TurnManager->IsInCombat())
	{
		TurnManager->ForceEndActiveTurn();
	}
}
