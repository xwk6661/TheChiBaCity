// Copyright TheChiBaCity. All Rights Reserved.

#include "TCCombatActionCatalog.h"
#include "TCItemCatalog.h"
#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCRuleResolver.h"
#include "TCDnDRuleLibrary.h"
#include "TCStatusEffects.h"
#include "TCStatusRuleCatalog.h"
#include "TCGameplayTags.h"
#include "TCDeterministicRandom.h"
#include "TCInterfaces.h"
#include "TCWorldLedgerSubsystem.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	FGameplayTag TagFromString(const FString& Raw)
	{
		FString Trimmed = Raw;
		Trimmed.TrimStartAndEndInline();
		return Trimmed.IsEmpty() ? FGameplayTag() : FGameplayTag::RequestGameplayTag(FName(*Trimmed), false);
	}

	TArray<FName> NameList(const FString& Raw)
	{
		TArray<FName> Out;
		TArray<FString> Parts;
		Raw.ParseIntoArray(Parts, TEXT("|"), true);
		for (FString Part : Parts)
		{
			Part.TrimStartAndEndInline();
			if (!Part.IsEmpty())
			{
				Out.Add(FName(*Part));
			}
		}
		return Out;
	}

	TArray<FGameplayTag> TagList(const FString& Raw)
	{
		TArray<FGameplayTag> Out;
		for (const FName& Name : NameList(Raw))
		{
			if (const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(Name, false); Tag.IsValid())
			{
				Out.Add(Tag);
			}
		}
		return Out;
	}

	FTCDiceExpr DiceFromString(const FString& Raw, FGameplayTag DamageType = FGameplayTag())
	{
		FTCDiceExpr Out;
		Out.DamageTypeTag = DamageType;

		FString Text = Raw;
		Text.TrimStartAndEndInline();
		Text.ToLowerInline();
		if (Text.IsEmpty())
		{
			return Out;
		}

		int32 DIndex = INDEX_NONE;
		Text.FindChar(TEXT('d'), DIndex);
		if (DIndex == INDEX_NONE)
		{
			Out.Count = 0;
			Out.Sides = 0;
			Out.FlatBonus = FCString::Atoi(*Text);
			return Out;
		}

		Out.Count = FMath::Max(1, FCString::Atoi(*Text.Left(DIndex)));
		FString Right = Text.Mid(DIndex + 1);
		int32 SignIndex = INDEX_NONE;
		if (Right.FindChar(TEXT('+'), SignIndex) || Right.FindChar(TEXT('-'), SignIndex))
		{
			const FString SidesText = Right.Left(SignIndex);
			const FString BonusText = Right.Mid(SignIndex);
			Out.Sides = FMath::Max(1, FCString::Atoi(*SidesText));
			Out.FlatBonus = FCString::Atoi(*BonusText);
		}
		else
		{
			Out.Sides = FMath::Max(1, FCString::Atoi(*Right));
		}
		return Out;
	}

	bool ParseBool(const FString& Raw)
	{
		return Raw.Equals(TEXT("1"), ESearchCase::IgnoreCase)
			|| Raw.Equals(TEXT("true"), ESearchCase::IgnoreCase)
			|| Raw.Equals(TEXT("yes"), ESearchCase::IgnoreCase);
	}

	int32 ParseInt(const FString& Raw, int32 Fallback = 0)
	{
		return Raw.IsEmpty() ? Fallback : FCString::Atoi(*Raw);
	}

	float ParseFloat(const FString& Raw, float Fallback = 0.f)
	{
		return Raw.IsEmpty() ? Fallback : FCString::Atof(*Raw);
	}

	ETCAbilityExecutionKind ParseExecutionKind(const FString& Raw)
	{
		const FString Key = Raw.ToLower();
		if (Key == TEXT("opposedskill")) return ETCAbilityExecutionKind::OpposedSkill;
		if (Key == TEXT("savingthrowdamage")) return ETCAbilityExecutionKind::SavingThrowDamage;
		if (Key == TEXT("savingthrowstatus")) return ETCAbilityExecutionKind::SavingThrowStatus;
		if (Key == TEXT("heal")) return ETCAbilityExecutionKind::Heal;
		if (Key == TEXT("partystatus")) return ETCAbilityExecutionKind::PartyStatus;
		if (Key == TEXT("thrownaoe")) return ETCAbilityExecutionKind::ThrownAoE;
		if (Key == TEXT("selfheal")) return ETCAbilityExecutionKind::SelfHeal;
		if (Key == TEXT("selfstatus")) return ETCAbilityExecutionKind::SelfStatus;
		if (Key == TEXT("movementboost")) return ETCAbilityExecutionKind::MovementBoost;
		if (Key == TEXT("finisher")) return ETCAbilityExecutionKind::Finisher;
		return ETCAbilityExecutionKind::GasAttack;
	}

	ETCActionCostType ParseCostType(const FString& Raw)
	{
		return Raw.Equals(TEXT("BonusAction"), ESearchCase::IgnoreCase)
			? ETCActionCostType::BonusAction
			: ETCActionCostType::Action;
	}

	ETCCombatTargetMode ParseTargetMode(const FString& Raw)
	{
		const FString Key = Raw.ToLower();
		if (Key == TEXT("self")) return ETCCombatTargetMode::Self;
		if (Key == TEXT("ally")) return ETCCombatTargetMode::Ally;
		if (Key == TEXT("anyunit")) return ETCCombatTargetMode::AnyUnit;
		if (Key == TEXT("celloraoe")) return ETCCombatTargetMode::CellOrAoE;
		return ETCCombatTargetMode::Hostile;
	}

	ETCSaveDCFormula ParseDCFormula(const FString& Raw)
	{
		const FString Key = Raw.ToLower();
		if (Key == TEXT("fixed")) return ETCSaveDCFormula::Fixed;
		if (Key == TEXT("strength")) return ETCSaveDCFormula::Strength;
		return ETCSaveDCFormula::Spellcasting;
	}

	ETCStatusApplyTarget ParseStatusTarget(const FString& Raw)
	{
		const FString Key = Raw.ToLower();
		if (Key == TEXT("source")) return ETCStatusApplyTarget::Source;
		if (Key == TEXT("target")) return ETCStatusApplyTarget::Target;
		if (Key == TEXT("party")) return ETCStatusApplyTarget::Party;
		return ETCStatusApplyTarget::None;
	}

	ETCTurnTickPhase ParseTickPhase(const FString& Raw)
	{
		const FString Key = Raw.ToLower();
		if (Key == TEXT("sourceturnstart")) return ETCTurnTickPhase::OnSourceTurnStart;
		if (Key == TEXT("targetturnstart")) return ETCTurnTickPhase::OnTargetTurnStart;
		if (Key == TEXT("sourceturnend")) return ETCTurnTickPhase::OnSourceTurnEnd;
		if (Key == TEXT("roundstart")) return ETCTurnTickPhase::OnRoundStart;
		return ETCTurnTickPhase::OnTargetTurnEnd;
	}

	ETCAbilityVfxStyle ParseVfxStyle(const FString& Raw)
	{
		const FString Key = Raw.ToLower();
		if (Key == TEXT("impact")) return ETCAbilityVfxStyle::Impact;
		if (Key == TEXT("rangedbolt")) return ETCAbilityVfxStyle::RangedBolt;
		if (Key == TEXT("firethrow")) return ETCAbilityVfxStyle::FireThrow;
		if (Key == TEXT("poisonthrow")) return ETCAbilityVfxStyle::PoisonThrow;
		if (Key == TEXT("radiant")) return ETCAbilityVfxStyle::Radiant;
		if (Key == TEXT("heal")) return ETCAbilityVfxStyle::Heal;
		if (Key == TEXT("buff")) return ETCAbilityVfxStyle::Buff;
		if (Key == TEXT("shove")) return ETCAbilityVfxStyle::Shove;
		return ETCAbilityVfxStyle::None;
	}

	TArray<FString> SplitCsvLine(const FString& Line)
	{
		TArray<FString> Cells;
		Line.ParseIntoArray(Cells, TEXT(","), false);
		for (FString& Cell : Cells)
		{
			Cell.TrimStartAndEndInline();
		}
		return Cells;
	}

	bool ReadActionCsvRows(TArray<TArray<FString>>& OutRows, TMap<FString, int32>& OutHeader)
	{
		const FString FullPath = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Data/DT_CombatActions.csv"));
		FString Raw;
		if (!FFileHelper::LoadFileToString(Raw, *FullPath))
		{
			return false;
		}

		TArray<FString> Lines;
		Raw.ParseIntoArrayLines(Lines, false);
		bool bHeaderRead = false;
		for (const FString& Line : Lines)
		{
			if (Line.IsEmpty() || Line.StartsWith(TEXT("#")))
			{
				continue;
			}
			const TArray<FString> Cells = SplitCsvLine(Line);
			if (!bHeaderRead)
			{
				for (int32 Index = 0; Index < Cells.Num(); ++Index)
				{
					OutHeader.Add(Cells[Index], Index);
				}
				bHeaderRead = true;
				continue;
			}
			OutRows.Add(Cells);
		}
		return OutRows.Num() > 0;
	}

	FString Cell(const TArray<FString>& Row, const TMap<FString, int32>& Header, const TCHAR* Column)
	{
		const int32* Index = Header.Find(Column);
		return (Index && Row.IsValidIndex(*Index)) ? Row[*Index] : FString();
	}

	FTCCombatActionDef MakeActionDef(
		FName Id,
		const TCHAR* Name,
		const TCHAR* Desc,
		const TCHAR* Badge,
		ETCActionCostType Cost,
		int32 SpellLv,
		int32 Range,
		int32 AoERadius,
		ETCCombatTargetMode TargetMode,
		bool bConc,
		bool bOutCombat,
		FName ReqItem,
		const TCHAR* EffectText)
	{
		FTCCombatActionDef Def;
		Def.AbilityId = Id;
		Def.DisplayName = FText::FromString(Name);
		Def.ShortDescription = FText::FromString(Desc);
		Def.IconBadge = Badge;
		Def.CostType = Cost;
		Def.SpellLevel = SpellLv;
		Def.RangeCells = Range;
		Def.AoERadiusCells = AoERadius;
		Def.TargetMode = TargetMode;
		Def.bRequiresConcentration = bConc;
		Def.bAllowOutOfCombat = bOutCombat;
		Def.RequiredItemId = ReqItem;
		Def.DamageOrEffectText = EffectText;
		return Def;
	}
}

const TArray<FTCCombatActionDef>& UTCCombatActionCatalog::GetAllActionDefs()
{
	static const TArray<FTCCombatActionDef> Defs = []()
	{
		TArray<FTCCombatActionDef> Out;
		auto Add = [&Out](FTCCombatActionDef Def)
		{
			Out.Add(MoveTemp(Def));
		};
		auto SetAnim = [](FTCCombatActionDef& Def, const TCHAR* Slots, float Rate = 1.f,
			bool bCycle = false, bool bLegacy = false)
		{
			Def.AnimationSlots = NameList(Slots);
			Def.AnimationRate = Rate;
			Def.bCycleAnimationSlots = bCycle;
			Def.bLegacyMeleeFallback = bLegacy;
		};
		auto SetPayload = [](FTCCombatActionDef& Def, const TCHAR* Dice, const TCHAR* DamageType)
		{
			Def.PayloadDice = DiceFromString(Dice, TagFromString(DamageType));
		};
		auto SetSave = [](FTCCombatActionDef& Def, const TCHAR* SaveAbility, ETCSaveDCFormula Formula,
			int32 FixedDC = 10, const TCHAR* CastAbility = nullptr)
		{
			Def.SaveAbilityTag = TagFromString(SaveAbility);
			Def.SaveDCFormula = Formula;
			Def.FixedSaveDC = FixedDC;
			if (CastAbility)
			{
				Def.SaveDCAbilityTag = TagFromString(CastAbility);
			}
		};
		auto SetStatus = [](FTCCombatActionDef& Def, const TCHAR* StatusId, int32 Rounds,
			ETCTurnTickPhase Phase, ETCStatusApplyTarget Target)
		{
			Def.AppliedStatusId = FName(StatusId);
			Def.StatusRounds = Rounds;
			Def.StatusTickPhase = Phase;
			Def.StatusTarget = Target;
		};
		auto SetHitStatus = [](FTCCombatActionDef& Def, const TCHAR* StatusId, const TCHAR* SaveAbility,
			ETCSaveDCFormula Formula, int32 Rounds, ETCTurnTickPhase Phase)
		{
			Def.HitStatusId = FName(StatusId);
			Def.HitStatusSaveAbilityTag = TagFromString(SaveAbility);
			Def.HitStatusSaveDCFormula = Formula;
			Def.HitStatusRounds = Rounds;
			Def.HitStatusTickPhase = Phase;
		};

		FTCCombatActionDef Attack = MakeActionDef(FName(TEXT("Attack")), TEXT("近战攻击"),
			TEXT("使用主手武器攻击邻近敌人，享受力量/灵巧修正与优劣势判定。"),
			TEXT("斩"), ETCActionCostType::Action, 0, 1, 0, ETCCombatTargetMode::Hostile, false, false, NAME_None, TEXT("1d8+修正"));
		Attack.ExecutionKind = ETCAbilityExecutionKind::GasAttack;
		Attack.AccentColor = FLinearColor(0.78f, 0.58f, 0.30f, 1.f);
		Attack.VfxStyle = ETCAbilityVfxStyle::Impact;
		SetAnim(Attack, TEXT("Melee1|Melee2|Melee3"), 1.15f, true, true);
		Add(Attack);

		FTCCombatActionDef Ranged = MakeActionDef(FName(TEXT("RangedAttack")), TEXT("远程射击"),
			TEXT("使用轻型手弩远距离射击，受掩体(+2/+5 AC)与高地(+2 命中)影响。"),
			TEXT("弩"), ETCActionCostType::Action, 0, 8, 0, ETCCombatTargetMode::Hostile, false, false, NAME_None, TEXT("1d8+敏 穿刺"));
		Ranged.ExecutionKind = ETCAbilityExecutionKind::GasAttack;
		Ranged.bRangedAttack = true;
		Ranged.AccentColor = FLinearColor(0.40f, 0.68f, 0.90f, 1.f);
		Ranged.VfxStyle = ETCAbilityVfxStyle::RangedBolt;
		SetAnim(Ranged, TEXT("Ranged"), 2.1f);
		Add(Ranged);

		FTCCombatActionDef PowerStrike = MakeActionDef(FName(TEXT("PowerStrike")), TEXT("震荡猛击"),
			TEXT("全力一击：命中造成武器伤害并迫使目标进行体质豁免，失败则倒地(Prone)。"),
			TEXT("震"), ETCActionCostType::Action, 0, 1, 0, ETCCombatTargetMode::Hostile, false, false, NAME_None, TEXT("武器伤+倒地"));
		PowerStrike.ExecutionKind = ETCAbilityExecutionKind::GasAttack;
		PowerStrike.AccentColor = FLinearColor(0.86f, 0.48f, 0.32f, 1.f);
		PowerStrike.VfxStyle = ETCAbilityVfxStyle::Shove;
		SetHitStatus(PowerStrike, TEXT("Prone"), TEXT("Ability.Constitution"),
			ETCSaveDCFormula::Strength, 1, ETCTurnTickPhase::OnTargetTurnEnd);
		SetAnim(PowerStrike, TEXT("Heavy"), 1.1f);
		Add(PowerStrike);

		FTCCombatActionDef BlindingStrike = MakeActionDef(FName(TEXT("BlindingStrike")), TEXT("致盲击"),
			TEXT("瞄准眼部的一击：命中造成武器伤害，目标体质豁免失败则目盲 2 轮。"),
			TEXT("盲"), ETCActionCostType::Action, 0, 1, 0, ETCCombatTargetMode::Hostile, false, false, NAME_None, TEXT("武器伤+目盲"));
		BlindingStrike.ExecutionKind = ETCAbilityExecutionKind::GasAttack;
		BlindingStrike.AccentColor = FLinearColor(0.70f, 0.70f, 0.86f, 1.f);
		BlindingStrike.VfxStyle = ETCAbilityVfxStyle::Impact;
		SetHitStatus(BlindingStrike, TEXT("Blinded"), TEXT("Ability.Constitution"),
			ETCSaveDCFormula::Strength, 2, ETCTurnTickPhase::OnTargetTurnEnd);
		SetAnim(BlindingStrike, TEXT("Melee2"), 1.15f);
		Add(BlindingStrike);

		// 仅由 AI 在极端战况调用（倒地目标已有 2 次死亡豁免失败），不进入玩家技能栏。
		FTCCombatActionDef Coup = MakeActionDef(FName(TEXT("CoupDeGrace")), TEXT("终结一击"),
			TEXT("对相邻且濒死的倒地目标补刀，使其再承受一次死亡豁免失败。"),
			TEXT("终"), ETCActionCostType::Action, 0, 1, 0, ETCCombatTargetMode::Hostile, false, false, NAME_None, TEXT("补刀"));
		Coup.ExecutionKind = ETCAbilityExecutionKind::Finisher;
		Coup.AccentColor = FLinearColor(0.82f, 0.20f, 0.20f, 1.f);
		SetAnim(Coup, TEXT("Melee3"), 1.0f);
		Add(Coup);

		FTCCombatActionDef Shove = MakeActionDef(FName(TEXT("Shove")), TEXT("战术推撞"),
			TEXT("消耗附赠动作进行运动对抗，成功可将邻近敌人击倒(Prone)，为近战提供优势！"),
			TEXT("推"), ETCActionCostType::BonusAction, 0, 1, 0, ETCCombatTargetMode::Hostile, false, false, NAME_None, TEXT("击倒 1 轮"));
		Shove.ExecutionKind = ETCAbilityExecutionKind::OpposedSkill;
		Shove.AccentColor = FLinearColor(0.88f, 0.70f, 0.34f, 1.f);
		Shove.VfxStyle = ETCAbilityVfxStyle::Shove;
		Shove.OpposedAttackerSkill = TagFromString(TEXT("Skill.Athletics"));
		Shove.OpposedDefenderSkills.Add(TagFromString(TEXT("Skill.Athletics")));
		Shove.OpposedDefenderSkills.Add(TagFromString(TEXT("Skill.Acrobatics")));
		SetStatus(Shove, TEXT("Prone"), 1, ETCTurnTickPhase::OnTargetTurnEnd, ETCStatusApplyTarget::Target);
		SetAnim(Shove, TEXT("Shove"), 1.0f);
		Add(Shove);

		FTCCombatActionDef SacredFlame = MakeActionDef(FName(TEXT("SacredFlame")), TEXT("圣火术"),
			TEXT("戏法（不耗法术位）：降下光耀烈焰，目标敏捷豁免失败受 1d8 光耀伤，无视掩体。"),
			TEXT("圣"), ETCActionCostType::Action, 0, 8, 0, ETCCombatTargetMode::Hostile, false, false, NAME_None, TEXT("1d8 光耀"));
		SacredFlame.ExecutionKind = ETCAbilityExecutionKind::SavingThrowDamage;
		SacredFlame.AccentColor = FLinearColor(0.98f, 0.86f, 0.42f, 1.f);
		SacredFlame.VfxStyle = ETCAbilityVfxStyle::Radiant;
		SacredFlame.bIgnoreCover = true;
		SetPayload(SacredFlame, TEXT("1d8"), TEXT("Damage.Radiant"));
		SetSave(SacredFlame, TEXT("Ability.Dexterity"), ETCSaveDCFormula::Spellcasting, 10, TEXT("Ability.Wisdom"));
		SetAnim(SacredFlame, TEXT("Cast"), 1.4f);
		Add(SacredFlame);

		FTCCombatActionDef CureWounds = MakeActionDef(FName(TEXT("CureWounds")), TEXT("疗伤术"),
			TEXT("一环法术：触摸恢复邻近友方或自身 1d8 + 感知调整值 生命值。"),
			TEXT("疗"), ETCActionCostType::Action, 1, 1, 0, ETCCombatTargetMode::Ally, false, true, NAME_None, TEXT("治疗 1d8+感"));
		CureWounds.ExecutionKind = ETCAbilityExecutionKind::Heal;
		CureWounds.AccentColor = FLinearColor(0.38f, 0.84f, 0.56f, 1.f);
		CureWounds.VfxStyle = ETCAbilityVfxStyle::Heal;
		CureWounds.HealDice = DiceFromString(TEXT("1d8"));
		CureWounds.bAddSpellcastingModifier = true;
		SetAnim(CureWounds, TEXT("CastQuick"), 1.1f);
		Add(CureWounds);

		FTCCombatActionDef HealingWord = MakeActionDef(FName(TEXT("HealingWord")), TEXT("治愈真言"),
			TEXT("一环法术（附赠动作）：远程低语治疗 8 格内友方 1d4 + 感知调整值 生命值。"),
			TEXT("愈"), ETCActionCostType::BonusAction, 1, 8, 0, ETCCombatTargetMode::Ally, false, true, NAME_None, TEXT("治疗 1d4+感"));
		HealingWord.ExecutionKind = ETCAbilityExecutionKind::Heal;
		HealingWord.AccentColor = FLinearColor(0.44f, 0.88f, 0.66f, 1.f);
		HealingWord.VfxStyle = ETCAbilityVfxStyle::Heal;
		HealingWord.HealDice = DiceFromString(TEXT("1d4"));
		HealingWord.bAddSpellcastingModifier = true;
		SetAnim(HealingWord, TEXT("CastQuick"), 1.1f);
		Add(HealingWord);

		FTCCombatActionDef Bless = MakeActionDef(FName(TEXT("Bless")), TEXT("祝福术"),
			TEXT("一环专注法术：赐福友方 3 轮，攻击检定额外加 1d4（受伤需体质专注豁免）。"),
			TEXT("福"), ETCActionCostType::Action, 1, 8, 0, ETCCombatTargetMode::Ally, true, false, NAME_None, TEXT("命中 +1d4"));
		Bless.ExecutionKind = ETCAbilityExecutionKind::PartyStatus;
		Bless.AccentColor = FLinearColor(0.92f, 0.78f, 0.36f, 1.f);
		Bless.VfxStyle = ETCAbilityVfxStyle::Buff;
		SetStatus(Bless, TEXT("Bless"), 3, ETCTurnTickPhase::OnSourceTurnStart, ETCStatusApplyTarget::Party);
		SetAnim(Bless, TEXT("CastLong"), 1.7f);
		Add(Bless);

		FTCCombatActionDef HoldPerson = MakeActionDef(FName(TEXT("HoldPerson")), TEXT("定身术"),
			TEXT("一环专注法术：目标感知豁免失败则麻痹 2 轮；近战攻击对其自动重击。"),
			TEXT("定"), ETCActionCostType::Action, 1, 8, 0, ETCCombatTargetMode::Hostile, false, true, NAME_None, TEXT("麻痹 2 轮"));
		HoldPerson.ExecutionKind = ETCAbilityExecutionKind::SavingThrowStatus;
		HoldPerson.AccentColor = FLinearColor(0.56f, 0.42f, 0.84f, 1.f);
		HoldPerson.VfxStyle = ETCAbilityVfxStyle::Buff;
		SetSave(HoldPerson, TEXT("Ability.Wisdom"), ETCSaveDCFormula::Spellcasting, 10, TEXT("Ability.Wisdom"));
		SetStatus(HoldPerson, TEXT("Paralyzed"), 2, ETCTurnTickPhase::OnTargetTurnEnd, ETCStatusApplyTarget::Target);
		SetAnim(HoldPerson, TEXT("Cast"), 1.4f);
		Add(HoldPerson);

		FTCCombatActionDef FireBomb = MakeActionDef(FName(TEXT("FireBomb")), TEXT("烈火瓶"),
			TEXT("投掷炼金烈火瓶：6 格射程，1 格半径 AoE 造成 1d6 火焰伤害并附加燃烧状态。"),
			TEXT("火"), ETCActionCostType::Action, 0, 6, 1, ETCCombatTargetMode::CellOrAoE, false, false, FName(TEXT("Bomb_AlchemistFire")), TEXT("AoE 1d6+燃烧"));
		FireBomb.ExecutionKind = ETCAbilityExecutionKind::ThrownAoE;
		FireBomb.AccentColor = FLinearColor(0.94f, 0.42f, 0.18f, 1.f);
		FireBomb.VfxStyle = ETCAbilityVfxStyle::FireThrow;
		SetPayload(FireBomb, TEXT("1d6"), TEXT("Damage.Fire"));
		SetStatus(FireBomb, TEXT("Burning"), 2, ETCTurnTickPhase::OnTargetTurnStart, ETCStatusApplyTarget::Target);
		SetAnim(FireBomb, TEXT("Throw"), 1.2f);
		Add(FireBomb);

		FTCCombatActionDef PoisonBomb = MakeActionDef(FName(TEXT("PoisonBomb")), TEXT("蛇涎毒瓶"),
			TEXT("投掷毒瓶：6 格射程，1 格半径 AoE。范围内单位 DC 13 体质豁免，失败受 1d4 毒素伤害并中毒 2 轮。"),
			TEXT("毒"), ETCActionCostType::Action, 0, 6, 1, ETCCombatTargetMode::CellOrAoE, false, false, FName(TEXT("Bomb_PoisonVial")), TEXT("AoE 1d4+中毒"));
		PoisonBomb.ExecutionKind = ETCAbilityExecutionKind::ThrownAoE;
		PoisonBomb.AccentColor = FLinearColor(0.48f, 0.82f, 0.32f, 1.f);
		PoisonBomb.VfxStyle = ETCAbilityVfxStyle::PoisonThrow;
		SetPayload(PoisonBomb, TEXT("1d4"), TEXT("Damage.Poison"));
		SetSave(PoisonBomb, TEXT("Ability.Constitution"), ETCSaveDCFormula::Fixed, 13);
		SetStatus(PoisonBomb, TEXT("Poisoned"), 2, ETCTurnTickPhase::OnTargetTurnEnd, ETCStatusApplyTarget::Target);
		SetAnim(PoisonBomb, TEXT("Throw"), 1.2f);
		Add(PoisonBomb);

		FTCCombatActionDef UsePotion = MakeActionDef(FName(TEXT("UsePotion")), TEXT("治疗药水"),
			TEXT("消耗附赠动作饮用背包中的治疗药水，立即恢复 2d4 + 2 点生命值。"),
			TEXT("药"), ETCActionCostType::BonusAction, 0, 0, 0, ETCCombatTargetMode::Self, false, true, FName(TEXT("Potion_Healing")), TEXT("治疗 2d4+2"));
		UsePotion.ExecutionKind = ETCAbilityExecutionKind::SelfHeal;
		UsePotion.AccentColor = FLinearColor(0.44f, 0.86f, 0.64f, 1.f);
		UsePotion.VfxStyle = ETCAbilityVfxStyle::Heal;
		UsePotion.HealDice = DiceFromString(TEXT("2d4+2"));
		SetAnim(UsePotion, TEXT("CastQuick"), 1.0f);
		Add(UsePotion);

		FTCCombatActionDef Dash = MakeActionDef(FName(TEXT("Dash")), TEXT("疾走"),
			TEXT("消耗本回合主行动，立即翻倍当前移动力预算（+60 单位 / 30ft）。"),
			TEXT("奔"), ETCActionCostType::Action, 0, 0, 0, ETCCombatTargetMode::Self, false, false, NAME_None, TEXT("+30ft 移动"));
		Dash.ExecutionKind = ETCAbilityExecutionKind::MovementBoost;
		Dash.AccentColor = FLinearColor(0.42f, 0.74f, 0.90f, 1.f);
		Dash.VfxStyle = ETCAbilityVfxStyle::Buff;
		Dash.MovementBonusUnits = 60;
		SetAnim(Dash, TEXT("Sprint"), 1.0f);
		Add(Dash);

		FTCCombatActionDef Disengage = MakeActionDef(FName(TEXT("Disengage")), TEXT("撤离"),
			TEXT("消耗主行动进入撤离姿态：本回合离开敌人威胁区不会触发借机攻击。"),
			TEXT("撤"), ETCActionCostType::Action, 0, 0, 0, ETCCombatTargetMode::Self, false, false, NAME_None, TEXT("免借机攻击"));
		Disengage.ExecutionKind = ETCAbilityExecutionKind::SelfStatus;
		Disengage.AccentColor = FLinearColor(0.54f, 0.68f, 0.90f, 1.f);
		Disengage.VfxStyle = ETCAbilityVfxStyle::Buff;
		SetStatus(Disengage, TEXT("Disengaged"), 1, ETCTurnTickPhase::OnSourceTurnStart, ETCStatusApplyTarget::Source);
		SetAnim(Disengage, TEXT("DodgeB"), 1.0f);
		Add(Disengage);

		FTCCombatActionDef Dodge = MakeActionDef(FName(TEXT("Dodge")), TEXT("回避"),
			TEXT("消耗主行动专注闪避：直到下回合开始前，敌方对你的攻击均处于劣势。"),
			TEXT("避"), ETCActionCostType::Action, 0, 0, 0, ETCCombatTargetMode::Self, false, false, NAME_None, TEXT("受击劣势"));
		Dodge.ExecutionKind = ETCAbilityExecutionKind::SelfStatus;
		Dodge.AccentColor = FLinearColor(0.58f, 0.64f, 0.92f, 1.f);
		Dodge.VfxStyle = ETCAbilityVfxStyle::Buff;
		SetStatus(Dodge, TEXT("Dodging"), 1, ETCTurnTickPhase::OnSourceTurnStart, ETCStatusApplyTarget::Source);
		SetAnim(Dodge, TEXT("DodgeF"), 1.0f);
		Add(Dodge);

		// CSV 优先覆盖内置定义：策划可改数值、动画槽、状态与表现，不需要改回合机分支。
		TArray<TArray<FString>> Rows;
		TMap<FString, int32> Header;
		if (ReadActionCsvRows(Rows, Header))
		{
			for (const TArray<FString>& Row : Rows)
			{
				const FName AbilityId = FName(*Cell(Row, Header, TEXT("AbilityId")));
				if (AbilityId.IsNone())
				{
					continue;
				}

				FTCCombatActionDef* Existing = Out.FindByPredicate(
					[AbilityId](const FTCCombatActionDef& Def) { return Def.AbilityId == AbilityId; });
				FTCCombatActionDef Parsed;
				FTCCombatActionDef& Def = Existing ? *Existing : Parsed;
				Def.AbilityId = AbilityId;

				const FString DisplayName = Cell(Row, Header, TEXT("DisplayName"));
				if (!DisplayName.IsEmpty()) Def.DisplayName = FText::FromString(DisplayName);
				const FString ShortDescription = Cell(Row, Header, TEXT("ShortDescription"));
				if (!ShortDescription.IsEmpty()) Def.ShortDescription = FText::FromString(ShortDescription);
				const FString IconBadge = Cell(Row, Header, TEXT("IconBadge"));
				if (!IconBadge.IsEmpty()) Def.IconBadge = IconBadge;
				const FString ExecutionKind = Cell(Row, Header, TEXT("ExecutionKind"));
				if (!ExecutionKind.IsEmpty()) Def.ExecutionKind = ParseExecutionKind(ExecutionKind);
				const FString CostType = Cell(Row, Header, TEXT("CostType"));
				if (!CostType.IsEmpty()) Def.CostType = ParseCostType(CostType);
				if (!Cell(Row, Header, TEXT("SpellLevel")).IsEmpty()) Def.SpellLevel = ParseInt(Cell(Row, Header, TEXT("SpellLevel")));
				if (!Cell(Row, Header, TEXT("RangeCells")).IsEmpty()) Def.RangeCells = ParseInt(Cell(Row, Header, TEXT("RangeCells")));
				if (!Cell(Row, Header, TEXT("AoERadiusCells")).IsEmpty()) Def.AoERadiusCells = ParseInt(Cell(Row, Header, TEXT("AoERadiusCells")));
				const FString TargetMode = Cell(Row, Header, TEXT("TargetMode"));
				if (!TargetMode.IsEmpty()) Def.TargetMode = ParseTargetMode(TargetMode);
				if (!Cell(Row, Header, TEXT("RangedAttack")).IsEmpty()) Def.bRangedAttack = ParseBool(Cell(Row, Header, TEXT("RangedAttack")));
				if (!Cell(Row, Header, TEXT("RequiresConcentration")).IsEmpty()) Def.bRequiresConcentration = ParseBool(Cell(Row, Header, TEXT("RequiresConcentration")));
				if (!Cell(Row, Header, TEXT("AllowOutOfCombat")).IsEmpty()) Def.bAllowOutOfCombat = ParseBool(Cell(Row, Header, TEXT("AllowOutOfCombat")));
				const FString RequiredItem = Cell(Row, Header, TEXT("RequiredItemId"));
				if (!RequiredItem.IsEmpty()) Def.RequiredItemId = FName(*RequiredItem);
				const FString EffectText = Cell(Row, Header, TEXT("DamageOrEffectText"));
				if (!EffectText.IsEmpty()) Def.DamageOrEffectText = EffectText;

				const FString PayloadDice = Cell(Row, Header, TEXT("PayloadDice"));
				const FString PayloadDamageType = Cell(Row, Header, TEXT("PayloadDamageType"));
				if (!PayloadDice.IsEmpty()) Def.PayloadDice = DiceFromString(PayloadDice, TagFromString(PayloadDamageType));
				const FString HealDice = Cell(Row, Header, TEXT("HealDice"));
				if (!HealDice.IsEmpty()) Def.HealDice = DiceFromString(HealDice);
				if (!Cell(Row, Header, TEXT("AddSpellcastingModifier")).IsEmpty()) Def.bAddSpellcastingModifier = ParseBool(Cell(Row, Header, TEXT("AddSpellcastingModifier")));
				const FString SaveAbility = Cell(Row, Header, TEXT("SaveAbilityTag"));
				if (!SaveAbility.IsEmpty()) Def.SaveAbilityTag = TagFromString(SaveAbility);
				const FString SaveDCFormula = Cell(Row, Header, TEXT("SaveDCFormula"));
				if (!SaveDCFormula.IsEmpty()) Def.SaveDCFormula = ParseDCFormula(SaveDCFormula);
				const FString SaveDCAbility = Cell(Row, Header, TEXT("SaveDCAbilityTag"));
				if (!SaveDCAbility.IsEmpty()) Def.SaveDCAbilityTag = TagFromString(SaveDCAbility);
				if (!Cell(Row, Header, TEXT("FixedSaveDC")).IsEmpty()) Def.FixedSaveDC = ParseInt(Cell(Row, Header, TEXT("FixedSaveDC")));
				if (!Cell(Row, Header, TEXT("HalfDamageOnSave")).IsEmpty()) Def.bHalfDamageOnSave = ParseBool(Cell(Row, Header, TEXT("HalfDamageOnSave")));
				const FString AppliedStatus = Cell(Row, Header, TEXT("AppliedStatusId"));
				if (!AppliedStatus.IsEmpty()) Def.AppliedStatusId = FName(*AppliedStatus);
				if (!Cell(Row, Header, TEXT("StatusRounds")).IsEmpty()) Def.StatusRounds = ParseInt(Cell(Row, Header, TEXT("StatusRounds")));
				const FString StatusTickPhase = Cell(Row, Header, TEXT("StatusTickPhase"));
				if (!StatusTickPhase.IsEmpty()) Def.StatusTickPhase = ParseTickPhase(StatusTickPhase);
				const FString StatusTarget = Cell(Row, Header, TEXT("StatusTarget"));
				if (!StatusTarget.IsEmpty()) Def.StatusTarget = ParseStatusTarget(StatusTarget);
				if (!Cell(Row, Header, TEXT("IgnoreCover")).IsEmpty()) Def.bIgnoreCover = ParseBool(Cell(Row, Header, TEXT("IgnoreCover")));
				const FString OpposedAttacker = Cell(Row, Header, TEXT("OpposedAttackerSkill"));
				if (!OpposedAttacker.IsEmpty()) Def.OpposedAttackerSkill = TagFromString(OpposedAttacker);
				const FString OpposedDefenders = Cell(Row, Header, TEXT("OpposedDefenderSkills"));
				if (!OpposedDefenders.IsEmpty()) Def.OpposedDefenderSkills = TagList(OpposedDefenders);
				const FString HitStatus = Cell(Row, Header, TEXT("HitStatusId"));
				if (!HitStatus.IsEmpty()) Def.HitStatusId = FName(*HitStatus);
				const FString HitStatusSave = Cell(Row, Header, TEXT("HitStatusSaveAbilityTag"));
				if (!HitStatusSave.IsEmpty()) Def.HitStatusSaveAbilityTag = TagFromString(HitStatusSave);
				const FString HitStatusFormula = Cell(Row, Header, TEXT("HitStatusSaveDCFormula"));
				if (!HitStatusFormula.IsEmpty()) Def.HitStatusSaveDCFormula = ParseDCFormula(HitStatusFormula);
				const FString HitStatusDCAbility = Cell(Row, Header, TEXT("HitStatusSaveDCAbilityTag"));
				if (!HitStatusDCAbility.IsEmpty()) Def.HitStatusSaveDCAbilityTag = TagFromString(HitStatusDCAbility);
				if (!Cell(Row, Header, TEXT("HitStatusFixedSaveDC")).IsEmpty()) Def.HitStatusFixedSaveDC = ParseInt(Cell(Row, Header, TEXT("HitStatusFixedSaveDC")));
				if (!Cell(Row, Header, TEXT("HitStatusRounds")).IsEmpty()) Def.HitStatusRounds = ParseInt(Cell(Row, Header, TEXT("HitStatusRounds")));
				const FString HitStatusPhase = Cell(Row, Header, TEXT("HitStatusTickPhase"));
				if (!HitStatusPhase.IsEmpty()) Def.HitStatusTickPhase = ParseTickPhase(HitStatusPhase);
				if (!Cell(Row, Header, TEXT("MovementBonusUnits")).IsEmpty()) Def.MovementBonusUnits = ParseInt(Cell(Row, Header, TEXT("MovementBonusUnits")));
				const FString AnimationSlots = Cell(Row, Header, TEXT("AnimationSlots"));
				if (!AnimationSlots.IsEmpty()) Def.AnimationSlots = NameList(AnimationSlots);
				if (!Cell(Row, Header, TEXT("CycleAnimationSlots")).IsEmpty()) Def.bCycleAnimationSlots = ParseBool(Cell(Row, Header, TEXT("CycleAnimationSlots")));
				if (!Cell(Row, Header, TEXT("LegacyMeleeFallback")).IsEmpty()) Def.bLegacyMeleeFallback = ParseBool(Cell(Row, Header, TEXT("LegacyMeleeFallback")));
				if (!Cell(Row, Header, TEXT("AnimationRate")).IsEmpty()) Def.AnimationRate = ParseFloat(Cell(Row, Header, TEXT("AnimationRate")), 1.f);
				const FString VfxStyle = Cell(Row, Header, TEXT("VfxStyle"));
				if (!VfxStyle.IsEmpty()) Def.VfxStyle = ParseVfxStyle(VfxStyle);
				const FString AccentColor = Cell(Row, Header, TEXT("AccentColor"));
				if (!AccentColor.IsEmpty())
				{
					Def.AccentColor = FLinearColor(FColor::FromHex(AccentColor));
				}

				if (!Existing)
				{
					Out.Add(MoveTemp(Parsed));
				}
			}
			UE_LOG(LogTemp, Log, TEXT("[Catalog] 战斗动作 CSV 覆盖 %d 条（DT_CombatActions.csv）"), Rows.Num());
		}
		return Out;
	}();
	return Defs;
}

const FTCCombatActionDef* UTCCombatActionCatalog::FindActionDef(FName AbilityId)
{
	for (const FTCCombatActionDef& Def : GetAllActionDefs())
	{
		if (Def.AbilityId == AbilityId)
		{
			return &Def;
		}
	}
	return nullptr;
}

bool UTCCombatActionCatalog::IsMeleeAction(const FTCCombatActionDef& Def)
{
	switch (Def.ExecutionKind)
	{
	case ETCAbilityExecutionKind::GasAttack:
		return !Def.bRangedAttack;
	case ETCAbilityExecutionKind::OpposedSkill:
		return Def.RangeCells <= 1;
	case ETCAbilityExecutionKind::Finisher:
		return true;
	default:
		return false;
	}
}

UClass* UTCCombatActionCatalog::FindStatusEffectClass(FName StatusId)
{
	static const TMap<FName, UClass*> StatusClasses = {
		{ FName(TEXT("Prone")), UTCGE_Status_Prone::StaticClass() },
		{ FName(TEXT("Poisoned")), UTCGE_Status_Poisoned::StaticClass() },
		{ FName(TEXT("Burning")), UTCGE_Status_Burning::StaticClass() },
		{ FName(TEXT("Bless")), UTCGE_Status_Bless::StaticClass() },
		{ FName(TEXT("Dodging")), UTCGE_Action_Dodge::StaticClass() },
		{ FName(TEXT("Disengaged")), UTCGE_Action_Disengage::StaticClass() },
		{ FName(TEXT("Blinded")), UTCGE_Status_Blinded::StaticClass() },
		{ FName(TEXT("Charmed")), UTCGE_Status_Charmed::StaticClass() },
		{ FName(TEXT("Frightened")), UTCGE_Status_Frightened::StaticClass() },
		{ FName(TEXT("Grappled")), UTCGE_Status_Grappled::StaticClass() },
		{ FName(TEXT("Incapacitated")), UTCGE_Status_Incapacitated::StaticClass() },
		{ FName(TEXT("Paralyzed")), UTCGE_Status_Paralyzed::StaticClass() },
		{ FName(TEXT("Restrained")), UTCGE_Status_Restrained::StaticClass() },
		{ FName(TEXT("Stunned")), UTCGE_Status_Stunned::StaticClass() },
		{ FName(TEXT("Invisible")), UTCGE_Status_Invisible::StaticClass() },
		{ FName(TEXT("Exhaustion")), UTCGE_Status_Exhaustion::StaticClass() }
	};
	UClass* const* Found = StatusClasses.Find(StatusId);
	return Found ? *Found : nullptr;
}

FGameplayTag UTCCombatActionCatalog::FindStatusConditionTag(FName StatusId)
{
	const FTCStatusRule* Rule = UTCStatusRuleCatalog::FindRule(StatusId);
	return Rule ? Rule->ConditionTag : FGameplayTag();
}

FText UTCCombatActionCatalog::GetStatusDisplayName(FName StatusId)
{
	return UTCStatusRuleCatalog::GetDisplayName(StatusId);
}

FText UTCCombatActionCatalog::GetStatusDescription(FName StatusId)
{
	return UTCStatusRuleCatalog::GetDescription(StatusId);
}

int32 UTCCombatActionCatalog::ResolveSaveDC(
	const UTCAbilitySystemComponent* SourceASC,
	FGameplayTag AbilityTag,
	ETCSaveDCFormula Formula,
	int32 FixedDC)
{
	switch (Formula)
	{
	case ETCSaveDCFormula::Fixed:
		return FMath::Max(1, FixedDC);
	case ETCSaveDCFormula::Strength:
	{
		const int32 Prof = SourceASC
			? FMath::RoundToInt(SourceASC->GetNumericAttribute(UTCAttributeSet::GetProficiencyBonusAttribute()))
			: 2;
		const int32 StrMod = UTCRuleResolver::GetAbilityModifierFromASC(SourceASC, TCTags::Ability::Strength);
		return 8 + Prof + StrMod;
	}
	case ETCSaveDCFormula::Spellcasting:
	default:
	{
		const int32 Prof = SourceASC
			? FMath::RoundToInt(SourceASC->GetNumericAttribute(UTCAttributeSet::GetProficiencyBonusAttribute()))
			: 2;
		const FGameplayTag CastAbility = AbilityTag.IsValid() ? AbilityTag : TCTags::Ability::Wisdom;
		const int32 CastMod = UTCRuleResolver::GetAbilityModifierFromASC(SourceASC, CastAbility);
		return 8 + Prof + CastMod;
	}
	}
}

FTCSavingThrowResult UTCCombatActionCatalog::ResolveSavingThrow(
	const UTCAbilitySystemComponent* TargetASC,
	FGameplayTag SaveAbilityTag,
	int32 SaveDC,
	int64 Seed)
{
	FTCSavingThrowResult Result;
	Result.Modifier = UTCRuleResolver::GetAbilityModifierFromASC(TargetASC, SaveAbilityTag);
	Result.AdvantageMode = UTCStatusRuleCatalog::GetSavingThrowAdvantageMode(TargetASC, SaveAbilityTag);
	Result.bAutoFailed = UTCStatusRuleCatalog::AutoFailsSavingThrow(TargetASC, SaveAbilityTag);
	if (Result.bAutoFailed)
	{
		Result.bSaved = false;
		return Result;
	}

	int32 Die = FTCDeterministicRandom::RollDie(20, Seed);
	if (Result.AdvantageMode != ETCAdvantageMode::Normal)
	{
		const int32 Second = FTCDeterministicRandom::RollDie(
			20, FTCDeterministicRandom::DeriveSubSeed(Seed, FName(TEXT("SaveAdvDie"))));
		Die = (Result.AdvantageMode == ETCAdvantageMode::Advantage)
			? FMath::Max(Die, Second)
			: FMath::Min(Die, Second);
	}
	Result.Roll = Die;
	Result.Total = Die + Result.Modifier;
	Result.bSaved = Result.Total >= SaveDC;
	return Result;
}

int32 UTCCombatActionCatalog::ComputeSaveFailChancePct(
	int32 Modifier,
	int32 SaveDC,
	ETCAdvantageMode AdvantageMode,
	bool bAutoFail)
{
	if (bAutoFail)
	{
		return 100;
	}

	int32 FailFaces = 0;
	for (int32 Die = 1; Die <= 20; ++Die)
	{
		if (Die + Modifier < SaveDC)
		{
			++FailFaces;
		}
	}
	float FailChance = static_cast<float>(FailFaces) / 20.f;
	if (AdvantageMode == ETCAdvantageMode::Advantage)
	{
		FailChance *= FailChance;
	}
	else if (AdvantageMode == ETCAdvantageMode::Disadvantage)
	{
		FailChance = 1.f - (1.f - FailChance) * (1.f - FailChance);
	}
	return FMath::Clamp(FMath::RoundToInt(FailChance * 100.f), 0, 100);
}

bool UTCCombatActionCatalog::ApplyActionStatus(
	UTCAbilitySystemComponent* SourceASC,
	UTCAbilitySystemComponent* TargetASC,
	const FTCEntityId& SourceId,
	const FTCEntityId& TargetId,
	FName StatusId,
	int32 Rounds,
	ETCTurnTickPhase TickPhase,
	bool bConcentration)
{
	if (!SourceASC || !TargetASC || StatusId.IsNone())
	{
		return false;
	}

	UClass* EffectClass = FindStatusEffectClass(StatusId);
	UGameplayEffect* Effect = EffectClass ? EffectClass->GetDefaultObject<UGameplayEffect>() : nullptr;
	if (!Effect)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Catalog] 状态 %s 没有可用的 Infinite GE"), *StatusId.ToString());
		return false;
	}

	const FGameplayEffectContextHandle Context = SourceASC->MakeEffectContext();
	const FActiveGameplayEffectHandle Handle = SourceASC->ApplyGameplayEffectToTarget(Effect, TargetASC, 1.f, Context);
	if (!Handle.IsValid())
	{
		return false;
	}

	FTCTurnEffectSpec Spec;
	Spec.InstanceId = FGuid::NewGuid();
	Spec.StatusId = StatusId;
	Spec.ConditionTag = FindStatusConditionTag(StatusId);
	Spec.SourceId = SourceId;
	Spec.TargetId = TargetId;
	Spec.RemainingRounds = FMath::Max(1, Rounds);
	Spec.TickPhase = TickPhase;
	Spec.bIsConcentration = bConcentration;
	TargetASC->RegisterTurnEffect(Spec, Handle);

	if (UWorld* World = TargetASC->GetWorld())
	{
		if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
		{
			FTCWorldEvent StatusEvent;
			StatusEvent.EventTag = TCTags::WorldEvent::StatusChanged;
			StatusEvent.InstigatorId = SourceId;
			StatusEvent.TargetId = TargetId;
			StatusEvent.PayloadName = StatusId;
			StatusEvent.PayloadInt = 1;
			Ledger->EmitWorldEvent(StatusEvent);
		}
	}
	return true;
}

TArray<FTCCombatActionDef> UTCCombatActionCatalog::GetActionsForEntity(const UObject* WorldContext, const FTCEntityId& EntityId)
{
	TArray<FTCCombatActionDef> Result;

	auto AddId = [&Result, WorldContext, &EntityId](FName Id)
	{
		if (const FTCCombatActionDef* Found = FindActionDef(Id))
		{
			FTCCombatActionDef Copy = *Found;
			if (Id == FName(TEXT("Attack")) && WorldContext && EntityId.IsValid())
			{
				FTCDiceExpr Dice;
				int32 Range = 1;
				bool bFin = false;
				bool bRanged = false;
				FString WpnName;
				UTCItemCatalog::ResolveWeaponProfile(WorldContext, EntityId, false, Dice, Range, bFin, bRanged, WpnName);
				Copy.DisplayName = FText::FromString(WpnName);
				Copy.RangeCells = Range;
				Copy.DamageOrEffectText = FString::Printf(TEXT("%dd%d+修正"), Dice.Count, Dice.Sides);
			}
			Result.Add(Copy);
		}
	};

	// 数据驱动：动作集来自角色卡（AbilityIds，CSV 可配）。空则回退内置分支，
	// 保证没有资产的新检出与回归仍按旧行为走。
	if (const FTCCharacterSeed* Seed = UTCItemCatalog::FindCharacterSeed(EntityId))
	{
		if (Seed->AbilityIds.Num() > 0)
		{
			for (const FName& AbilityId : Seed->AbilityIds)
			{
				AddId(AbilityId);
			}
			return Result;
		}
	}

	if (EntityId.Id == FName(TEXT("Party_Cleric")))
	{
		AddId(FName(TEXT("Attack")));
		AddId(FName(TEXT("SacredFlame")));
		AddId(FName(TEXT("HealingWord")));
		AddId(FName(TEXT("CureWounds")));
		AddId(FName(TEXT("Bless")));
		AddId(FName(TEXT("HoldPerson")));
		AddId(FName(TEXT("UsePotion")));
		AddId(FName(TEXT("Dodge")));
		AddId(FName(TEXT("Disengage")));
		AddId(FName(TEXT("Dash")));
	}
	else
	{
		AddId(FName(TEXT("Attack")));
		AddId(FName(TEXT("RangedAttack")));
		AddId(FName(TEXT("PowerStrike")));
		AddId(FName(TEXT("Shove")));
		AddId(FName(TEXT("FireBomb")));
		AddId(FName(TEXT("PoisonBomb")));
		AddId(FName(TEXT("UsePotion")));
		AddId(FName(TEXT("Dash")));
		AddId(FName(TEXT("Disengage")));
		AddId(FName(TEXT("Dodge")));
	}

	return Result;
}

FName UTCCombatActionCatalog::GetDefaultAttackActionId(
	const UObject* WorldContext,
	const FTCEntityId& EntityId,
	bool bPreferRanged)
{
	const TArray<FTCCombatActionDef> Actions = GetActionsForEntity(WorldContext, EntityId);
	const FTCCombatActionDef* FirstAttack = nullptr;
	for (const FTCCombatActionDef& Def : Actions)
	{
		if (Def.ExecutionKind != ETCAbilityExecutionKind::GasAttack)
		{
			continue;
		}
		if (!FirstAttack)
		{
			FirstAttack = &Def;
		}
		if (Def.bRangedAttack == bPreferRanged)
		{
			return Def.AbilityId;
		}
	}
	return FirstAttack ? FirstAttack->AbilityId : NAME_None;
}

FTCResolvedAttackFormula UTCCombatActionCatalog::ResolveAttackFormula(
	const UObject* WorldContext,
	const FTCEntityId& AttackerId,
	const FTCEntityId& TargetId,
	FName AbilityId,
	const FTCVisionResult& Vision)
{
	FTCResolvedAttackFormula Out;
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	const UTCAbilitySystemComponent* SourceASC = Registry ? Registry->FindAbilitySystem(AttackerId) : nullptr;
	const UTCAbilitySystemComponent* TargetASC = Registry ? Registry->FindAbilitySystem(TargetId) : nullptr;

	const FTCCombatActionDef* ActionDef = FindActionDef(AbilityId);
	const bool bRequestRanged = ActionDef ? ActionDef->bRangedAttack : false;
	bool bFinesse = false;
	bool bRanged = false;
	int32 RangeCells = 1;
	UTCItemCatalog::ResolveWeaponProfile(WorldContext, AttackerId, bRequestRanged, Out.DamageDice, RangeCells, bFinesse, bRanged, Out.WeaponName);
	Out.bRanged = bRanged;

	const int32 StrMod = UTCRuleResolver::GetAbilityModifierFromASC(SourceASC, TCTags::Ability::Strength);
	const int32 DexMod = UTCRuleResolver::GetAbilityModifierFromASC(SourceASC, TCTags::Ability::Dexterity);
	const int32 AbilityMod = bRanged ? DexMod : (bFinesse ? FMath::Max(StrMod, DexMod) : StrMod);
	const int32 ProfBonus = SourceASC ? FMath::RoundToInt(SourceASC->GetNumericAttribute(UTCAttributeSet::GetProficiencyBonusAttribute())) : 2;
	const int32 HighGroundBonus = (bRanged && Vision.bHighGroundBonus) ? 2 : 0;

	Out.bHighGround = (HighGroundBonus > 0);
	Out.AttackBonus = AbilityMod + ProfBonus + HighGroundBonus;
	Out.DamageDice.FlatBonus += AbilityMod;

	Out.Modifiers.Add(FTCModifierBreakdown(
		bRanged ? NSLOCTEXT("TC", "DexMod", "敏捷修正")
		        : (bFinesse && DexMod > StrMod ? NSLOCTEXT("TC", "FinMod", "灵巧(敏)") : NSLOCTEXT("TC", "StrMod", "力量修正")),
		AbilityMod));
	Out.Modifiers.Add(FTCModifierBreakdown(NSLOCTEXT("TC", "ProfMod", "熟练加值"), ProfBonus));

	if (HighGroundBonus > 0)
	{
		Out.Modifiers.Add(FTCModifierBreakdown(NSLOCTEXT("TC", "HighGroundMod", "高地远程优势"), HighGroundBonus));
	}

	if (SourceASC && SourceASC->HasMatchingGameplayTag(TCTags::State::Bless))
	{
		Out.BonusDieSides = 4;
		Out.Modifiers.Add(FTCModifierBreakdown(NSLOCTEXT("TC", "BlessMod", "祝福术 (+1d4)"), 2));
	}

	// 目标有效 AC（装备护甲 + 盾牌 + 饰品 + 掩体）；未穿护甲走天然 AC
	const int32 TargetDexMod = UTCRuleResolver::GetAbilityModifierFromASC(TargetASC, TCTags::Ability::Dexterity);
	Out.TargetAC = UTCItemCatalog::ComputeArmorClassWithEquipment(WorldContext, TargetId, TargetDexMod, INDEX_NONE, Vision.Cover, nullptr);

	// 优劣势汇总（严格 5e 抵消）
	bool bAdv = false;
	bool bDisadv = false;

	if (SourceASC)
	{
		if (UTCStatusRuleCatalog::HasAnyActiveFlag(SourceASC, &FTCStatusRule::bSelfAttackAdvantage))
		{
			bAdv = true;
			FTCModifierBreakdown B(NSLOCTEXT("TC", "AdvSelfStatus", "状态：自身攻击优势"), 0);
			B.bGrantsAdvantage = true;
			Out.Modifiers.Add(B);
		}
		if (UTCStatusRuleCatalog::HasAnyActiveFlag(SourceASC, &FTCStatusRule::bSelfAttackDisadvantage))
		{
			bDisadv = true;
			FTCModifierBreakdown B(NSLOCTEXT("TC", "DisadvSelfStatus", "状态：自身攻击劣势"), 0);
			B.bGrantsDisadvantage = true;
			Out.Modifiers.Add(B);
		}
	}

	// 5e：远程攻击在近身（1 格内有敌对存活单位）时投劣势。贴身放冷箭要付出代价，
	// 也让"远程单位被近战缠住"有真实战术后果（预测与结算共用本公式，口径一致）。
	if (bRanged && World && Registry)
	{
		if (const AActor* SelfActor = Registry->FindCharacter(AttackerId))
		{
			if (const ITCCombatant* SelfCombatant = Cast<ITCCombatant>(SelfActor))
			{
				const FGameplayTag SelfFaction = SelfCombatant->GetFactionTag();
				const FVector SelfLoc = SelfActor->GetActorLocation();
				const float EngageRadius = TCGridConstants::CellSizeCm * 1.4f;
				for (const FTCEntityId& OtherId : Registry->GetAllEntityIds())
				{
					if (OtherId == AttackerId)
					{
						continue;
					}
					const AActor* OtherActor = Registry->FindCharacter(OtherId);
					const ITCCombatant* OtherCombatant = Cast<ITCCombatant>(OtherActor);
					if (!OtherActor || !OtherCombatant || !OtherCombatant->IsCombatAlive())
					{
						continue;
					}
					if (OtherCombatant->GetFactionTag() == SelfFaction)
					{
						continue;
					}
					if (FVector::Dist2D(SelfLoc, OtherActor->GetActorLocation()) <= EngageRadius)
					{
						bDisadv = true;
						FTCModifierBreakdown B(NSLOCTEXT("TC", "DisadvRangedMelee", "近身远程劣势（敌人贴身）"), 0);
						B.bGrantsDisadvantage = true;
						Out.Modifiers.Add(B);
						break;
					}
				}
			}
		}
	}

	if (TargetASC)
	{
		if (UTCStatusRuleCatalog::HasAnyActiveFlag(TargetASC, &FTCStatusRule::bIncomingAttackDisadvantage))
		{
			bDisadv = true;
			FTCModifierBreakdown B(NSLOCTEXT("TC", "DisadvIncoming", "目标状态：攻击劣势"), 0);
			B.bGrantsDisadvantage = true;
			Out.Modifiers.Add(B);
		}
		if (UTCStatusRuleCatalog::HasAnyActiveFlag(TargetASC, &FTCStatusRule::bTargetAttackAdvantage))
		{
			bAdv = true;
			FTCModifierBreakdown B(NSLOCTEXT("TC", "AdvTargetStatus", "目标状态：攻击优势"), 0);
			B.bGrantsAdvantage = true;
			Out.Modifiers.Add(B);
		}
		if (!bRanged && UTCStatusRuleCatalog::HasAnyActiveFlag(TargetASC, &FTCStatusRule::bTargetMeleeAttackAdvantage))
		{
			bAdv = true;
			FTCModifierBreakdown B(NSLOCTEXT("TC", "AdvTargetMeleeStatus", "目标状态：近战优势"), 0);
			B.bGrantsAdvantage = true;
			Out.Modifiers.Add(B);
		}
		if (bRanged && UTCStatusRuleCatalog::HasAnyActiveFlag(TargetASC, &FTCStatusRule::bTargetRangedAttackDisadvantage))
		{
			bDisadv = true;
			FTCModifierBreakdown B(NSLOCTEXT("TC", "DisadvTargetRangedStatus", "目标状态：远程劣势"), 0);
			B.bGrantsDisadvantage = true;
			Out.Modifiers.Add(B);
		}
		Out.bMeleeAutoCrit = !bRanged && UTCStatusRuleCatalog::HasAnyActiveFlag(
			TargetASC, &FTCStatusRule::bTargetMeleeAutoCrit);
	}

	Out.AdvMode = UTCDnDRuleLibrary::CombineAdvantage(bAdv, bDisadv);
	Out.HitChancePct = ComputeHitChancePct(Out.AttackBonus, Out.BonusDieSides, Out.TargetAC, Out.AdvMode);
	return Out;
}

int32 UTCCombatActionCatalog::ComputeHitChancePct(int32 AttackBonus, int32 BonusDieSides, int32 TargetAC, ETCAdvantageMode AdvMode)
{
	auto SingleRollHitProb = [AttackBonus, BonusDieSides, TargetAC]() -> float
	{
		const int32 DieSides = FMath::Max(1, BonusDieSides);
		int32 Hits = 0;
		const int32 TotalOutcomes = 20 * (BonusDieSides > 0 ? DieSides : 1);
		for (int32 D20 = 1; D20 <= 20; ++D20)
		{
			for (int32 B = (BonusDieSides > 0 ? 1 : 0); B <= (BonusDieSides > 0 ? DieSides : 0); ++B)
			{
				if (D20 == 20 || (D20 != 1 && D20 + AttackBonus + B >= TargetAC))
				{
					++Hits;
				}
			}
		}
		return static_cast<float>(Hits) / static_cast<float>(TotalOutcomes);
	};

	const float P = SingleRollHitProb();
	float FinalP = P;
	if (AdvMode == ETCAdvantageMode::Advantage)
	{
		FinalP = 1.f - (1.f - P) * (1.f - P);
	}
	else if (AdvMode == ETCAdvantageMode::Disadvantage)
	{
		FinalP = P * P;
	}
	return FMath::Clamp(FMath::RoundToInt(FinalP * 100.f), 5, 99);
}

void UTCCombatActionCatalog::ApplyGasDamage(UTCAbilitySystemComponent* SourceASC, UTCAbilitySystemComponent* TargetASC, float DamageAmount)
{
	if (!TargetASC || DamageAmount <= 0.f)
	{
		return;
	}

	UTCAbilitySystemComponent* InstigatorASC = SourceASC ? SourceASC : TargetASC;
	FGameplayEffectContextHandle Context = InstigatorASC->MakeEffectContext();
	const FGameplayEffectSpecHandle SpecHandle = InstigatorASC->MakeOutgoingSpec(UTCGE_Damage_Instant::StaticClass(), 1.f, Context);
	if (SpecHandle.IsValid() && SpecHandle.Data.IsValid())
	{
		SpecHandle.Data->SetSetByCallerMagnitude(TCTags::Data::Damage, DamageAmount);
		InstigatorASC->ApplyGameplayEffectSpecToTarget(*SpecHandle.Data.Get(), TargetASC);
	}
}

void UTCCombatActionCatalog::ApplyGasHealing(UTCAbilitySystemComponent* SourceASC, UTCAbilitySystemComponent* TargetASC, float HealAmount)
{
	if (!TargetASC || HealAmount <= 0.f)
	{
		return;
	}

	UTCAbilitySystemComponent* InstigatorASC = SourceASC ? SourceASC : TargetASC;
	FGameplayEffectContextHandle Context = InstigatorASC->MakeEffectContext();
	const FGameplayEffectSpecHandle SpecHandle = InstigatorASC->MakeOutgoingSpec(UTCGE_Healing_Instant::StaticClass(), 1.f, Context);
	if (SpecHandle.IsValid() && SpecHandle.Data.IsValid())
	{
		SpecHandle.Data->SetSetByCallerMagnitude(TCTags::Data::Healing, HealAmount);
		InstigatorASC->ApplyGameplayEffectSpecToTarget(*SpecHandle.Data.Get(), TargetASC);
	}
}
