#include "TCStatusRulesAndActionsSuite.h"
#include "TCAbilitySystemComponent.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCCombatActionCatalog.h"
#include "TCItemCatalog.h"
#include "TCStatusRuleCatalog.h"
#include "TCGameplayTags.h"
#include "TCInterfaces.h"
#include "TCServiceRegistry.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Engine/World.h"

namespace
{
	bool ParseCsvIntegrity(
		const FString& RelativePath,
		int32 ExpectedColumns,
		TSet<FString>& OutIds,
		FString& OutError)
	{
		const FString FullPath = FPaths::Combine(FPaths::ProjectContentDir(), RelativePath);
		FString Raw;
		if (!FFileHelper::LoadFileToString(Raw, *FullPath))
		{
			OutError = FString::Printf(TEXT("无法读取 %s"), *RelativePath);
			return false;
		}

		TArray<FString> Lines;
		Raw.ParseIntoArrayLines(Lines, false);
		bool bHeaderRead = false;
		int32 RowIndex = 0;
		for (const FString& Line : Lines)
		{
			FString Trimmed = Line;
			Trimmed.TrimStartAndEndInline();
			if (Trimmed.IsEmpty() || Trimmed.StartsWith(TEXT("#")))
			{
				continue;
			}

			TArray<FString> Cells;
			Trimmed.ParseIntoArray(Cells, TEXT(","), false);
			if (!bHeaderRead)
			{
				bHeaderRead = true;
				if (Cells.Num() != ExpectedColumns)
				{
					OutError = FString::Printf(TEXT("%s 表头 %d 列，预期 %d"), *RelativePath, Cells.Num(), ExpectedColumns);
					return false;
				}
				continue;
			}

			++RowIndex;
			if (Cells.Num() != ExpectedColumns)
			{
				OutError = FString::Printf(TEXT("%s 第 %d 行 %d 列，预期 %d"),
					*RelativePath, RowIndex, Cells.Num(), ExpectedColumns);
				return false;
			}

			FString Id = Cells[0];
			Id.TrimStartAndEndInline();
			if (Id.IsEmpty() || OutIds.Contains(Id))
			{
				OutError = FString::Printf(TEXT("%s 第 %d 行 Id 为空或重复：%s"),
					*RelativePath, RowIndex, *Id);
				return false;
			}
			OutIds.Add(Id);
		}

		if (!bHeaderRead || OutIds.Num() == 0)
		{
			OutError = FString::Printf(TEXT("%s 没有有效数据行"), *RelativePath);
			return false;
		}
		return true;
	}

	bool HasAction(const TArray<FTCCombatActionDef>& Actions, FName AbilityId)
	{
		for (const FTCCombatActionDef& Def : Actions)
		{
			if (Def.AbilityId == AbilityId)
			{
				return true;
			}
		}
		return false;
	}
}

bool UTCStatusRulesAndActionsSuite::RunSuite(UWorld* World, FString& OutDetails)
{
	if (!World)
	{
		OutDetails = TEXT("无 World 上下文");
		return false;
	}

	UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	ITCGridQueryService* Grid = TCGetGridQueryService(World);
	if (!Registry || !Grid)
	{
		OutDetails = TEXT("缺少角色注册表或网格服务");
		return false;
	}

	TArray<FString> Failures;
	auto Check = [&Failures](bool bCondition, const FString& Message)
	{
		if (!bCondition)
		{
			Failures.Add(Message);
		}
	};

	// 1) 规则表：关键机制标志集中在数据里
	const TArray<FTCStatusRule>& Rules = UTCStatusRuleCatalog::GetAllRules();
	Check(Rules.Num() >= 19, FString::Printf(TEXT("状态规则仅 %d 条，少于 19"), Rules.Num()));

	const FTCStatusRule* Paralyzed = UTCStatusRuleCatalog::FindRule(FName(TEXT("Paralyzed")));
	Check(Paralyzed
		&& Paralyzed->bBlocksActions
		&& Paralyzed->bBlocksMovement
		&& Paralyzed->bBlocksReactions
		&& Paralyzed->bTargetMeleeAutoCrit
		&& Paralyzed->bAutoFailStrengthSaves
		&& Paralyzed->bAutoFailDexteritySaves,
		TEXT("麻痹规则缺少禁行动/禁移动/近战重击/力量敏捷自动失败标志"));

	const FTCStatusRule* Stunned = UTCStatusRuleCatalog::FindRule(FName(TEXT("Stunned")));
	Check(Stunned
		&& Stunned->bBlocksActions
		&& Stunned->bBlocksMovement
		&& Stunned->bAutoFailStrengthSaves
		&& Stunned->bAutoFailDexteritySaves,
		TEXT("震慑规则缺少禁行动或力量/敏捷自动失败标志"));

	const FTCStatusRule* Restrained = UTCStatusRuleCatalog::FindRule(FName(TEXT("Restrained")));
	Check(Restrained
		&& Restrained->bBlocksMovement
		&& Restrained->bDexteritySaveDisadvantage
		&& Restrained->bTargetAttackAdvantage,
		TEXT("束缚规则缺少禁移动/敏捷豁免劣势/受击优势标志"));

	const FTCStatusRule* Blinded = UTCStatusRuleCatalog::FindRule(FName(TEXT("Blinded")));
	Check(Blinded
		&& Blinded->bSelfAttackDisadvantage
		&& Blinded->bTargetAttackAdvantage,
		TEXT("目盲规则缺少自身攻击劣势/受击优势标志"));

	const FTCStatusRule* Prone = UTCStatusRuleCatalog::FindRule(FName(TEXT("Prone")));
	Check(Prone
		&& Prone->bAbilityCheckDisadvantage
		&& Prone->bTargetMeleeAttackAdvantage
		&& Prone->bTargetRangedAttackDisadvantage,
		TEXT("倒地规则缺少检定劣势/近战优势/远程劣势标志"));

	const FTCStatusRule* Surprised = UTCStatusRuleCatalog::FindRule(FName(TEXT("Surprised")));
	Check(Surprised && Surprised->bBlocksActions && Surprised->bBlocksMovement,
		TEXT("受惊规则缺少禁行动/禁移动标志"));

	// 2) 新动作由通用执行族描述，而不是 AbilityId 分支
	const FTCCombatActionDef* HoldPerson = UTCCombatActionCatalog::FindActionDef(FName(TEXT("HoldPerson")));
	Check(HoldPerson
		&& HoldPerson->ExecutionKind == ETCAbilityExecutionKind::SavingThrowStatus
		&& HoldPerson->AppliedStatusId == FName(TEXT("Paralyzed"))
		&& HoldPerson->SaveAbilityTag == TCTags::Ability::Wisdom
		&& HoldPerson->bRequiresConcentration,
		TEXT("定身术不是通用的 SavingThrowStatus 数据定义"));

	const FTCCombatActionDef* BlindingStrike = UTCCombatActionCatalog::FindActionDef(FName(TEXT("BlindingStrike")));
	Check(BlindingStrike
		&& BlindingStrike->ExecutionKind == ETCAbilityExecutionKind::GasAttack
		&& BlindingStrike->HitStatusId == FName(TEXT("Blinded"))
		&& BlindingStrike->HitStatusSaveAbilityTag == TCTags::Ability::Constitution,
		TEXT("致盲击没有通过命中附加状态数据描述"));

	// 3) 角色动作集来自 CharacterSeed，而不是硬编码 AbilityId 分支
	const TArray<FTCEntityId> AllEntityIds = Registry->GetAllEntityIds();
	const FTCEntityId* ClericIdPtr = AllEntityIds.FindByPredicate(
		[](const FTCEntityId& Id) { return Id.Id == FName(TEXT("Party_Cleric")); });
	const FTCEntityId* InvestigatorIdPtr = AllEntityIds.FindByPredicate(
		[](const FTCEntityId& Id) { return Id.Id == FName(TEXT("Party_Investigator")); });
	Check(ClericIdPtr && InvestigatorIdPtr, TEXT("回归场景缺少小队成员实体"));

	if (ClericIdPtr && InvestigatorIdPtr)
	{
		const FTCEntityId ClericId = *ClericIdPtr;
		const FTCEntityId InvestigatorId = *InvestigatorIdPtr;
		const TArray<FTCCombatActionDef> ClericActions = UTCCombatActionCatalog::GetActionsForEntity(World, ClericId);
		Check(HasAction(ClericActions, FName(TEXT("HoldPerson"))),
			TEXT("牧师动作集没有 HoldPerson（CharacterSeed 数据未生效）"));

		UTCAbilitySystemComponent* ClericASC = Registry->FindAbilitySystem(ClericId);
		UTCAbilitySystemComponent* InvestigatorASC = Registry->FindAbilitySystem(InvestigatorId);
		Check(ClericASC && InvestigatorASC, TEXT("小队成员缺少 GAS 组件"));

		if (ClericASC && InvestigatorASC)
		{
			// 4) 豁免自动失败 / 劣势由规则表驱动
			ClericASC->AddLooseGameplayTag(TCTags::State::Stunned);
			const FTCSavingThrowResult AutoFail = UTCCombatActionCatalog::ResolveSavingThrow(
				ClericASC, TCTags::Ability::Strength, 25, 20261212LL);
			Check(AutoFail.bAutoFailed && !AutoFail.bSaved,
				TEXT("震慑目标的力量豁免没有自动失败"));
			ClericASC->RemoveLooseGameplayTag(TCTags::State::Stunned);

			ClericASC->AddLooseGameplayTag(TCTags::State::Restrained);
			Check(UTCStatusRuleCatalog::GetSavingThrowAdvantageMode(
				ClericASC, TCTags::Ability::Dexterity) == ETCAdvantageMode::Disadvantage,
				TEXT("束缚目标的敏捷豁免没有劣势"));
			ClericASC->RemoveLooseGameplayTag(TCTags::State::Restrained);

			// 豁免预览与真实掷骰同口径：普通豁免不套用攻击骰的自然 1/20 自动成败。
			Check(UTCCombatActionCatalog::ComputeSaveFailChancePct(20, 15, ETCAdvantageMode::Normal, false) == 0,
				TEXT("高加值目标的豁免失败率被自然 1 规则污染"));
			Check(UTCCombatActionCatalog::ComputeSaveFailChancePct(0, 25, ETCAdvantageMode::Normal, false) == 100,
				TEXT("极高 DC 的豁免失败率被自然 20 规则污染"));
			Check(UTCCombatActionCatalog::ComputeSaveFailChancePct(0, 11, ETCAdvantageMode::Normal, false) == 50,
				TEXT("普通豁免失败率不是按 d20 面数计算"));

			// 5) 状态 GE + 回合生命周期：挂载后能看到标签/规则色，到期自动移除
			const bool bApplied = UTCCombatActionCatalog::ApplyActionStatus(
				InvestigatorASC, ClericASC, InvestigatorId, ClericId,
				FName(TEXT("Blinded")), 1, ETCTurnTickPhase::OnTargetTurnEnd, false);
			Check(bApplied && ClericASC->HasMatchingGameplayTag(TCTags::State::Blinded),
				TEXT("目盲状态 GE 没有挂载到目标"));

			TArray<FString> Labels;
			TArray<FLinearColor> Colors;
			UTCStatusRuleCatalog::CollectActiveLabels(ClericASC, Labels, Colors);
			Check(Labels.Contains(TEXT("目盲")) && Labels.Num() == Colors.Num(),
				TEXT("HUD 状态短名与规则色没有同源输出"));

			ClericASC->TickTurnEffects(ETCTurnTickPhase::OnTargetTurnEnd, ClericId);
			Check(!ClericASC->HasMatchingGameplayTag(TCTags::State::Blinded),
				TEXT("目盲状态到期后仍残留标签"));

			// 6) 近战自动重击来自统一攻击公式，而不是攻击能力里的状态 If
			AActor* ClericActor = Registry->FindCharacter(ClericId);
			AActor* InvestigatorActor = Registry->FindCharacter(InvestigatorId);
			if (ClericActor && InvestigatorActor)
			{
				ClericASC->AddLooseGameplayTag(TCTags::State::Paralyzed);
				const FTCVisionResult Vision = Grid->QueryVisionAndCover(
					InvestigatorActor->GetActorLocation(), ClericActor->GetActorLocation());
				const FTCResolvedAttackFormula MeleeFormula = UTCCombatActionCatalog::ResolveAttackFormula(
					World, InvestigatorId, ClericId, FName(TEXT("Attack")), Vision);
				const FTCResolvedAttackFormula RangedFormula = UTCCombatActionCatalog::ResolveAttackFormula(
					World, InvestigatorId, ClericId, FName(TEXT("RangedAttack")), Vision);
				Check(MeleeFormula.bMeleeAutoCrit && !RangedFormula.bMeleeAutoCrit,
					TEXT("麻痹目标的近战自动重击标志没有按武器形态区分"));
				ClericASC->RemoveLooseGameplayTag(TCTags::State::Paralyzed);
			}
			else
			{
				Check(false, TEXT("缺少攻击公式所需的小队 Actor"));
			}
		}
	}

	// 7) CSV 完整性与唯一 Id：新增动作/状态只改表也必须保持列对齐
	TSet<FString> ActionIds;
	FString CsvError;
	const bool bActionCsvOk = ParseCsvIntegrity(TEXT("Data/DT_CombatActions.csv"), 45, ActionIds, CsvError);
	Check(bActionCsvOk, CsvError.IsEmpty() ? TEXT("战斗动作 CSV 校验失败") : CsvError);
	Check(ActionIds.Contains(TEXT("HoldPerson")) && ActionIds.Contains(TEXT("BlindingStrike")),
		TEXT("战斗动作 CSV 缺少新动作"));

	TSet<FString> StatusIds;
	CsvError.Reset();
	const bool bStatusCsvOk = ParseCsvIntegrity(TEXT("Data/DT_StatusRules.csv"), 22, StatusIds, CsvError);
	Check(bStatusCsvOk, CsvError.IsEmpty() ? TEXT("状态规则 CSV 校验失败") : CsvError);
	Check(StatusIds.Contains(TEXT("Paralyzed")) && StatusIds.Contains(TEXT("Blinded")),
		TEXT("状态规则 CSV 缺少新增状态"));

	if (Failures.Num() > 0)
	{
		OutDetails = FString::Join(Failures, TEXT("; "));
		return false;
	}

	OutDetails = FString::Printf(
		TEXT("状态规则 %d 条 / 动作 %d 条：麻痹近战重击、震慑豁免自动失败、束缚敏捷劣势、目盲 GE 生命周期、CSV 列对齐全部通过"),
		Rules.Num(), ActionIds.Num());
	return true;
}
