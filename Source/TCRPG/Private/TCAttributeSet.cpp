// Copyright TheChiBaCity. All Rights Reserved.

#include "TCAttributeSet.h"
#include "TCAbilitySystemComponent.h"
#include "TCDnDRuleLibrary.h"
#include "TCDeterministicRandom.h"
#include "TCGameplayTags.h"
#include "TCCoreTypes.h"
#include "TCLog.h"
#include "TCSaveSubsystem.h"
#include "Engine/GameInstance.h"
#include "GameplayEffectExtension.h"
#include "Net/UnrealNetwork.h"

UTCAttributeSet::UTCAttributeSet()
{
	// 六维基值默认 10（调整值 0），便于白盒与无头用例断言
	InitStrength(10.f);
	InitDexterity(10.f);
	InitConstitution(10.f);
	InitIntelligence(10.f);
	InitWisdom(10.f);
	InitCharisma(10.f);

	InitMaxHealth(12.f);
	InitHealth(12.f);
	InitTempHealth(0.f);
	InitArmorClass(10.f);

	InitMaxMovementUnits(static_cast<float>(TCGridConstants::DefaultMovementBudget));
	InitMovementBudgetUnits(static_cast<float>(TCGridConstants::DefaultMovementBudget));
	InitInitiativeBonus(0.f);
	InitProficiencyBonus(2.f);

	InitActionPoints(1.f);
	InitBonusActionPoints(1.f);
	InitReactionPoints(1.f);

	InitMaxSpellSlot_Lv1(2.f);
	InitSpellSlot_Lv1(2.f);
	InitMaxSpellSlot_Lv2(0.f);
	InitSpellSlot_Lv2(0.f);
	InitMaxSpellSlot_Lv3(0.f);
	InitSpellSlot_Lv3(0.f);

	InitIncomingDamage(0.f);
	InitIncomingHealing(0.f);
}

void UTCAttributeSet::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION_NOTIFY(UTCAttributeSet, Strength, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTCAttributeSet, Dexterity, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTCAttributeSet, Constitution, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTCAttributeSet, Intelligence, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTCAttributeSet, Wisdom, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTCAttributeSet, Charisma, COND_None, REPNOTIFY_Always);

	DOREPLIFETIME_CONDITION_NOTIFY(UTCAttributeSet, Health, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTCAttributeSet, MaxHealth, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTCAttributeSet, TempHealth, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTCAttributeSet, ArmorClass, COND_None, REPNOTIFY_Always);

	DOREPLIFETIME_CONDITION_NOTIFY(UTCAttributeSet, MovementBudgetUnits, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTCAttributeSet, MaxMovementUnits, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTCAttributeSet, InitiativeBonus, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTCAttributeSet, ProficiencyBonus, COND_None, REPNOTIFY_Always);

	DOREPLIFETIME_CONDITION_NOTIFY(UTCAttributeSet, ActionPoints, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTCAttributeSet, BonusActionPoints, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTCAttributeSet, ReactionPoints, COND_None, REPNOTIFY_Always);

	DOREPLIFETIME_CONDITION_NOTIFY(UTCAttributeSet, SpellSlot_Lv1, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTCAttributeSet, MaxSpellSlot_Lv1, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTCAttributeSet, SpellSlot_Lv2, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTCAttributeSet, MaxSpellSlot_Lv2, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTCAttributeSet, SpellSlot_Lv3, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UTCAttributeSet, MaxSpellSlot_Lv3, COND_None, REPNOTIFY_Always);
}

void UTCAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);

	if (Attribute == GetHealthAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxHealth());
	}
	else if (Attribute == GetTempHealthAttribute())
	{
		NewValue = FMath::Max(NewValue, 0.f);
	}
	else if (Attribute == GetMovementBudgetUnitsAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, FMath::Max(GetMaxMovementUnits() * 2.f, 0.f));
	}
	else if (Attribute == GetActionPointsAttribute() || Attribute == GetBonusActionPointsAttribute() || Attribute == GetReactionPointsAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, 1.f);
	}
	else if (Attribute == GetSpellSlot_Lv1Attribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxSpellSlot_Lv1());
	}
	else if (Attribute == GetSpellSlot_Lv2Attribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxSpellSlot_Lv2());
	}
	else if (Attribute == GetSpellSlot_Lv3Attribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxSpellSlot_Lv3());
	}
}

void UTCAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);

	if (Data.EvaluatedData.Attribute == GetIncomingDamageAttribute())
	{
		const float LocalDamage = GetIncomingDamage();
		SetIncomingDamage(0.f);

		if (LocalDamage > 0.f)
		{
			ApplyDirectDamage(LocalDamage, Data.EffectSpec.GetContext());
		}
		return;
	}

	if (Data.EvaluatedData.Attribute == GetIncomingHealingAttribute())
	{
		const float LocalHealing = GetIncomingHealing();
		SetIncomingHealing(0.f);

		if (LocalHealing > 0.f)
		{
			ApplyDirectHealing(LocalHealing);
		}
		return;
	}

	ClampHealthValues();
}

void UTCAttributeSet::ClampHealthValues()
{
	SetHealth(FMath::Clamp(GetHealth(), 0.f, GetMaxHealth()));
	SetTempHealth(FMath::Max(GetTempHealth(), 0.f));
}

void UTCAttributeSet::ApplyDirectDamage(float Damage, const FGameplayEffectContextHandle& Context)
{
	if (Damage <= 0.f)
	{
		return;
	}

	float RemainingDamage = Damage;
	const float CurrentTemp = GetTempHealth();
	if (CurrentTemp > 0.f)
	{
		const float Absorbed = FMath::Min(CurrentTemp, RemainingDamage);
		SetTempHealth(CurrentTemp - Absorbed);
		RemainingDamage -= Absorbed;
	}

	if (RemainingDamage > 0.f)
	{
		const float NewHealth = FMath::Clamp(GetHealth() - RemainingDamage, 0.f, GetMaxHealth());
		SetHealth(NewHealth);
	}

	UE_LOG(LogTCRPG, Verbose, TEXT("[AttributeSet] 受到 %.1f 伤害（TempHP=%.1f，HP=%.1f/%.1f）"),
		Damage, GetTempHealth(), GetHealth(), GetMaxHealth());

	CheckConcentrationSave(Damage);
	OnDamaged.Broadcast(Damage, Context);
}

void UTCAttributeSet::ApplyDirectHealing(float Healing)
{
	if (Healing <= 0.f)
	{
		return;
	}

	const float NewHealth = FMath::Clamp(GetHealth() + Healing, 0.f, GetMaxHealth());
	SetHealth(NewHealth);

	// 被治疗救起：生命回到正值即结束"倒地濒死"（清除昏迷标签，角色侧监听后起身）
	if (NewHealth > 0.f)
	{
		if (UTCAbilitySystemComponent* ASC = Cast<UTCAbilitySystemComponent>(GetOwningAbilitySystemComponent()))
		{
			if (ASC->HasMatchingGameplayTag(TCTags::State::Unconscious))
			{
				ASC->RemoveLooseGameplayTag(TCTags::State::Unconscious);
			}
		}
	}

	UE_LOG(LogTCRPG, Verbose, TEXT("[AttributeSet] 恢复 %.1f 生命（%.1f/%.1f）"),
		Healing, GetHealth(), GetMaxHealth());
}

void UTCAttributeSet::CheckConcentrationSave(float Damage)
{
	if (Damage <= 0.f || GetHealth() <= 0.f)
	{
		return;
	}

	UTCAbilitySystemComponent* ASC = Cast<UTCAbilitySystemComponent>(GetOwningAbilitySystemComponent());
	if (!ASC)
	{
		return;
	}

	bool bHasConcentration = ASC->HasMatchingGameplayTag(TCTags::State::Concentration);
	if (!bHasConcentration)
	{
		for (const FTCRegisteredTurnEffect& Effect : ASC->GetTurnEffects())
		{
			if (Effect.Spec.bIsConcentration)
			{
				bHasConcentration = true;
				break;
			}
		}
	}

	if (!bHasConcentration)
	{
		return;
	}

	const int32 SaveDC = FMath::Max(10, FMath::FloorToInt(Damage / 2.f));
	const int32 ConMod = UTCDnDRuleLibrary::GetAbilityModifier(FMath::RoundToInt(GetConstitution()));

	// 确定性口径（docs/03 §5）：存档种子 + 受伤者 GUID +（受伤后 HP、DC）。
	// 同档同状态结果可复现，换档换骰面；不再使用与存档无关的固定种子。
	int64 SaveSeed = 0;
	if (const UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr)
	{
		if (const UTCSaveSubsystem* SaveSubsystem = GameInstance->GetSubsystem<UTCSaveSubsystem>())
		{
			SaveSeed = SaveSubsystem->GetSaveSeed();
		}
	}
	const FName SaveContext(*FString::Printf(TEXT("ConcentrationSave:%d:%d"),
		FMath::RoundToInt(GetHealth() * 100.f), SaveDC));
	const int64 Seed = FTCDeterministicRandom::MakeSeed(
		SaveSeed ^ static_cast<int64>(SaveDC), ASC->GetOwnerEntityId().DeterministicGuid, SaveContext);
	const int32 Roll = FTCDeterministicRandom::RollDie(20, Seed);
	const int32 Total = Roll + ConMod;

	if (Total < SaveDC)
	{
		// 跨 ASC 清理：祝福术等登记在队友 ASC 上的专注效果一并移除
		const int32 Removed = ASC->RemoveAllConcentrationEffects();
		if (ASC->HasMatchingGameplayTag(TCTags::State::Concentration))
		{
			ASC->RemoveLooseGameplayTag(TCTags::State::Concentration);
		}
		UE_LOG(LogTCRPG, Log, TEXT("[Concentration] %s 专注 CON 豁免失败（%d+%d=%d < DC %d），打断 %d 个效果"),
			*GetNameSafe(GetOwningActor()), Roll, ConMod, Total, SaveDC, Removed);
	}
	else
	{
		UE_LOG(LogTCRPG, Log, TEXT("[Concentration] %s 专注 CON 豁免成功（%d+%d=%d >= DC %d）"),
			*GetNameSafe(GetOwningActor()), Roll, ConMod, Total, SaveDC);
	}
}

void UTCAttributeSet::ResetTurnResources(bool bIsSurprised)
{
	SetMovementBudgetUnits(GetMaxMovementUnits());
	SetActionPoints(bIsSurprised ? 0.f : 1.f);
	SetBonusActionPoints(bIsSurprised ? 0.f : 1.f);
	SetReactionPoints(bIsSurprised ? 0.f : 1.f);
}

void UTCAttributeSet::OnRep_Strength(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTCAttributeSet, Strength, OldValue);
}

void UTCAttributeSet::OnRep_Dexterity(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTCAttributeSet, Dexterity, OldValue);
}

void UTCAttributeSet::OnRep_Constitution(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTCAttributeSet, Constitution, OldValue);
}

void UTCAttributeSet::OnRep_Intelligence(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTCAttributeSet, Intelligence, OldValue);
}

void UTCAttributeSet::OnRep_Wisdom(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTCAttributeSet, Wisdom, OldValue);
}

void UTCAttributeSet::OnRep_Charisma(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTCAttributeSet, Charisma, OldValue);
}

void UTCAttributeSet::OnRep_Health(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTCAttributeSet, Health, OldValue);
}

void UTCAttributeSet::OnRep_MaxHealth(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTCAttributeSet, MaxHealth, OldValue);
}

void UTCAttributeSet::OnRep_TempHealth(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTCAttributeSet, TempHealth, OldValue);
}

void UTCAttributeSet::OnRep_ArmorClass(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTCAttributeSet, ArmorClass, OldValue);
}

void UTCAttributeSet::OnRep_MovementBudgetUnits(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTCAttributeSet, MovementBudgetUnits, OldValue);
}

void UTCAttributeSet::OnRep_MaxMovementUnits(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTCAttributeSet, MaxMovementUnits, OldValue);
}

void UTCAttributeSet::OnRep_InitiativeBonus(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTCAttributeSet, InitiativeBonus, OldValue);
}

void UTCAttributeSet::OnRep_ProficiencyBonus(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTCAttributeSet, ProficiencyBonus, OldValue);
}

void UTCAttributeSet::OnRep_ActionPoints(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTCAttributeSet, ActionPoints, OldValue);
}

void UTCAttributeSet::OnRep_BonusActionPoints(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTCAttributeSet, BonusActionPoints, OldValue);
}

void UTCAttributeSet::OnRep_ReactionPoints(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTCAttributeSet, ReactionPoints, OldValue);
}

void UTCAttributeSet::OnRep_SpellSlot_Lv1(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTCAttributeSet, SpellSlot_Lv1, OldValue);
}

void UTCAttributeSet::OnRep_MaxSpellSlot_Lv1(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTCAttributeSet, MaxSpellSlot_Lv1, OldValue);
}

void UTCAttributeSet::OnRep_SpellSlot_Lv2(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTCAttributeSet, SpellSlot_Lv2, OldValue);
}

void UTCAttributeSet::OnRep_MaxSpellSlot_Lv2(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTCAttributeSet, MaxSpellSlot_Lv2, OldValue);
}

void UTCAttributeSet::OnRep_SpellSlot_Lv3(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTCAttributeSet, SpellSlot_Lv3, OldValue);
}

void UTCAttributeSet::OnRep_MaxSpellSlot_Lv3(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UTCAttributeSet, MaxSpellSlot_Lv3, OldValue);
}
