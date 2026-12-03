// Copyright TheChiBaCity. All Rights Reserved.
// 运行时属性唯一权威源（docs/02 §4.1）。全属性 ReplicatedUsing=OnRep_*，禁止外部再存一份血量表。

#pragma once

#include "CoreMinimal.h"
#include "AttributeSet.h"
#include "AbilitySystemComponent.h"
#include "TCAttributeSet.generated.h"

#define TC_ATTRIBUTE_ACCESSORS(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_GETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_SETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_INITTER(PropertyName)

DECLARE_MULTICAST_DELEGATE_TwoParams(FTCOnAttributeDamaged, float /*Damage*/, const FGameplayEffectContextHandle& /*Context*/);

UCLASS()
class TCRPG_API UTCAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	UTCAttributeSet();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;

	virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

	// ---- 六维基值 ----
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Strength, Category = "TC|Attributes")
	FGameplayAttributeData Strength;
	TC_ATTRIBUTE_ACCESSORS(UTCAttributeSet, Strength);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Dexterity, Category = "TC|Attributes")
	FGameplayAttributeData Dexterity;
	TC_ATTRIBUTE_ACCESSORS(UTCAttributeSet, Dexterity);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Constitution, Category = "TC|Attributes")
	FGameplayAttributeData Constitution;
	TC_ATTRIBUTE_ACCESSORS(UTCAttributeSet, Constitution);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Intelligence, Category = "TC|Attributes")
	FGameplayAttributeData Intelligence;
	TC_ATTRIBUTE_ACCESSORS(UTCAttributeSet, Intelligence);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Wisdom, Category = "TC|Attributes")
	FGameplayAttributeData Wisdom;
	TC_ATTRIBUTE_ACCESSORS(UTCAttributeSet, Wisdom);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Charisma, Category = "TC|Attributes")
	FGameplayAttributeData Charisma;
	TC_ATTRIBUTE_ACCESSORS(UTCAttributeSet, Charisma);

	// ---- 生命与防护 ----
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Health, Category = "TC|Attributes")
	FGameplayAttributeData Health;
	TC_ATTRIBUTE_ACCESSORS(UTCAttributeSet, Health);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxHealth, Category = "TC|Attributes")
	FGameplayAttributeData MaxHealth;
	TC_ATTRIBUTE_ACCESSORS(UTCAttributeSet, MaxHealth);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_TempHealth, Category = "TC|Attributes")
	FGameplayAttributeData TempHealth;
	TC_ATTRIBUTE_ACCESSORS(UTCAttributeSet, TempHealth);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_ArmorClass, Category = "TC|Attributes")
	FGameplayAttributeData ArmorClass;
	TC_ATTRIBUTE_ACCESSORS(UTCAttributeSet, ArmorClass);

	// ---- 移动与先攻 ----
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MovementBudgetUnits, Category = "TC|Attributes")
	FGameplayAttributeData MovementBudgetUnits;
	TC_ATTRIBUTE_ACCESSORS(UTCAttributeSet, MovementBudgetUnits);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxMovementUnits, Category = "TC|Attributes")
	FGameplayAttributeData MaxMovementUnits;
	TC_ATTRIBUTE_ACCESSORS(UTCAttributeSet, MaxMovementUnits);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_InitiativeBonus, Category = "TC|Attributes")
	FGameplayAttributeData InitiativeBonus;
	TC_ATTRIBUTE_ACCESSORS(UTCAttributeSet, InitiativeBonus);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_ProficiencyBonus, Category = "TC|Attributes")
	FGameplayAttributeData ProficiencyBonus;
	TC_ATTRIBUTE_ACCESSORS(UTCAttributeSet, ProficiencyBonus);

	// ---- 回合经济资源 ----
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_ActionPoints, Category = "TC|Attributes")
	FGameplayAttributeData ActionPoints;
	TC_ATTRIBUTE_ACCESSORS(UTCAttributeSet, ActionPoints);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_BonusActionPoints, Category = "TC|Attributes")
	FGameplayAttributeData BonusActionPoints;
	TC_ATTRIBUTE_ACCESSORS(UTCAttributeSet, BonusActionPoints);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_ReactionPoints, Category = "TC|Attributes")
	FGameplayAttributeData ReactionPoints;
	TC_ATTRIBUTE_ACCESSORS(UTCAttributeSet, ReactionPoints);

	// ---- 法术位 ----
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_SpellSlot_Lv1, Category = "TC|Attributes")
	FGameplayAttributeData SpellSlot_Lv1;
	TC_ATTRIBUTE_ACCESSORS(UTCAttributeSet, SpellSlot_Lv1);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxSpellSlot_Lv1, Category = "TC|Attributes")
	FGameplayAttributeData MaxSpellSlot_Lv1;
	TC_ATTRIBUTE_ACCESSORS(UTCAttributeSet, MaxSpellSlot_Lv1);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_SpellSlot_Lv2, Category = "TC|Attributes")
	FGameplayAttributeData SpellSlot_Lv2;
	TC_ATTRIBUTE_ACCESSORS(UTCAttributeSet, SpellSlot_Lv2);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxSpellSlot_Lv2, Category = "TC|Attributes")
	FGameplayAttributeData MaxSpellSlot_Lv2;
	TC_ATTRIBUTE_ACCESSORS(UTCAttributeSet, MaxSpellSlot_Lv2);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_SpellSlot_Lv3, Category = "TC|Attributes")
	FGameplayAttributeData SpellSlot_Lv3;
	TC_ATTRIBUTE_ACCESSORS(UTCAttributeSet, SpellSlot_Lv3);

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxSpellSlot_Lv3, Category = "TC|Attributes")
	FGameplayAttributeData MaxSpellSlot_Lv3;
	TC_ATTRIBUTE_ACCESSORS(UTCAttributeSet, MaxSpellSlot_Lv3);

	// ---- Meta 属性（不复制）----
	UPROPERTY(BlueprintReadOnly, Category = "TC|Attributes")
	FGameplayAttributeData IncomingDamage;
	TC_ATTRIBUTE_ACCESSORS(UTCAttributeSet, IncomingDamage);

	UPROPERTY(BlueprintReadOnly, Category = "TC|Attributes")
	FGameplayAttributeData IncomingHealing;
	TC_ATTRIBUTE_ACCESSORS(UTCAttributeSet, IncomingHealing);

	/** 伤害落地回调（TCCombat 用于专注 CON 豁免与死亡分流） */
	FTCOnAttributeDamaged OnDamaged;

	/** 回合开始重置行动/附赠/反应/移动预算 */
	void ResetTurnResources(bool bIsSurprised);

	/** 服务端直接结算伤害（仅兼容过渡或非 GE 场景；正式战斗走 UTCGE_Damage_Instant + UTCDamageExecution） */
	void ApplyDirectDamage(float Damage, const FGameplayEffectContextHandle& Context);

	/** 服务端直接治疗 */
	void ApplyDirectHealing(float Healing);

	/** 受伤后专注 CON 豁免（DC = max(10, floor(Damage/2))，失败移除全部专注 GE） */
	void CheckConcentrationSave(float Damage);

protected:
	UFUNCTION()
	void OnRep_Strength(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_Dexterity(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_Constitution(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_Intelligence(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_Wisdom(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_Charisma(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_Health(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_MaxHealth(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_TempHealth(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_ArmorClass(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_MovementBudgetUnits(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_MaxMovementUnits(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_InitiativeBonus(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_ProficiencyBonus(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_ActionPoints(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_BonusActionPoints(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_ReactionPoints(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_SpellSlot_Lv1(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_MaxSpellSlot_Lv1(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_SpellSlot_Lv2(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_MaxSpellSlot_Lv2(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_SpellSlot_Lv3(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_MaxSpellSlot_Lv3(const FGameplayAttributeData& OldValue);

private:
	void ClampHealthValues();
};
