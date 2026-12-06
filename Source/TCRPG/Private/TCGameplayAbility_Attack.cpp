// Copyright TheChiBaCity. All Rights Reserved.

#include "TCGameplayAbility_Attack.h"
#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCCombatActionCatalog.h"
#include "TCStatusEffects.h"
#include "TCRuleResolver.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCSaveSubsystem.h"
#include "TCServiceRegistry.h"
#include "TCInterfaces.h"
#include "TCDnDRuleLibrary.h"
#include "TCDeterministicRandom.h"
#include "TCGameplayTags.h"
#include "TCLog.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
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

	FVector ResolveActorFootLocation(const AActor* Actor)
	{
		if (!Actor)
		{
			return FVector::ZeroVector;
		}
		float HalfHeight = 96.f;
		if (const ACharacter* Char = Cast<ACharacter>(Actor))
		{
			if (const UCapsuleComponent* Cap = Char->GetCapsuleComponent())
			{
				HalfHeight = Cap->GetUnscaledCapsuleHalfHeight();
			}
		}
		return Actor->GetActorLocation() - FVector(0.f, 0.f, HalfHeight);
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

int64 UTCGameplayAbility_Attack::ComputeAttackSeed(int64 SaveSeed, const FTCEntityId& AttackerId, const FTCEntityId& TargetId, FName AttackContext)
{
	// 种子同时吃进攻击者与目标：动作序号按"每个单位回合"归零，只带目标的话，
	// 同一轮里两名攻击者对同一目标的同序号同技能攻击会取到同一个 d20。
	return FTCDeterministicRandom::MakeSeed(
		FTCDeterministicRandom::MakeSeed(SaveSeed, AttackerId.DeterministicGuid, AttackContext),
		TargetId.DeterministicGuid,
		FName(TEXT("HitRoll")));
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
	const FName RequestedAbilityId = SourceASC->GetPendingCombatAbilityId();
	// 回合机下发的确定性上下文必须在 Clear 之前取出（Clear 会一并清空）
	const FName TurnActionContext = SourceASC->GetPendingActionContext();
	SourceASC->ClearPendingCombatTarget();

	if (!TargetId.IsValid())
	{
		UE_LOG(LogTCRPG, Warning, TEXT("[Attack] 未指定目标，能力中止"));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	UTCAbilitySystemComponent* TargetASC = Registry ? Registry->FindAbilitySystem(TargetId) : nullptr;
	UTCAttributeSet* TargetAttributes = Registry ? Registry->FindAttributeSet(TargetId) : nullptr;
	AActor* TargetActor = Registry ? Registry->FindCharacter(TargetId) : nullptr;
	AActor* SourceActor = ActorInfo->AvatarActor.Get();
	if (!TargetAttributes || !TargetActor || !SourceActor)
	{
		UE_LOG(LogTCRPG, Warning, TEXT("[Attack] 目标 %s 无属性集，能力中止"), *TargetId.ToString());
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	const ITCCombatant* SourceCombatant = Cast<ITCCombatant>(SourceActor);
	const FTCEntityId AttackerId = SourceCombatant ? SourceCombatant->GetEntityId() : FTCEntityId();

	const bool bRangedUnitTag = SourceASC->HasMatchingGameplayTag(TCTags::Combat::Ranged);
	const FName EffectiveAbilityId = !RequestedAbilityId.IsNone()
		? RequestedAbilityId
		: (bRangedUnitTag ? FName(TEXT("RangedAttack")) : FName(TEXT("Attack")));
	const bool bIsPowerStrike = (EffectiveAbilityId == FName(TEXT("PowerStrike")));

	const FTCCombatActionDef* ActionDef = UTCCombatActionCatalog::FindActionDef(EffectiveAbilityId);
	const int32 EffectiveRange = ActionDef ? FMath::Max(1, ActionDef->RangeCells) : (bRangedUnitTag ? 8 : 1);

	const FVector SourceFoot = ResolveActorFootLocation(SourceActor);
	const FVector TargetFoot = ResolveActorFootLocation(TargetActor);

	FTCVisionResult Vision;
	Vision.bHasLineOfSight = true;

	if (ITCGridQueryService* Grid = TCGetGridQueryService(this))
	{
		const FTCCellCoord SourceCell = Grid->WorldToCell(SourceFoot);
		const FTCCellCoord TargetCell = Grid->WorldToCell(TargetFoot);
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

		Vision = Grid->QueryVisionAndCover(SourceFoot, TargetFoot);
		if (!Vision.bHasLineOfSight || Vision.Cover == ETCCoverLevel::Total)
		{
			PushCombatFeedback(this, NSLOCTEXT("TC", "AttackBlocked", "视线被全掩体遮挡，换个位置再攻击"), true);
			UE_LOG(LogTCRPG, Log, TEXT("[Attack] %s -> %s 被全掩体完全遮挡，攻击中止"),
				*GetNameSafe(SourceActor), *TargetId.ToString());
			EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
			return;
		}
	}

	const FTCResolvedAttackFormula Formula = UTCCombatActionCatalog::ResolveAttackFormula(
		this, AttackerId, TargetId, EffectiveAbilityId, Vision);

	int64 SaveSeed = 0;
	if (const UGameInstance* GameInstance = World->GetGameInstance())
	{
		if (const UTCSaveSubsystem* SaveSubsystem = GameInstance->GetSubsystem<UTCSaveSubsystem>())
		{
			SaveSeed = SaveSubsystem->GetSaveSeed();
		}
	}

	// 确定性口径（docs/03 §5）：优先用回合机下发的 `R<轮>:S<序号>:<Ability>` 上下文；
	// 仅当能力不经过回合机（战外调试/测试）时才回退到时间派生，避免同回合同目标连续攻击取到同一骰面。
	const FName AttackContext = TurnActionContext.IsNone()
		? FName(*FString::Printf(TEXT("Attack:%s:%s:%s:%.2f"),
			*EffectiveAbilityId.ToString(), *GetNameSafe(SourceActor), *TargetId.ToString(), World->GetTimeSeconds()))
		: FName(*FString::Printf(TEXT("%s:%s"), *TurnActionContext.ToString(), *EffectiveAbilityId.ToString()));
	const int64 AttackSeed = ComputeAttackSeed(SaveSeed, AttackerId, TargetId, AttackContext);

	const int32 Die1 = FTCDeterministicRandom::RollDie(20, AttackSeed);
	const int32 Die2 = (Formula.AdvMode != ETCAdvantageMode::Normal)
		? FTCDeterministicRandom::RollDie(20, FTCDeterministicRandom::DeriveSubSeed(AttackSeed, FName(TEXT("AdvDie"))))
		: Die1;

	int32 HitDie = Die1;
	if (Formula.AdvMode == ETCAdvantageMode::Advantage)
	{
		HitDie = FMath::Max(Die1, Die2);
	}
	else if (Formula.AdvMode == ETCAdvantageMode::Disadvantage)
	{
		HitDie = FMath::Min(Die1, Die2);
	}

	int32 BlessBonus = 0;
	if (Formula.BonusDieSides > 0)
	{
		BlessBonus = FTCDeterministicRandom::RollDie(
			Formula.BonusDieSides,
			FTCDeterministicRandom::DeriveSubSeed(AttackSeed, FName(TEXT("BlessDie"))));
	}

	const bool bCrit = (HitDie == 20) || (!Formula.bRanged && TargetASC && TargetASC->HasMatchingGameplayTag(TCTags::State::Paralyzed));
	const bool bCritMiss = (HitDie == 1);
	const int32 HitTotal = HitDie + Formula.AttackBonus + BlessBonus;
	const bool bHit = bCrit || (!bCritMiss && HitTotal >= Formula.TargetAC);

	// 攻击时转向目标
	const FVector AimDir(TargetActor->GetActorLocation().X - SourceActor->GetActorLocation().X,
		TargetActor->GetActorLocation().Y - SourceActor->GetActorLocation().Y, 0.f);
	if (!AimDir.IsNearlyZero())
	{
		SourceActor->SetActorRotation(AimDir.Rotation());
	}

	const FString AdvTag = (Formula.AdvMode == ETCAdvantageMode::Advantage)
		? TEXT("[优势] ")
		: (Formula.AdvMode == ETCAdvantageMode::Disadvantage ? TEXT("[劣势] ") : TEXT(""));

	if (!bHit)
	{
		if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
		{
			FTCWorldEvent MissEvent;
			MissEvent.EventTag = TCTags::Cue::CombatMiss;
			MissEvent.InstigatorId = AttackerId;
			MissEvent.TargetId = TargetId;
			MissEvent.PayloadInt = HitTotal;
			MissEvent.PayloadName = FName(*FString::Printf(TEXT("%sd20(%d)+%d=%d_vs_AC%d"),
				*AdvTag, HitDie, Formula.AttackBonus + BlessBonus, HitTotal, Formula.TargetAC));
			Ledger->EmitWorldEvent(MissEvent);
		}
		UE_LOG(LogTCRPG, Log, TEXT("[Attack] %s -> %s 未命中（%s1d20(%d)+%d=%d < AC %d，掩体=%d）"),
			*SourceASC->GetOwnerActor()->GetName(), *TargetId.ToString(),
			*AdvTag, HitDie, Formula.AttackBonus + BlessBonus, HitTotal, Formula.TargetAC, static_cast<int32>(Vision.Cover));
		PushCombatFeedback(this, FText::Format(
			NSLOCTEXT("TC", "AttackMiss", "{0}未命中：1d20({1}) + {2} = {3} ＜ AC {4}"),
			FText::FromString(AdvTag), FText::AsNumber(HitDie), FText::AsNumber(Formula.AttackBonus + BlessBonus),
			FText::AsNumber(HitTotal), FText::AsNumber(Formula.TargetAC)), false);
		EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
		return;
	}

	const int64 DamageSeed = FTCDeterministicRandom::DeriveSubSeed(AttackSeed, FName(TEXT("DamageRoll")));
	FTCDiceExpr EffectiveDice = Formula.DamageDice;
	if (bCrit)
	{
		EffectiveDice.Count *= 2;
	}

	const int32 Damage = FMath::Max(1, UTCDnDRuleLibrary::RollDiceExpr(EffectiveDice, DamageSeed));

	bLastAttackHit = true;
	if (TargetASC)
	{
		UTCCombatActionCatalog::ApplyGasDamage(SourceASC, TargetASC, static_cast<float>(Damage));
	}
	else
	{
		TargetAttributes->ApplyDirectDamage(static_cast<float>(Damage), MakeEffectContext(Handle, ActorInfo));
	}

	// 震荡猛击附加效果：目标体质豁免（DC = 8 + 熟练 + 力量调整值），失败倒地 1 轮
	bool bAppliedProne = false;
	if (bIsPowerStrike && TargetASC && TargetAttributes->GetHealth() > 0.f)
	{
		const int32 StrMod = UTCRuleResolver::GetAbilityModifierFromASC(SourceASC, TCTags::Ability::Strength);
		const int32 Prof = FMath::RoundToInt(SourceASC->GetNumericAttribute(UTCAttributeSet::GetProficiencyBonusAttribute()));
		const int32 SaveDC = 8 + Prof + StrMod;
		const int32 TargetConMod = UTCRuleResolver::GetAbilityModifierFromASC(TargetASC, TCTags::Ability::Constitution);
		const int32 SaveRoll = FTCDeterministicRandom::RollDie(20, FTCDeterministicRandom::DeriveSubSeed(AttackSeed, FName(TEXT("PowerStrikeSave"))));
		if (SaveRoll + TargetConMod < SaveDC)
		{
			const FGameplayEffectContextHandle ProneCtx = SourceASC->MakeEffectContext();
			const FActiveGameplayEffectHandle ProneHandle = SourceASC->ApplyGameplayEffectToTarget(
				UTCGE_Status_Prone::StaticClass()->GetDefaultObject<UGameplayEffect>(), TargetASC, 1.f, ProneCtx);
			if (ProneHandle.IsValid())
			{
				FTCTurnEffectSpec Spec;
				Spec.InstanceId = FGuid::NewGuid();
				Spec.StatusId = FName(TEXT("Prone"));
				Spec.ConditionTag = TCTags::State::Prone;
				Spec.SourceId = AttackerId;
				Spec.TargetId = TargetId;
				Spec.RemainingRounds = 1;
				Spec.TickPhase = ETCTurnTickPhase::OnTargetTurnEnd;
				TargetASC->RegisterTurnEffect(Spec, ProneHandle);
				bAppliedProne = true;
			}
		}
	}

	if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
	{
		FTCWorldEvent HitEvent;
		HitEvent.EventTag = TCTags::Cue::CombatHit;
		HitEvent.InstigatorId = AttackerId;
		HitEvent.TargetId = TargetId;
		HitEvent.PayloadInt = Damage;
		HitEvent.PayloadName = FName(*FString::Printf(TEXT("%s%sd20(%d)+%d=%d_vs_AC%d"),
			bCrit ? TEXT("CRIT_") : TEXT(""), *Formula.WeaponName, HitDie, Formula.AttackBonus + BlessBonus, HitTotal, Formula.TargetAC));
		Ledger->EmitWorldEvent(HitEvent);
	}

	UE_LOG(LogTCRPG, Log, TEXT("[Attack] %s -> %s %s（%s, %s1d20(%d)+%d=%d vs AC %d, 高地+%d）造成 %d 点伤害（剩余 %.1f）"),
		*SourceASC->GetOwnerActor()->GetName(), *TargetId.ToString(),
		bCrit ? TEXT("暴击命中") : TEXT("命中"),
		*Formula.WeaponName, *AdvTag,
		HitDie, Formula.AttackBonus + BlessBonus, HitTotal, Formula.TargetAC, Formula.bHighGround ? 2 : 0,
		Damage, TargetAttributes->GetHealth());

	const FString ProneSuffix = bAppliedProne ? TEXT(" · 目标倒地!") : TEXT("");
	PushCombatFeedback(this, FText::Format(
		bCrit ? NSLOCTEXT("TC", "AttackCrit", "{0}暴击！造成 {1} 点伤害{2}")
		      : NSLOCTEXT("TC", "AttackHit", "{0}命中，造成 {1} 点伤害{2}"),
		FText::FromString(AdvTag), FText::AsNumber(Damage), FText::FromString(ProneSuffix)), false);

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}
