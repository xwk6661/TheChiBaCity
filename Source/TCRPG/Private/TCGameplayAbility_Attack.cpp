// Copyright TheChiBaCity. All Rights Reserved.

#include "TCGameplayAbility_Attack.h"
#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCRuleResolver.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCSaveSubsystem.h"
#include "TCServiceRegistry.h"
#include "TCInterfaces.h"
#include "TCDnDRuleLibrary.h"
#include "TCDeterministicRandom.h"
#include "TCGameplayTags.h"
#include "TCLog.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"

namespace
{
	/** 把战斗结算结果推给 HUD（拒绝原因/命中/伤害），避免"点了没反应"。
	 *  经 L0 的 ITCCombatFeedbackSink 解耦：TCRPG(L1) 不反向依赖 TCCombat(L2)。 */
	void PushCombatFeedback(const UObject* WorldContext, const FText& Message, bool bIsError)
	{
		if (ITCCombatFeedbackSink* Sink = TCGetCombatFeedbackSink(WorldContext))
		{
			Sink->PushCombatFeedback(Message, bIsError);
		}
	}
}

UTCGameplayAbility_Attack::UTCGameplayAbility_Attack()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;

	DamageDice.Count = 1;
	DamageDice.Sides = 8;
	DamageDice.FlatBonus = 0;
	DamageDice.DamageTypeTag = TCTags::Damage::Slashing;
}

void UTCGameplayAbility_Attack::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	(void)TriggerEventData;
	bLastAttackHit = false;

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
	AActor* SourceActor = ActorInfo->AvatarActor.Get();
	if (!TargetAttributes || !TargetActor || !SourceActor)
	{
		UE_LOG(LogTCRPG, Warning, TEXT("[Attack] 目标 %s 无属性集，能力中止"), *TargetId.ToString());
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 支持远程角色（如高台弩手）读取自身远程标签或射程
	const int32 EffectiveRange = SourceASC->HasMatchingGameplayTag(
		FGameplayTag::RequestGameplayTag(FName(TEXT("Combat.Range.Ranged")), false))
		? FMath::Max(RangeCells, 8)
		: RangeCells;

	FTCVisionResult Vision;
	Vision.bHasLineOfSight = true;

	if (ITCGridQueryService* Grid = TCGetGridQueryService(this))
	{
		const FTCCellCoord SourceCell = Grid->WorldToCell(SourceActor->GetActorLocation());
		const FTCCellCoord TargetCell = Grid->WorldToCell(TargetActor->GetActorLocation());
		if (SourceCell.IsValid() && TargetCell.IsValid())
		{
			const int32 Chebyshev = FMath::Max(FMath::Abs(SourceCell.X - TargetCell.X), FMath::Abs(SourceCell.Y - TargetCell.Y));
			if (Chebyshev > EffectiveRange)
			{
				PushCombatFeedback(this, FText::Format(
					NSLOCTEXT("TC", "OutOfReach", "目标超出触及范围（{0} 格 > {1} 格），先靠近再攻击"),
					FText::AsNumber(Chebyshev), FText::AsNumber(EffectiveRange)), true);
				UE_LOG(LogTCRPG, Log, TEXT("[Attack] 目标超出触及（%d 格 > %d），能力中止"), Chebyshev, EffectiveRange);
				EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
				return;
			}
		}

		Vision = Grid->QueryVisionAndCover(SourceActor->GetActorLocation(), TargetActor->GetActorLocation());
		if (!Vision.bHasLineOfSight || Vision.Cover == ETCCoverLevel::Total)
		{
			PushCombatFeedback(this, NSLOCTEXT("TC", "AttackBlocked", "视线被全掩体遮挡，换个位置再攻击"), true);
			UE_LOG(LogTCRPG, Log, TEXT("[Attack] %s -> %s 被全掩体完全遮挡，攻击中止"),
				*GetNameSafe(SourceActor), *TargetId.ToString());
			EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
			return;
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

	// 5e 命中掷骰：1d20 + 主属性调整值 + 熟练 + 高地(+2) vs 目标有效 AC（含掩体加值）
	const bool bRanged = EffectiveRange > 1;
	const FGameplayTag AttackAbilityTag = bRanged ? TCTags::Ability::Dexterity : TCTags::Ability::Strength;
	const int32 AbilityMod = UTCRuleResolver::GetAbilityModifierFromASC(SourceASC, AttackAbilityTag);
	const int32 ProfBonus = FMath::RoundToInt(SourceASC->GetNumericAttribute(UTCAttributeSet::GetProficiencyBonusAttribute()));
	const int32 HighGroundBonus = (bRanged && Vision.bHighGroundBonus) ? 2 : 0;
	const int32 AttackBonus = AbilityMod + ProfBonus + HighGroundBonus;

	int32 TargetAC = FMath::RoundToInt(TargetAttributes->GetArmorClass());
	if (ITCRuleQueryService* Rules = TCGetRuleQueryService(this))
	{
		TArray<FTCModifierBreakdown> ACBreakdown;
		TargetAC = Rules->GetEffectiveArmorClass(TargetId, Vision.Cover, ACBreakdown);
	}
	else
	{
		TargetAC += UTCDnDRuleLibrary::GetCoverACBonus(Vision.Cover);
	}

	const FName AttackContext(*FString::Printf(TEXT("Attack:%s:%s:%.1f"),
		*GetNameSafe(SourceActor), *TargetId.ToString(), World->GetTimeSeconds()));
	const int64 AttackSeed = FTCDeterministicRandom::DeriveSubSeed(
		FTCDeterministicRandom::MakeSeed(SaveSeed, TargetId.DeterministicGuid, AttackContext),
		FName(TEXT("HitRoll")));

	const int32 HitDie = FTCDeterministicRandom::RollDie(20, AttackSeed);
	const bool bCrit = (HitDie == 20);
	const bool bCritMiss = (HitDie == 1);
	const int32 HitTotal = HitDie + AttackBonus;
	const bool bHit = bCrit || (!bCritMiss && HitTotal >= TargetAC);

	// 攻击时转向目标
	const FVector AimDir(TargetActor->GetActorLocation().X - SourceActor->GetActorLocation().X,
		TargetActor->GetActorLocation().Y - SourceActor->GetActorLocation().Y, 0.f);
	if (!AimDir.IsNearlyZero())
	{
		SourceActor->SetActorRotation(AimDir.Rotation());
	}

	const ITCCombatant* SourceCombatant = Cast<ITCCombatant>(SourceActor);
	const FTCEntityId AttackerId = SourceCombatant ? SourceCombatant->GetEntityId() : FTCEntityId();

	if (!bHit)
	{
		if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
		{
			FTCWorldEvent MissEvent;
			MissEvent.EventTag = TCTags::Cue::CombatMiss;
			MissEvent.InstigatorId = AttackerId;
			MissEvent.TargetId = TargetId;
			MissEvent.PayloadInt = HitTotal;
			MissEvent.PayloadName = FName(*FString::Printf(TEXT("d20(%d)+%d=%d_vs_AC%d"), HitDie, AttackBonus, HitTotal, TargetAC));
			Ledger->EmitWorldEvent(MissEvent);
		}
		UE_LOG(LogTCRPG, Log, TEXT("[Attack] %s -> %s 未命中（1d20(%d)+%d=%d < AC %d，掩体=%d）"),
			*SourceASC->GetOwnerActor()->GetName(), *TargetId.ToString(),
			HitDie, AttackBonus, HitTotal, TargetAC, static_cast<int32>(Vision.Cover));
		PushCombatFeedback(this, FText::Format(
			NSLOCTEXT("TC", "AttackMiss", "未命中：1d20({0}) + {1} = {2} ＜ AC {3}"),
			FText::AsNumber(HitDie), FText::AsNumber(AttackBonus),
			FText::AsNumber(HitTotal), FText::AsNumber(TargetAC)), false);
		EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
		return;
	}

	const int64 DamageSeed = FTCDeterministicRandom::DeriveSubSeed(AttackSeed, FName(TEXT("DamageRoll")));
	FTCDiceExpr EffectiveDice = DamageDice;
	EffectiveDice.FlatBonus = AbilityMod + DamageDice.FlatBonus;
	if (bCrit)
	{
		EffectiveDice.Count *= 2;
	}

	const int32 Damage = FMath::Max(1, UTCDnDRuleLibrary::RollDiceExpr(EffectiveDice, DamageSeed));

	bLastAttackHit = true;
	TargetAttributes->ApplyDirectDamage(static_cast<float>(Damage), MakeEffectContext(Handle, ActorInfo));

	if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
	{
		FTCWorldEvent HitEvent;
		HitEvent.EventTag = TCTags::Cue::CombatHit;
		HitEvent.InstigatorId = AttackerId;
		HitEvent.TargetId = TargetId;
		HitEvent.PayloadInt = Damage;
		HitEvent.PayloadName = FName(*FString::Printf(TEXT("%sd20(%d)+%d=%d_vs_AC%d"),
			bCrit ? TEXT("CRIT_") : TEXT(""), HitDie, AttackBonus, HitTotal, TargetAC));
		Ledger->EmitWorldEvent(HitEvent);
	}

	UE_LOG(LogTCRPG, Log, TEXT("[Attack] %s -> %s %s（1d20(%d)+%d=%d vs AC %d, 高地+%d）造成 %d 点%s伤害（剩余 %.1f）"),
		*SourceASC->GetOwnerActor()->GetName(), *TargetId.ToString(),
		bCrit ? TEXT("暴击命中") : TEXT("命中"),
		HitDie, AttackBonus, HitTotal, TargetAC, HighGroundBonus,
		Damage, *DamageDice.DamageTypeTag.ToString(), TargetAttributes->GetHealth());

	PushCombatFeedback(this, FText::Format(
		bCrit ? NSLOCTEXT("TC", "AttackCrit", "暴击！造成 {0} 点伤害")
		      : NSLOCTEXT("TC", "AttackHit", "命中，造成 {0} 点伤害"),
		FText::AsNumber(Damage)), false);

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}
