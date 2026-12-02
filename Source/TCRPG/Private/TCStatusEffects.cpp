// Copyright TheChiBaCity. All Rights Reserved.

#include "TCStatusEffects.h"
#include "TCAttributeSet.h"
#include "TCGameplayTags.h"

namespace
{
	void AddArmorClassModifier(UGameplayEffect& Effect, float Amount)
	{
		FGameplayModifierInfo Modifier;
		Modifier.Attribute = UTCAttributeSet::GetArmorClassAttribute();
		Modifier.ModifierOp = EGameplayModOp::Additive;
		Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(FScalableFloat(Amount));
		Effect.Modifiers.Add(Modifier);
	}
}

UTCGE_Status_Prone::UTCGE_Status_Prone()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	InheritableOwnedTagsContainer.AddTag(TCTags::State::Prone);
}

UTCGE_Status_Poisoned::UTCGE_Status_Poisoned()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	InheritableOwnedTagsContainer.AddTag(TCTags::State::Poisoned);
}

UTCGE_Cover_Half::UTCGE_Cover_Half()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	AddArmorClassModifier(*this, 2.f);
}

UTCGE_Cover_ThreeQuarters::UTCGE_Cover_ThreeQuarters()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	AddArmorClassModifier(*this, 5.f);
}

UTCGE_HighGround_Ranged::UTCGE_HighGround_Ranged()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	InheritableOwnedTagsContainer.AddTag(
		FGameplayTag::RequestGameplayTag(FName(TEXT("Combat.Modifier.HighGround")), false));
}
