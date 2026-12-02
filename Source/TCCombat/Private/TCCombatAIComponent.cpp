// Copyright TheChiBaCity. All Rights Reserved.

#include "TCCombatAIComponent.h"
#include "TCTurnManagerSubsystem.h"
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
		World->GetTimerManager().SetTimer(TurnTimer, this, &UTCCombatAIComponent::ExecuteTurn, 0.15f, false);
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
	if (!SelfActor || !SelfCombatant)
	{
		return;
	}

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
		TurnManager->ForceEndActiveTurn();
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

	if (SelfCell.IsValid() && TargetCell.IsValid())
	{
		const int32 Chebyshev = FMath::Max(FMath::Abs(SelfCell.X - TargetCell.X), FMath::Abs(SelfCell.Y - TargetCell.Y));
		if (Chebyshev > 1)
		{
			FTCCombatActionProposal Proposal;
			Proposal.ActorId = CurrentEntityId;
			Proposal.AbilityId = FName(TEXT("Move"));
			Proposal.TargetCell = TargetCell;
			Proposal.TargetEntityId = TargetCombatant ? TargetCombatant->GetEntityId() : FTCEntityId();

			if (TurnManager->SubmitProposal(Proposal, -1))
			{
				// 移动是异步的：给足时间后强制结束回合（M5 改为监听移动完成事件）
				if (World)
				{
					TWeakObjectPtr<UTCTurnManagerSubsystem> WeakTurnManager(TurnManager);
					World->GetTimerManager().SetTimer(TurnTimer, [WeakTurnManager]()
					{
						if (UTCTurnManagerSubsystem* Manager = WeakTurnManager.Get())
						{
							Manager->ForceEndActiveTurn();
						}
					}, 1.5f, false);
				}
				return;
			}
		}
	}

	// 已在近战距离：M2 接入 GAS 攻击能力，此处直接结束回合
	UE_LOG(LogTCCombat, Log, TEXT("[CombatAI] %s 无可用动作，结束回合"), *CurrentEntityId.ToString());
	TurnManager->ForceEndActiveTurn();
}
