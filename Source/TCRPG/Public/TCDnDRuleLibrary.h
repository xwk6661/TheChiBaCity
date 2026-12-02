// Copyright TheChiBaCity. All Rights Reserved.
// 5e 规则数学：属性调整值、熟练加值、优势抵消、掩体 AC、确定性掷骰。

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "TCCoreTypes.h"
#include "TCDnDRuleLibrary.generated.h"

UCLASS()
class TCRPG_API UTCDnDRuleLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** floor((Score - 10) / 2) */
	UFUNCTION(BlueprintPure, Category = "TC|Rules")
	static int32 GetAbilityModifier(int32 Score);

	/** 2 + (Level - 1) / 4 */
	UFUNCTION(BlueprintPure, Category = "TC|Rules")
	static int32 GetProficiencyBonus(int32 Level);

	/** 被动分数 = 10 + 技能调整值 ± 5 */
	UFUNCTION(BlueprintPure, Category = "TC|Rules")
	static int32 GetPassiveScore(int32 SkillModifier, bool bAdvantage, bool bDisadvantage);

	/** 优势/劣势严格抵消：既有优势又有劣势 → Normal */
	UFUNCTION(BlueprintPure, Category = "TC|Rules")
	static ETCAdvantageMode CombineAdvantage(bool bAdvantage, bool bDisadvantage);

	UFUNCTION(BlueprintPure, Category = "TC|Rules")
	static int32 GetCoverACBonus(ETCCoverLevel Cover);

	UFUNCTION(BlueprintPure, Category = "TC|Rules")
	static int32 ComputeArmorClass(int32 BaseAC, int32 DexModifier, int32 MaxDexCap, ETCCoverLevel Cover);

	/** 技能 → 属性 映射（18 项 5e 技能） */
	UFUNCTION(BlueprintPure, Category = "TC|Rules")
	static FGameplayTag GetAbilityTagForSkill(FGameplayTag SkillTag);

	/** 确定性检定：种子由调用方给出，同种子必得同骰面 */
	static FTCRollResult RollCheck(const FTCRollRequest& Request, int32 TotalBonus, int64 Seed, const TArray<FTCModifierBreakdown>& Breakdown);

	/** 骰子表达式求值（1d8+3 等） */
	static int32 RollDiceExpr(const FTCDiceExpr& Expr, int64 Seed);
};
