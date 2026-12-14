#include "TCStatusRuleCatalog.h"
#include "TCAbilitySystemComponent.h"
#include "TCGameplayTags.h"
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

	bool ReadStatusCsvRows(TArray<TArray<FString>>& OutRows, TMap<FString, int32>& OutHeader)
	{
		const FString FullPath = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Data/DT_StatusRules.csv"));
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

	FTCStatusRule MakeRule(
		FName Id,
		const TCHAR* Tag,
		const TCHAR* Name,
		const TCHAR* Desc,
		const FLinearColor& Accent,
		int32 SortOrder,
		bool bHarmful)
	{
		FTCStatusRule Rule;
		Rule.StatusId = Id;
		Rule.ConditionTag = TagFromString(Tag);
		Rule.DisplayName = FText::FromString(Name);
		Rule.Description = FText::FromString(Desc);
		Rule.AccentColor = Accent;
		Rule.SortOrder = SortOrder;
		Rule.bHarmful = bHarmful;
		return Rule;
	}
}

const TArray<FTCStatusRule>& UTCStatusRuleCatalog::GetAllRules()
{
	static const TArray<FTCStatusRule> Rules = []()
	{
		TArray<FTCStatusRule> Out;
		auto Add = [&Out](FTCStatusRule Rule)
		{
			Out.Add(MoveTemp(Rule));
		};

		Add(MakeRule(FName(TEXT("Concentration")), TEXT("State.Condition.Concentration"),
			TEXT("专注"), TEXT("专注中（受伤需体质豁免维持）"),
			FLinearColor(0.92f, 0.78f, 0.36f, 1.f), 5, false));
		Add(MakeRule(FName(TEXT("Bless")), TEXT("State.Condition.Bless"),
			TEXT("祝福"), TEXT("祝福术（攻击检定 +1d4）"),
			FLinearColor(0.92f, 0.78f, 0.36f, 1.f), 10, false));
		Add(MakeRule(FName(TEXT("Invisible")), TEXT("State.Condition.Invisible"),
			TEXT("隐形"), TEXT("隐形（自身攻击优势，敌方攻击劣势）"),
			FLinearColor(0.55f, 0.83f, 0.90f, 1.f), 15, false));
		Add(MakeRule(FName(TEXT("Dodging")), TEXT("State.Condition.Dodging"),
			TEXT("回避"), TEXT("回避姿态（受击时攻击方劣势）"),
			FLinearColor(0.43f, 0.50f, 0.91f, 1.f), 20, false));
		Add(MakeRule(FName(TEXT("Disengaged")), TEXT("State.Condition.Disengaged"),
			TEXT("撤离"), TEXT("撤离姿态（移动不触发借机攻击）"),
			FLinearColor(0.48f, 0.57f, 0.80f, 1.f), 25, false));

		FTCStatusRule Prone = MakeRule(FName(TEXT("Prone")), TEXT("State.Condition.Prone"),
			TEXT("倒地"), TEXT("倒地（近战受击有优势，远程受击劣势，自身攻击与检定劣势）"),
			FLinearColor(0.88f, 0.70f, 0.34f, 1.f), 30, true);
		Prone.bSelfAttackDisadvantage = true;
		Prone.bAbilityCheckDisadvantage = true;
		Prone.bTargetMeleeAttackAdvantage = true;
		Prone.bTargetRangedAttackDisadvantage = true;
		Add(Prone);

		FTCStatusRule Poisoned = MakeRule(FName(TEXT("Poisoned")), TEXT("State.Condition.Poisoned"),
			TEXT("中毒"), TEXT("中毒（攻击与属性检定劣势）"),
			FLinearColor(0.48f, 0.82f, 0.32f, 1.f), 40, true);
		Poisoned.bSelfAttackDisadvantage = true;
		Poisoned.bAbilityCheckDisadvantage = true;
		Add(Poisoned);

		Add(MakeRule(FName(TEXT("Burning")), TEXT("State.Condition.Burning"),
			TEXT("燃烧"), TEXT("燃烧（回合开始受到 1d4 火焰伤害）"),
			FLinearColor(0.94f, 0.42f, 0.18f, 1.f), 50, true));

		FTCStatusRule Charmed = MakeRule(FName(TEXT("Charmed")), TEXT("State.Condition.Charmed"),
			TEXT("魅惑"), TEXT("魅惑（无法攻击施加者）"),
			FLinearColor(0.85f, 0.42f, 0.71f, 1.f), 45, true);
		Add(Charmed);

		FTCStatusRule Frightened = MakeRule(FName(TEXT("Frightened")), TEXT("State.Condition.Frightened"),
			TEXT("恐惧"), TEXT("恐惧（攻击与属性检定劣势，不敢接近恐惧源）"),
			FLinearColor(0.76f, 0.36f, 0.29f, 1.f), 55, true);
		Frightened.bSelfAttackDisadvantage = true;
		Frightened.bAbilityCheckDisadvantage = true;
		Add(Frightened);

		FTCStatusRule Blinded = MakeRule(FName(TEXT("Blinded")), TEXT("State.Condition.Blinded"),
			TEXT("目盲"), TEXT("目盲（自身攻击与视觉检定劣势，敌方攻击优势）"),
			FLinearColor(0.70f, 0.70f, 0.78f, 1.f), 60, true);
		Blinded.bSelfAttackDisadvantage = true;
		Blinded.bTargetAttackAdvantage = true;
		Blinded.bAbilityCheckDisadvantage = true;
		Add(Blinded);

		FTCStatusRule Grappled = MakeRule(FName(TEXT("Grappled")), TEXT("State.Condition.Grappled"),
			TEXT("被擒"), TEXT("被擒（无法移动）"),
			FLinearColor(0.66f, 0.48f, 0.32f, 1.f), 65, true);
		Grappled.bBlocksMovement = true;
		Add(Grappled);

		FTCStatusRule Incapacitated = MakeRule(FName(TEXT("Incapacitated")), TEXT("State.Condition.Incapacitated"),
			TEXT("失能"), TEXT("失能（无法使用动作或反应）"),
			FLinearColor(0.85f, 0.79f, 0.68f, 1.f), 70, true);
		Incapacitated.bBlocksActions = true;
		Incapacitated.bBlocksReactions = true;
		Incapacitated.bBlocksOpportunityAttacks = true;
		Add(Incapacitated);

		FTCStatusRule Restrained = MakeRule(FName(TEXT("Restrained")), TEXT("State.Condition.Restrained"),
			TEXT("束缚"), TEXT("束缚（无法移动，自身攻击劣势，敌方攻击优势，敏捷豁免劣势）"),
			FLinearColor(0.79f, 0.64f, 0.29f, 1.f), 75, true);
		Restrained.bBlocksMovement = true;
		Restrained.bSelfAttackDisadvantage = true;
		Restrained.bTargetAttackAdvantage = true;
		Restrained.bDexteritySaveDisadvantage = true;
		Add(Restrained);

		FTCStatusRule Stunned = MakeRule(FName(TEXT("Stunned")), TEXT("State.Condition.Stunned"),
			TEXT("震慑"), TEXT("震慑（无法行动或移动，敌方攻击优势，力量/敏捷豁免自动失败）"),
			FLinearColor(0.61f, 0.48f, 0.88f, 1.f), 78, true);
		Stunned.bBlocksActions = true;
		Stunned.bBlocksMovement = true;
		Stunned.bBlocksReactions = true;
		Stunned.bBlocksOpportunityAttacks = true;
		Stunned.bTargetAttackAdvantage = true;
		Stunned.bAutoFailStrengthSaves = true;
		Stunned.bAutoFailDexteritySaves = true;
		Add(Stunned);

		FTCStatusRule Paralyzed = MakeRule(FName(TEXT("Paralyzed")), TEXT("State.Condition.Paralyzed"),
			TEXT("麻痹"), TEXT("麻痹（无法行动或移动，近战自动重击，力量/敏捷豁免自动失败）"),
			FLinearColor(0.56f, 0.42f, 0.84f, 1.f), 80, true);
		Paralyzed.bBlocksActions = true;
		Paralyzed.bBlocksMovement = true;
		Paralyzed.bBlocksReactions = true;
		Paralyzed.bBlocksOpportunityAttacks = true;
		Paralyzed.bTargetAttackAdvantage = true;
		Paralyzed.bTargetMeleeAutoCrit = true;
		Paralyzed.bAutoFailStrengthSaves = true;
		Paralyzed.bAutoFailDexteritySaves = true;
		Add(Paralyzed);

		FTCStatusRule Surprised = MakeRule(FName(TEXT("Surprised")), TEXT("State.Condition.Surprised"),
			TEXT("受惊"), TEXT("受惊（首轮无法行动）"),
			FLinearColor(0.76f, 0.36f, 0.29f, 1.f), 85, true);
		Surprised.bBlocksActions = true;
		Surprised.bBlocksMovement = true;
		Add(Surprised);

		FTCStatusRule Exhaustion = MakeRule(FName(TEXT("Exhaustion")), TEXT("State.Condition.Exhaustion"),
			TEXT("力竭"), TEXT("力竭（属性检定劣势）"),
			FLinearColor(0.54f, 0.50f, 0.45f, 1.f), 90, true);
		Exhaustion.bAbilityCheckDisadvantage = true;
		Add(Exhaustion);

		FTCStatusRule Unconscious = MakeRule(FName(TEXT("Unconscious")), TEXT("State.Condition.Unconscious"),
			TEXT("昏迷"), TEXT("昏迷（无法行动或移动，近战自动重击）"),
			FLinearColor(0.52f, 0.50f, 0.46f, 1.f), 95, true);
		Unconscious.bBlocksActions = true;
		Unconscious.bBlocksMovement = true;
		Unconscious.bBlocksReactions = true;
		Unconscious.bBlocksOpportunityAttacks = true;
		Unconscious.bTargetAttackAdvantage = true;
		Unconscious.bTargetMeleeAutoCrit = true;
		Unconscious.bAutoFailStrengthSaves = true;
		Unconscious.bAutoFailDexteritySaves = true;
		Add(Unconscious);

		// CSV 覆盖：策划只改表，不改求解器。
		TArray<TArray<FString>> Rows;
		TMap<FString, int32> Header;
		if (ReadStatusCsvRows(Rows, Header))
		{
			for (const TArray<FString>& Row : Rows)
			{
				const FName StatusId = FName(*Cell(Row, Header, TEXT("StatusId")));
				if (StatusId.IsNone())
				{
					continue;
				}

				FTCStatusRule* Existing = Out.FindByPredicate(
					[StatusId](const FTCStatusRule& Rule) { return Rule.StatusId == StatusId; });
				FTCStatusRule Parsed;
				FTCStatusRule& Rule = Existing ? *Existing : Parsed;
				Rule.StatusId = StatusId;

				const FString Tag = Cell(Row, Header, TEXT("ConditionTag"));
				const FString Name = Cell(Row, Header, TEXT("DisplayName"));
				const FString Desc = Cell(Row, Header, TEXT("Description"));
				const FString Accent = Cell(Row, Header, TEXT("AccentColor"));
				if (!Tag.IsEmpty()) Rule.ConditionTag = TagFromString(Tag);
				if (!Name.IsEmpty()) Rule.DisplayName = FText::FromString(Name);
				if (!Desc.IsEmpty()) Rule.Description = FText::FromString(Desc);
				if (!Accent.IsEmpty()) Rule.AccentColor = FLinearColor(FColor::FromHex(Accent));
				if (!Cell(Row, Header, TEXT("SortOrder")).IsEmpty()) Rule.SortOrder = ParseInt(Cell(Row, Header, TEXT("SortOrder")), Rule.SortOrder);
				if (!Cell(Row, Header, TEXT("Harmful")).IsEmpty()) Rule.bHarmful = ParseBool(Cell(Row, Header, TEXT("Harmful")));
				if (!Cell(Row, Header, TEXT("BlocksActions")).IsEmpty()) Rule.bBlocksActions = ParseBool(Cell(Row, Header, TEXT("BlocksActions")));
				if (!Cell(Row, Header, TEXT("BlocksMovement")).IsEmpty()) Rule.bBlocksMovement = ParseBool(Cell(Row, Header, TEXT("BlocksMovement")));
				if (!Cell(Row, Header, TEXT("BlocksReactions")).IsEmpty()) Rule.bBlocksReactions = ParseBool(Cell(Row, Header, TEXT("BlocksReactions")));
				if (!Cell(Row, Header, TEXT("BlocksOpportunityAttacks")).IsEmpty()) Rule.bBlocksOpportunityAttacks = ParseBool(Cell(Row, Header, TEXT("BlocksOpportunityAttacks")));
				if (!Cell(Row, Header, TEXT("SelfAttackAdvantage")).IsEmpty()) Rule.bSelfAttackAdvantage = ParseBool(Cell(Row, Header, TEXT("SelfAttackAdvantage")));
				if (!Cell(Row, Header, TEXT("SelfAttackDisadvantage")).IsEmpty()) Rule.bSelfAttackDisadvantage = ParseBool(Cell(Row, Header, TEXT("SelfAttackDisadvantage")));
				if (!Cell(Row, Header, TEXT("TargetAttackAdvantage")).IsEmpty()) Rule.bTargetAttackAdvantage = ParseBool(Cell(Row, Header, TEXT("TargetAttackAdvantage")));
				if (!Cell(Row, Header, TEXT("TargetMeleeAttackAdvantage")).IsEmpty()) Rule.bTargetMeleeAttackAdvantage = ParseBool(Cell(Row, Header, TEXT("TargetMeleeAttackAdvantage")));
				if (!Cell(Row, Header, TEXT("TargetRangedAttackDisadvantage")).IsEmpty()) Rule.bTargetRangedAttackDisadvantage = ParseBool(Cell(Row, Header, TEXT("TargetRangedAttackDisadvantage")));
				if (!Cell(Row, Header, TEXT("TargetMeleeAutoCrit")).IsEmpty()) Rule.bTargetMeleeAutoCrit = ParseBool(Cell(Row, Header, TEXT("TargetMeleeAutoCrit")));
				if (!Cell(Row, Header, TEXT("IncomingAttackDisadvantage")).IsEmpty()) Rule.bIncomingAttackDisadvantage = ParseBool(Cell(Row, Header, TEXT("IncomingAttackDisadvantage")));
				if (!Cell(Row, Header, TEXT("AbilityCheckDisadvantage")).IsEmpty()) Rule.bAbilityCheckDisadvantage = ParseBool(Cell(Row, Header, TEXT("AbilityCheckDisadvantage")));
				if (!Cell(Row, Header, TEXT("AutoFailStrengthSaves")).IsEmpty()) Rule.bAutoFailStrengthSaves = ParseBool(Cell(Row, Header, TEXT("AutoFailStrengthSaves")));
				if (!Cell(Row, Header, TEXT("AutoFailDexteritySaves")).IsEmpty()) Rule.bAutoFailDexteritySaves = ParseBool(Cell(Row, Header, TEXT("AutoFailDexteritySaves")));
				if (!Cell(Row, Header, TEXT("DexteritySaveDisadvantage")).IsEmpty()) Rule.bDexteritySaveDisadvantage = ParseBool(Cell(Row, Header, TEXT("DexteritySaveDisadvantage")));

				if (!Existing)
				{
					Out.Add(MoveTemp(Parsed));
				}
			}
		}

		Out.Sort([](const FTCStatusRule& A, const FTCStatusRule& B)
		{
			return A.SortOrder == B.SortOrder
				? A.StatusId.LexicalLess(B.StatusId)
				: A.SortOrder < B.SortOrder;
		});
		return Out;
	}();
	return Rules;
}

const FTCStatusRule* UTCStatusRuleCatalog::FindRule(FName StatusId)
{
	if (StatusId.IsNone())
	{
		return nullptr;
	}
	for (const FTCStatusRule& Rule : GetAllRules())
	{
		if (Rule.StatusId == StatusId)
		{
			return &Rule;
		}
	}
	return nullptr;
}

TArray<const FTCStatusRule*> UTCStatusRuleCatalog::GetActiveRules(const UTCAbilitySystemComponent* ASC)
{
	TArray<const FTCStatusRule*> Out;
	if (!ASC)
	{
		return Out;
	}

	for (const FTCStatusRule& Rule : GetAllRules())
	{
		if (Rule.ConditionTag.IsValid() && ASC->HasMatchingGameplayTag(Rule.ConditionTag))
		{
			Out.Add(&Rule);
		}
	}
	return Out;
}

bool UTCStatusRuleCatalog::HasAnyActiveFlag(
	const UTCAbilitySystemComponent* ASC,
	bool FTCStatusRule::*Flag)
{
	if (!ASC || !Flag)
	{
		return false;
	}
	for (const FTCStatusRule& Rule : GetAllRules())
	{
		if (Rule.*Flag && Rule.ConditionTag.IsValid() && ASC->HasMatchingGameplayTag(Rule.ConditionTag))
		{
			return true;
		}
	}
	return false;
}

const FTCStatusRule* UTCStatusRuleCatalog::FindBlockingActionRule(const UTCAbilitySystemComponent* ASC)
{
	for (const FTCStatusRule* Rule : GetActiveRules(ASC))
	{
		if (Rule->bBlocksActions)
		{
			return Rule;
		}
	}
	return nullptr;
}

const FTCStatusRule* UTCStatusRuleCatalog::FindBlockingMovementRule(const UTCAbilitySystemComponent* ASC)
{
	for (const FTCStatusRule* Rule : GetActiveRules(ASC))
	{
		if (Rule->bBlocksMovement)
		{
			return Rule;
		}
	}
	return nullptr;
}

const FTCStatusRule* UTCStatusRuleCatalog::FindBlockingReactionRule(const UTCAbilitySystemComponent* ASC)
{
	for (const FTCStatusRule* Rule : GetActiveRules(ASC))
	{
		if (Rule->bBlocksReactions || Rule->bBlocksOpportunityAttacks)
		{
			return Rule;
		}
	}
	return nullptr;
}

bool UTCStatusRuleCatalog::AutoFailsSavingThrow(
	const UTCAbilitySystemComponent* ASC,
	FGameplayTag SaveAbilityTag)
{
	if (!ASC || !SaveAbilityTag.IsValid())
	{
		return false;
	}
	if (SaveAbilityTag == TCTags::Ability::Strength)
	{
		return HasAnyActiveFlag(ASC, &FTCStatusRule::bAutoFailStrengthSaves);
	}
	if (SaveAbilityTag == TCTags::Ability::Dexterity)
	{
		return HasAnyActiveFlag(ASC, &FTCStatusRule::bAutoFailDexteritySaves);
	}
	return false;
}

ETCAdvantageMode UTCStatusRuleCatalog::GetSavingThrowAdvantageMode(
	const UTCAbilitySystemComponent* ASC,
	FGameplayTag SaveAbilityTag)
{
	if (ASC && SaveAbilityTag == TCTags::Ability::Dexterity
		&& HasAnyActiveFlag(ASC, &FTCStatusRule::bDexteritySaveDisadvantage))
	{
		return ETCAdvantageMode::Disadvantage;
	}
	return ETCAdvantageMode::Normal;
}

void UTCStatusRuleCatalog::CollectActiveLabels(
	const UTCAbilitySystemComponent* ASC,
	TArray<FString>& OutLabels,
	TArray<FLinearColor>& OutColors)
{
	for (const FTCStatusRule* Rule : GetActiveRules(ASC))
	{
		OutLabels.Add(Rule->DisplayName.ToString());
		OutColors.Add(Rule->AccentColor);
	}
}

FText UTCStatusRuleCatalog::GetDisplayName(FName StatusId)
{
	if (const FTCStatusRule* Rule = FindRule(StatusId))
	{
		return Rule->DisplayName;
	}
	return FText::FromName(StatusId);
}

FText UTCStatusRuleCatalog::GetDescription(FName StatusId)
{
	if (const FTCStatusRule* Rule = FindRule(StatusId))
	{
		return Rule->Description;
	}
	return GetDisplayName(StatusId);
}
