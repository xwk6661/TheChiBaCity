// 状态规则目录：所有战斗状态的名字、颜色与机制标志集中在一张表里。
// CSV 路径 Content/Data/DT_StatusRules.csv 可覆盖内置回退值；战斗求解、AI 与 UI 共读同一份规则。

#pragma once

#include "CoreMinimal.h"
#include "TCCoreTypes.h"
#include "TCStatusRuleCatalog.generated.h"

class UTCAbilitySystemComponent;

USTRUCT(BlueprintType)
struct TCRPG_API FTCStatusRule
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) FName StatusId;
	UPROPERTY(BlueprintReadOnly) FGameplayTag ConditionTag;
	UPROPERTY(BlueprintReadOnly) FText DisplayName;
	UPROPERTY(BlueprintReadOnly) FText Description;
	UPROPERTY(BlueprintReadOnly) FLinearColor AccentColor = FLinearColor(0.82f, 0.72f, 0.44f, 1.f);
	UPROPERTY(BlueprintReadOnly) int32 SortOrder = 100;
	/** 有益状态（祝福 / 回避 / 隐形）只用于显示排序，不做结算分支 */
	UPROPERTY(BlueprintReadOnly) bool bHarmful = true;

	/** 无法使用动作 / 附赠 / 反应（失能、麻痹、震慑、昏迷） */
	UPROPERTY(BlueprintReadOnly) bool bBlocksActions = false;
	/** 无法移动（被擒、束缚、麻痹、震慑、昏迷） */
	UPROPERTY(BlueprintReadOnly) bool bBlocksMovement = false;
	/** 无法进行反应（含借机攻击） */
	UPROPERTY(BlueprintReadOnly) bool bBlocksReactions = false;
	/** 不制造借机攻击威胁区（失能、麻痹、震慑、昏迷） */
	UPROPERTY(BlueprintReadOnly) bool bBlocksOpportunityAttacks = false;

	/** 自身攻击优势（隐形） */
	UPROPERTY(BlueprintReadOnly) bool bSelfAttackAdvantage = false;
	/** 自身攻击劣势（目盲 / 恐惧 / 中毒 / 倒地 / 束缚） */
	UPROPERTY(BlueprintReadOnly) bool bSelfAttackDisadvantage = false;
	/** 目标处于该状态时，任何攻击对其有优势（目盲 / 束缚 / 麻痹 / 震慑） */
	UPROPERTY(BlueprintReadOnly) bool bTargetAttackAdvantage = false;
	/** 目标处于该状态时，近战攻击对其有优势（倒地） */
	UPROPERTY(BlueprintReadOnly) bool bTargetMeleeAttackAdvantage = false;
	/** 目标处于该状态时，远程攻击对其有劣势（倒地） */
	UPROPERTY(BlueprintReadOnly) bool bTargetRangedAttackDisadvantage = false;
	/** 近战命中该状态目标时自动重击（麻痹 / 昏迷） */
	UPROPERTY(BlueprintReadOnly) bool bTargetMeleeAutoCrit = false;
	/** 攻击该状态目标时劣势（隐形 / 回避） */
	UPROPERTY(BlueprintReadOnly) bool bIncomingAttackDisadvantage = false;

	/** 属性检定劣势（目盲 / 恐惧 / 中毒 / 力竭） */
	UPROPERTY(BlueprintReadOnly) bool bAbilityCheckDisadvantage = false;
	/** 力量豁免自动失败（麻痹 / 震慑 / 昏迷） */
	UPROPERTY(BlueprintReadOnly) bool bAutoFailStrengthSaves = false;
	/** 敏捷豁免自动失败（麻痹 / 震慑 / 昏迷） */
	UPROPERTY(BlueprintReadOnly) bool bAutoFailDexteritySaves = false;
	/** 敏捷豁免劣势（束缚） */
	UPROPERTY(BlueprintReadOnly) bool bDexteritySaveDisadvantage = false;
};

UCLASS()
class TCRPG_API UTCStatusRuleCatalog : public UObject
{
	GENERATED_BODY()

public:
	static const TArray<FTCStatusRule>& GetAllRules();
	static const FTCStatusRule* FindRule(FName StatusId);

	/** 当前 ASC 身上命中的所有状态规则（按 SortOrder 升序）。 */
	static TArray<const FTCStatusRule*> GetActiveRules(const UTCAbilitySystemComponent* ASC);

	/** 是否命中任一规则标志。UI / 求解器用它替代散落的 HasMatchingGameplayTag if 链。 */
	static bool HasAnyActiveFlag(
		const UTCAbilitySystemComponent* ASC,
		bool FTCStatusRule::*Flag);

	static const FTCStatusRule* FindBlockingActionRule(const UTCAbilitySystemComponent* ASC);
	static const FTCStatusRule* FindBlockingMovementRule(const UTCAbilitySystemComponent* ASC);
	static const FTCStatusRule* FindBlockingReactionRule(const UTCAbilitySystemComponent* ASC);

	/** 力量 / 敏捷自动失败豁免；其他属性返回 false。 */
	static bool AutoFailsSavingThrow(
		const UTCAbilitySystemComponent* ASC,
		FGameplayTag SaveAbilityTag);

	/** 敏捷豁免劣势（束缚）；其余属性返回 Normal。 */
	static ETCAdvantageMode GetSavingThrowAdvantageMode(
		const UTCAbilitySystemComponent* ASC,
		FGameplayTag SaveAbilityTag);

	/** UI 用：收集状态短名与强调色，顺序稳定且与战斗规则同源。 */
	static void CollectActiveLabels(
		const UTCAbilitySystemComponent* ASC,
		TArray<FString>& OutLabels,
		TArray<FLinearColor>& OutColors);

	static FText GetDisplayName(FName StatusId);
	static FText GetDescription(FName StatusId);
};
