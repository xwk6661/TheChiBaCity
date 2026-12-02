// Copyright TheChiBaCity. All Rights Reserved.

#include "TCGameplayAbility_Attack.h"
#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCSaveSubsystem.h"
#include "TCServiceRegistry.h"
#include "TCDnDRuleLibrary.h"
#include "TCDeterministicRandom.h"
#include "TCGameplayTags.h"
#include "TCLog.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"

UTCGameplayAbility_Attack::UTCGameplayAbility_Attack()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;

	DamageDice.Count = 1;
	DamageDice.Sides = 8;
	DamageDice.FlatBonus = 3;
	DamageDice.DamageTypeTag = TCTags::Damage::Slashing;
}

void UTCGameplayAbility_Attack::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	(void)TriggerEventData;

	UWorld* World = GetWorld();
	UTCAbilitySystemComponent* SourceASC = ActorInfo ? Cast<UTCAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get()) : nullptr;
	if (!World || !SourceASC)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (World->GetNetMode() == NM_Client)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	const FTCEntityId TargetId = SourceASC->GetPendingCombatTarget();
	SourceASC->ClearPendingCombatTarget();

	if (!TargetId.IsValid())
	{
		UE_LOG(LogTCRPG, Warning, TEXT("[Attack] 未指定目标，能力中止"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	UTCAttributeSet* TargetAttributes = Registry ? Registry->FindAttributeSet(TargetId) : nullptr;
	AActor* TargetActor = Registry ? Registry->FindCharacter(TargetId) : nullptr;
	if (!TargetAttributes || !TargetActor)
	{
		UE_LOG(LogTCRPG, Warning, TEXT("[Attack] 目标 %s 无属性集，能力中止"), *TargetId.ToString());
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 触及校验：Chebyshev 距离 <= RangeCells
	if (ITCGridQueryService* Grid = TCGetGridQueryService(this))
	{
		AActor* SourceActor = ActorInfo->AvatarActor.Get();
		const FTCCellCoord SourceCell = Grid->WorldToCell(SourceActor ? SourceActor->GetActorLocation() : FVector::ZeroVector);
		const FTCCellCoord TargetCell = Grid->WorldToCell(TargetActor->GetActorLocation());
		if (SourceCell.IsValid() && TargetCell.IsValid())
		{
			const int32 Chebyshev = FMath::Max(FMath::Abs(SourceCell.X - TargetCell.X), FMath::Abs(SourceCell.Y - TargetCell.Y));
			if (Chebyshev > RangeCells)
			{
				UE_LOG(LogTCRPG, Log, TEXT("[Attack] 目标超出触及（%d 格 > %d），能力中止"), Chebyshev, RangeCells);
				EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
				return;
			}
		}
	}

	int64 SaveSeed = 0;
	if (const UGameInstance* GameInstance = World->GetGameInstance())
	{
		if (const UTCSaveSubsystem* SaveSubsystem = GameInstance->GetSubsystem<UTCSaveSubsystem>())
		{
			SaveSeed = SaveSubsystem->GetSaveSeed();
		}
	}

	const int64 Seed = FTCDeterministicRandom::DeriveSubSeed(
		FTCDeterministicRandom::MakeSeed(SaveSeed, TargetId.DeterministicGuid, FName(TEXT("Attack"))),
		TargetId.Id);

	const int32 Damage = FMath::Max(1, UTCDnDRuleLibrary::RollDiceExpr(DamageDice, Seed));

	TargetAttributes->ApplyDirectDamage(static_cast<float>(Damage), MakeEffectContext(Handle, ActorInfo));

	UE_LOG(LogTCRPG, Log, TEXT("[Attack] %s -> %s 造成 %d 点%s伤害（剩余 %.1f）"),
		*SourceASC->GetOwnerActor()->GetName(), *TargetId.ToString(), Damage,
		*DamageDice.DamageTypeTag.ToString(), TargetAttributes->GetHealth());

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}
