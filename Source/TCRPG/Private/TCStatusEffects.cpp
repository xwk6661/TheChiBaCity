// Copyright TheChiBaCity. All Rights Reserved.

#include "TCStatusEffects.h"
#include "TCAttributeSet.h"
#include "TCGameplayTags.h"
#include "GameplayEffectComponents/TargetTagsGameplayEffectComponent.h"

namespace
{
	void SetupGrantedTargetTag(UGameplayEffect* Effect, TArray<TObjectPtr<UGameplayEffectComponent>>& GEComponents, const FGameplayTag& Tag, const TCHAR* CompName = TEXT("TargetTagsComp"))
	{
		if (!Effect || !Tag.IsValid())
		{
			return;
		}
		UTargetTagsGameplayEffectComponent* Comp = Effect->CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(CompName);
		if (Comp)
		{
			FInheritedTagContainer TagMods;
			TagMods.AddTag(Tag);
			Comp->SetAndApplyTargetTagChanges(TagMods);
			GEComponents.Add(Comp);
		}
	}
}

UTCDamageExecution::UTCDamageExecution()
{
}

void UTCDamageExecution::Execute_Implementation(
	const FGameplayEffectCustomExecutionParameters& ExecutionParams,
	FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const
{
	const FGameplayEffectSpec& Spec = ExecutionParams.GetOwningSpec();
	const float RawDamage = FMath::Max(0.f, Spec.GetSetByCallerMagnitude(TCTags::Data::Damage, false, 0.f));
	if (RawDamage > 0.f)
	{
		OutExecutionOutput.AddOutputModifier(
			FGameplayModifierEvaluatedData(UTCAttributeSet::GetIncomingDamageAttribute(), EGameplayModOp::Additive, RawDamage));
	}
}

UTCGE_Damage_Instant::UTCGE_Damage_Instant()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;
	FGameplayEffectExecutionDefinition ExecDef;
	ExecDef.CalculationClass = UTCDamageExecution::StaticClass();
	Executions.Add(ExecDef);
}

UTCGE_Healing_Instant::UTCGE_Healing_Instant()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;

	FGameplayModifierInfo HealMod;
	HealMod.Attribute = UTCAttributeSet::GetIncomingHealingAttribute();
	HealMod.ModifierOp = EGameplayModOp::Additive;
	FSetByCallerFloat SetByCaller;
	SetByCaller.DataTag = TCTags::Data::Healing;
	HealMod.ModifierMagnitude = FGameplayEffectModifierMagnitude(SetByCaller);
	Modifiers.Add(HealMod);
}

UTCGE_Status_Prone::UTCGE_Status_Prone()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	SetupGrantedTargetTag(this, GEComponents, TCTags::State::Prone);
}

UTCGE_Status_Poisoned::UTCGE_Status_Poisoned()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	SetupGrantedTargetTag(this, GEComponents, TCTags::State::Poisoned);
}

UTCGE_Status_Burning::UTCGE_Status_Burning()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	SetupGrantedTargetTag(this, GEComponents, TCTags::State::Burning);
}

UTCGE_Status_Bless::UTCGE_Status_Bless()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	SetupGrantedTargetTag(this, GEComponents, TCTags::State::Bless);
}

UTCGE_Action_Dodge::UTCGE_Action_Dodge()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	SetupGrantedTargetTag(this, GEComponents, TCTags::State::Dodging);
}

UTCGE_Action_Disengage::UTCGE_Action_Disengage()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	UTargetTagsGameplayEffectComponent* Comp = CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(TEXT("TargetTagsComp"));
	if (Comp)
	{
		FInheritedTagContainer TagMods;
		TagMods.AddTag(TCTags::Action::Disengage);
		TagMods.AddTag(TCTags::State::Disengaged);
		Comp->SetAndApplyTargetTagChanges(TagMods);
		GEComponents.Add(Comp);
	}
}

UTCGE_HighGround_Ranged::UTCGE_HighGround_Ranged()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	SetupGrantedTargetTag(this, GEComponents, TCTags::Combat::HighGround);
}

UTCGE_Status_Blinded::UTCGE_Status_Blinded()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	SetupGrantedTargetTag(this, GEComponents, TCTags::State::Blinded);
}

UTCGE_Status_Charmed::UTCGE_Status_Charmed()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	SetupGrantedTargetTag(this, GEComponents, TCTags::State::Charmed);
}

UTCGE_Status_Frightened::UTCGE_Status_Frightened()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	SetupGrantedTargetTag(this, GEComponents, TCTags::State::Frightened);
}

UTCGE_Status_Grappled::UTCGE_Status_Grappled()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	SetupGrantedTargetTag(this, GEComponents, TCTags::State::Grappled);
}

UTCGE_Status_Incapacitated::UTCGE_Status_Incapacitated()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	SetupGrantedTargetTag(this, GEComponents, TCTags::State::Incapacitated);
}

UTCGE_Status_Paralyzed::UTCGE_Status_Paralyzed()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	SetupGrantedTargetTag(this, GEComponents, TCTags::State::Paralyzed);
}

UTCGE_Status_Restrained::UTCGE_Status_Restrained()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	SetupGrantedTargetTag(this, GEComponents, TCTags::State::Restrained);
}

UTCGE_Status_Stunned::UTCGE_Status_Stunned()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	SetupGrantedTargetTag(this, GEComponents, TCTags::State::Stunned);
}

UTCGE_Status_Invisible::UTCGE_Status_Invisible()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	SetupGrantedTargetTag(this, GEComponents, TCTags::State::Invisible);
}

UTCGE_Status_Exhaustion::UTCGE_Status_Exhaustion()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	SetupGrantedTargetTag(this, GEComponents, TCTags::State::Exhaustion);
}
