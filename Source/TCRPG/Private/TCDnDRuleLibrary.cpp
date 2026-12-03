// Copyright TheChiBaCity. All Rights Reserved.

#include "TCDnDRuleLibrary.h"
#include "TCGameplayTags.h"
#include "TCDeterministicRandom.h"

int32 UTCDnDRuleLibrary::GetAbilityModifier(int32 Score)
{
	return FMath::FloorToInt((static_cast<float>(Score) - 10.f) / 2.f);
}

int32 UTCDnDRuleLibrary::GetProficiencyBonus(int32 Level)
{
	const int32 SafeLevel = FMath::Max(1, Level);
	return 2 + (SafeLevel - 1) / 4;
}

int32 UTCDnDRuleLibrary::GetPassiveScore(int32 SkillModifier, bool bAdvantage, bool bDisadvantage)
{
	int32 Result = 10 + SkillModifier;
	if (bAdvantage && !bDisadvantage)
	{
		Result += 5;
	}
	else if (bDisadvantage && !bAdvantage)
	{
		Result -= 5;
	}
	return Result;
}

ETCAdvantageMode UTCDnDRuleLibrary::CombineAdvantage(bool bAdvantage, bool bDisadvantage)
{
	if (bAdvantage && bDisadvantage)
	{
		return ETCAdvantageMode::Normal;
	}
	if (bAdvantage)
	{
		return ETCAdvantageMode::Advantage;
	}
	if (bDisadvantage)
	{
		return ETCAdvantageMode::Disadvantage;
	}
	return ETCAdvantageMode::Normal;
}

int32 UTCDnDRuleLibrary::GetCoverACBonus(ETCCoverLevel Cover)
{
	switch (Cover)
	{
	case ETCCoverLevel::Half:
		return 2;
	case ETCCoverLevel::ThreeQuarters:
		return 5;
	case ETCCoverLevel::Total:
		return 99;
	default:
		return 0;
	}
}

int32 UTCDnDRuleLibrary::ComputeArmorClass(int32 BaseAC, int32 DexModifier, int32 MaxDexCap, ETCCoverLevel Cover)
{
	int32 EffectiveDex = DexModifier;
	if (MaxDexCap >= 0)
	{
		EffectiveDex = FMath::Min(DexModifier, MaxDexCap);
	}

	return BaseAC + EffectiveDex + GetCoverACBonus(Cover);
}

FGameplayTag UTCDnDRuleLibrary::GetAbilityTagForSkill(FGameplayTag SkillTag)
{
	using namespace TCTags;

	if (SkillTag.MatchesTag(Skill::Athletics))
	{
		return Ability::Strength;
	}
	if (SkillTag.MatchesTag(Skill::Acrobatics) || SkillTag.MatchesTag(Skill::SleightOfHand) || SkillTag.MatchesTag(Skill::Stealth))
	{
		return Ability::Dexterity;
	}
	if (SkillTag.MatchesTag(Skill::Arcana) || SkillTag.MatchesTag(Skill::History) || SkillTag.MatchesTag(Skill::Investigation)
		|| SkillTag.MatchesTag(Skill::Nature) || SkillTag.MatchesTag(Skill::Religion))
	{
		return Ability::Intelligence;
	}
	if (SkillTag.MatchesTag(Skill::AnimalHandling) || SkillTag.MatchesTag(Skill::Insight) || SkillTag.MatchesTag(Skill::Medicine)
		|| SkillTag.MatchesTag(Skill::Perception) || SkillTag.MatchesTag(Skill::Survival))
	{
		return Ability::Wisdom;
	}
	if (SkillTag.MatchesTag(Skill::Deception) || SkillTag.MatchesTag(Skill::Intimidation) || SkillTag.MatchesTag(Skill::Performance)
		|| SkillTag.MatchesTag(Skill::Persuasion))
	{
		return Ability::Charisma;
	}

	return FGameplayTag();
}

FTCRollResult UTCDnDRuleLibrary::RollCheck(const FTCRollRequest& Request, int32 TotalBonus, int64 Seed, const TArray<FTCModifierBreakdown>& Breakdown)
{
	FTCRollResult Result;
	Result.DC = Request.DC;
	Result.TotalBonus = TotalBonus;
	Result.Breakdown = Breakdown;

	const int32 Die1 = FTCDeterministicRandom::RollDie(20, Seed);
	const int32 Die2 = FTCDeterministicRandom::RollDie(20, FTCDeterministicRandom::DeriveSubSeed(Seed, FName(TEXT("SecondDie"))));

	Result.RawDie1 = Die1;
	Result.RawDie2 = Die2;
	Result.AppliedAdvMode = Request.BaseAdvMode;

	switch (Request.BaseAdvMode)
	{
	case ETCAdvantageMode::Advantage:
		Result.ChosenDie = FMath::Max(Die1, Die2);
		break;
	case ETCAdvantageMode::Disadvantage:
		Result.ChosenDie = FMath::Min(Die1, Die2);
		break;
	default:
		Result.ChosenDie = Die1;
		break;
	}

	Result.BonusDieTotal = 0;
	for (const FTCModifierBreakdown& Entry : Breakdown)
	{
		// 主加值已由 TotalBonus 汇总；此处仅累加显式辅助骰（Guidance 等由调用方写入 DeltaValue 并标记来源）
		if (Entry.SourceLabel.ToString().Contains(TEXT("Guidance")))
		{
			Result.BonusDieTotal += Entry.DeltaValue;
		}
	}

	Result.FinalTotal = Result.ChosenDie + Result.TotalBonus + Result.BonusDieTotal;
	Result.bCritSuccess = (Result.ChosenDie == 20);
	Result.bCritFail = (Result.ChosenDie == 1);
	Result.bSuccess = Result.bCritSuccess || (!Result.bCritFail && Result.FinalTotal >= Request.DC);

	return Result;
}

int32 UTCDnDRuleLibrary::RollDiceExpr(const FTCDiceExpr& Expr, int64 Seed)
{
	const int32 Rolled = FTCDeterministicRandom::RollDice(FMath::Max(0, Expr.Count), FMath::Max(1, Expr.Sides), Seed);
	return Rolled + Expr.FlatBonus;
}
