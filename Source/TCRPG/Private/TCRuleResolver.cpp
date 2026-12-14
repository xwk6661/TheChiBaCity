// Copyright TheChiBaCity. All Rights Reserved.

#include "TCRuleResolver.h"
#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCDnDRuleLibrary.h"
#include "TCGameplayTags.h"
#include "TCStatusRuleCatalog.h"

namespace
{
	float ReadAttributeValue(const UTCAbilitySystemComponent* ASC, const FGameplayAttribute& Attribute)
	{
		return ASC ? ASC->GetNumericAttribute(Attribute) : 0.f;
	}
}

int32 UTCRuleResolver::GetAbilityModifierFromASC(const UTCAbilitySystemComponent* ASC, FGameplayTag AbilityTag)
{
	if (!ASC || !AbilityTag.IsValid())
	{
		return 0;
	}

	using namespace TCTags;
	float Score = 10.f;
	if (AbilityTag.MatchesTag(Ability::Strength))
	{
		Score = ReadAttributeValue(ASC, UTCAttributeSet::GetStrengthAttribute());
	}
	else if (AbilityTag.MatchesTag(Ability::Dexterity))
	{
		Score = ReadAttributeValue(ASC, UTCAttributeSet::GetDexterityAttribute());
	}
	else if (AbilityTag.MatchesTag(Ability::Constitution))
	{
		Score = ReadAttributeValue(ASC, UTCAttributeSet::GetConstitutionAttribute());
	}
	else if (AbilityTag.MatchesTag(Ability::Intelligence))
	{
		Score = ReadAttributeValue(ASC, UTCAttributeSet::GetIntelligenceAttribute());
	}
	else if (AbilityTag.MatchesTag(Ability::Wisdom))
	{
		Score = ReadAttributeValue(ASC, UTCAttributeSet::GetWisdomAttribute());
	}
	else if (AbilityTag.MatchesTag(Ability::Charisma))
	{
		Score = ReadAttributeValue(ASC, UTCAttributeSet::GetCharismaAttribute());
	}

	return UTCDnDRuleLibrary::GetAbilityModifier(FMath::RoundToInt(Score));
}

int32 UTCRuleResolver::GetSkillModifierFromASC(const UTCAbilitySystemComponent* ASC, FGameplayTag SkillTag, TArray<FTCModifierBreakdown>* OutBreakdown)
{
	if (!ASC || !SkillTag.IsValid())
	{
		return 0;
	}

	const FGameplayTag AbilityTag = UTCDnDRuleLibrary::GetAbilityTagForSkill(SkillTag);
	const int32 AbilityMod = GetAbilityModifierFromASC(ASC, AbilityTag);
	const int32 ProfBonus = FMath::RoundToInt(ReadAttributeValue(ASC, UTCAttributeSet::GetProficiencyBonusAttribute()));
	const bool bProficient = ASC->IsProficient(SkillTag);
	const int32 SkillRank = ASC->GetSkillRank(SkillTag);

	int32 Total = AbilityMod + SkillRank;
	if (bProficient)
	{
		Total += ProfBonus;
	}

	if (OutBreakdown)
	{
		OutBreakdown->Add(FTCModifierBreakdown(NSLOCTEXT("TC", "AttrMod", "属性调整值"), AbilityMod));
		if (bProficient)
		{
			OutBreakdown->Add(FTCModifierBreakdown(NSLOCTEXT("TC", "ProfBonus", "熟练加值"), ProfBonus));
		}
		if (SkillRank != 0)
		{
			OutBreakdown->Add(FTCModifierBreakdown(NSLOCTEXT("TC", "SkillRank", "技能等级"), SkillRank));
		}
	}

	return Total;
}

void UTCRuleResolver::ComputeCheckModifiers(
	const UTCAbilitySystemComponent* ASC,
	FGameplayTag SkillTag,
	TArray<FTCModifierBreakdown>& OutBreakdown,
	int32& OutTotalBonus,
	ETCAdvantageMode& OutAdvMode)
{
	OutBreakdown.Reset();
	OutTotalBonus = 0;

	if (!ASC)
	{
		// 没有 ASC 时保留调用方显式请求的优/劣势
		return;
	}

	OutTotalBonus = GetSkillModifierFromASC(ASC, SkillTag, &OutBreakdown);

	// 调用方显式请求的优/劣势（如对话中的 Help）作为初值，再与 ASC 状态来源合并；
	// 优势与劣势同时存在时由 CombineAdvantage 按 5e 规则抵消。
	bool bAnyAdvantage = (OutAdvMode == ETCAdvantageMode::Advantage);
	bool bAnyDisadvantage = (OutAdvMode == ETCAdvantageMode::Disadvantage);
	for (const FTCModifierBreakdown& Entry : OutBreakdown)
	{
		bAnyAdvantage |= Entry.bGrantsAdvantage;
		bAnyDisadvantage |= Entry.bGrantsDisadvantage;
	}

	if (UTCStatusRuleCatalog::HasAnyActiveFlag(ASC, &FTCStatusRule::bAbilityCheckDisadvantage))
	{
		bAnyDisadvantage = true;
		OutBreakdown.Add(FTCModifierBreakdown(NSLOCTEXT("TC", "ConditionDisadvantage", "状态劣势"), 0));
		OutBreakdown.Last().bGrantsDisadvantage = true;
	}

	OutAdvMode = UTCDnDRuleLibrary::CombineAdvantage(bAnyAdvantage, bAnyDisadvantage);
}
