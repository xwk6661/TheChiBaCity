// Copyright TheChiBaCity. All Rights Reserved.

#include "TCCombatActionCatalog.h"
#include "TCItemCatalog.h"
#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCRuleResolver.h"
#include "TCDnDRuleLibrary.h"
#include "TCStatusEffects.h"
#include "TCGameplayTags.h"
#include "Engine/World.h"

namespace
{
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
	static TArray<FTCCombatActionDef> Defs;
	if (Defs.Num() == 0)
	{
		Defs.Add(MakeActionDef(FName(TEXT("Attack")), TEXT("近战攻击"),
			TEXT("使用主手武器攻击邻近敌人，享受力量/灵巧修正与优劣势判定。"),
			TEXT("斩"), ETCActionCostType::Action, 0, 1, 0, ETCCombatTargetMode::Hostile, false, false, NAME_None, TEXT("1d8+修正")));

		Defs.Add(MakeActionDef(FName(TEXT("RangedAttack")), TEXT("远程射击"),
			TEXT("使用轻型手弩远距离射击，受掩体(+2/+5 AC)与高地(+2 命中)影响。"),
			TEXT("弩"), ETCActionCostType::Action, 0, 8, 0, ETCCombatTargetMode::Hostile, false, false, NAME_None, TEXT("1d8+敏 穿刺")));

		Defs.Add(MakeActionDef(FName(TEXT("PowerStrike")), TEXT("震荡猛击"),
			TEXT("全力一击：命中造成武器伤害并迫使目标进行体质豁免，失败则倒地(Prone)。"),
			TEXT("震"), ETCActionCostType::Action, 0, 1, 0, ETCCombatTargetMode::Hostile, false, false, NAME_None, TEXT("武器伤+倒地")));

		Defs.Add(MakeActionDef(FName(TEXT("Shove")), TEXT("战术推撞"),
			TEXT("消耗附赠动作进行运动对抗，成功可将邻近敌人击倒(Prone)，为近战提供优势！"),
			TEXT("推"), ETCActionCostType::BonusAction, 0, 1, 0, ETCCombatTargetMode::Hostile, false, false, NAME_None, TEXT("击倒 1 轮")));

		Defs.Add(MakeActionDef(FName(TEXT("SacredFlame")), TEXT("圣火术"),
			TEXT("戏法（不耗法术位）：降下光耀烈焰，目标敏捷豁免失败受 1d8 光耀伤，无视掩体。"),
			TEXT("圣"), ETCActionCostType::Action, 0, 8, 0, ETCCombatTargetMode::Hostile, false, false, NAME_None, TEXT("1d8 光耀")));

		Defs.Add(MakeActionDef(FName(TEXT("CureWounds")), TEXT("疗伤术"),
			TEXT("一环法术：触摸恢复邻近友方或自身 1d8 + 感知调整值 生命值。"),
			TEXT("疗"), ETCActionCostType::Action, 1, 1, 0, ETCCombatTargetMode::Ally, false, true, NAME_None, TEXT("治疗 1d8+感")));

		Defs.Add(MakeActionDef(FName(TEXT("HealingWord")), TEXT("治愈真言"),
			TEXT("一环法术（附赠动作）：远程低语治疗 8 格内友方 1d4 + 感知调整值 生命值。"),
			TEXT("愈"), ETCActionCostType::BonusAction, 1, 8, 0, ETCCombatTargetMode::Ally, false, true, NAME_None, TEXT("治疗 1d4+感")));

		Defs.Add(MakeActionDef(FName(TEXT("Bless")), TEXT("祝福术"),
			TEXT("一环专注法术：赐福友方 3 轮，攻击检定额外加 1d4（受伤需体质专注豁免）。"),
			TEXT("福"), ETCActionCostType::Action, 1, 8, 0, ETCCombatTargetMode::Ally, true, false, NAME_None, TEXT("命中 +1d4")));

		Defs.Add(MakeActionDef(FName(TEXT("FireBomb")), TEXT("烈火瓶"),
			TEXT("投掷炼金烈火瓶：6 格射程，1 格半径 AoE 造成 1d6 火焰伤害并附加燃烧状态。"),
			TEXT("火"), ETCActionCostType::Action, 0, 6, 1, ETCCombatTargetMode::CellOrAoE, false, false, FName(TEXT("Bomb_AlchemistFire")), TEXT("AoE 1d6+燃烧")));

		Defs.Add(MakeActionDef(FName(TEXT("PoisonBomb")), TEXT("蛇涎毒瓶"),
			TEXT("投掷毒瓶：6 格射程，1 格半径 AoE。范围内单位 DC 13 体质豁免，失败受 1d4 毒素伤害并中毒 2 轮。"),
			TEXT("毒"), ETCActionCostType::Action, 0, 6, 1, ETCCombatTargetMode::CellOrAoE, false, false, FName(TEXT("Bomb_PoisonVial")), TEXT("AoE 1d4+中毒")));

		Defs.Add(MakeActionDef(FName(TEXT("UsePotion")), TEXT("治疗药水"),
			TEXT("消耗附赠动作饮用背包中的治疗药水，立即恢复 2d4 + 2 点生命值。"),
			TEXT("药"), ETCActionCostType::BonusAction, 0, 0, 0, ETCCombatTargetMode::Self, false, true, FName(TEXT("Potion_Healing")), TEXT("治疗 2d4+2")));

		Defs.Add(MakeActionDef(FName(TEXT("Dash")), TEXT("疾走"),
			TEXT("消耗本回合主行动，立即翻倍当前移动力预算（+60 单位 / 30ft）。"),
			TEXT("奔"), ETCActionCostType::Action, 0, 0, 0, ETCCombatTargetMode::Self, false, false, NAME_None, TEXT("+30ft 移动")));

		Defs.Add(MakeActionDef(FName(TEXT("Disengage")), TEXT("撤离"),
			TEXT("消耗主行动进入撤离姿态：本回合离开敌人威胁区不会触发借机攻击。"),
			TEXT("撤"), ETCActionCostType::Action, 0, 0, 0, ETCCombatTargetMode::Self, false, false, NAME_None, TEXT("免借机攻击")));

		Defs.Add(MakeActionDef(FName(TEXT("Dodge")), TEXT("回避"),
			TEXT("消耗主行动专注闪避：直到下回合开始前，敌方对你的攻击均处于劣势。"),
			TEXT("避"), ETCActionCostType::Action, 0, 0, 0, ETCCombatTargetMode::Self, false, false, NAME_None, TEXT("受击劣势")));
	}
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

	const bool bRequestRanged = (AbilityId == FName(TEXT("RangedAttack")));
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
		if (SourceASC->HasMatchingGameplayTag(TCTags::State::Invisible))
		{
			bAdv = true;
			FTCModifierBreakdown B(NSLOCTEXT("TC", "AdvInvisible", "隐形偷袭"), 0);
			B.bGrantsAdvantage = true;
			Out.Modifiers.Add(B);
		}
		if (SourceASC->HasMatchingGameplayTag(TCTags::State::Poisoned)
			|| SourceASC->HasMatchingGameplayTag(TCTags::State::Blinded)
			|| SourceASC->HasMatchingGameplayTag(TCTags::State::Prone)
			|| SourceASC->HasMatchingGameplayTag(TCTags::State::Restrained)
			|| SourceASC->HasMatchingGameplayTag(TCTags::State::Frightened))
		{
			bDisadv = true;
			FTCModifierBreakdown B(NSLOCTEXT("TC", "DisadvSelf", "自身减益(中毒/目盲/倒地)"), 0);
			B.bGrantsDisadvantage = true;
			Out.Modifiers.Add(B);
		}
	}

	if (TargetASC)
	{
		if (TargetASC->HasMatchingGameplayTag(TCTags::State::Dodging))
		{
			bDisadv = true;
			FTCModifierBreakdown B(NSLOCTEXT("TC", "DisadvDodge", "目标回避姿态"), 0);
			B.bGrantsDisadvantage = true;
			Out.Modifiers.Add(B);
		}
		if (TargetASC->HasMatchingGameplayTag(TCTags::State::Prone))
		{
			if (!bRanged)
			{
				bAdv = true;
				FTCModifierBreakdown B(NSLOCTEXT("TC", "AdvTargetProne", "目标倒地(近战优势)"), 0);
				B.bGrantsAdvantage = true;
				Out.Modifiers.Add(B);
			}
			else
			{
				bDisadv = true;
				FTCModifierBreakdown B(NSLOCTEXT("TC", "DisadvTargetProneRanged", "目标倒地(远程劣势)"), 0);
				B.bGrantsDisadvantage = true;
				Out.Modifiers.Add(B);
			}
		}
		if (TargetASC->HasMatchingGameplayTag(TCTags::State::Blinded)
			|| TargetASC->HasMatchingGameplayTag(TCTags::State::Stunned)
			|| TargetASC->HasMatchingGameplayTag(TCTags::State::Paralyzed))
		{
			bAdv = true;
			FTCModifierBreakdown B(NSLOCTEXT("TC", "AdvTargetIncap", "目标失能/目盲"), 0);
			B.bGrantsAdvantage = true;
			Out.Modifiers.Add(B);
		}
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
