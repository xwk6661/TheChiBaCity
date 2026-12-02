// Copyright TheChiBaCity. All Rights Reserved.
// 检定修正统一聚合（docs/03 §2.2）：属性调整值 + 熟练/专精 + 装备 + 状态 + 情境 + 背景/声誉。

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TCCoreTypes.h"
#include "TCRuleResolver.generated.h"

class UTCAbilitySystemComponent;

UCLASS()
class TCRPG_API UTCRuleResolver : public UObject
{
	GENERATED_BODY()

public:
	/** 汇总加值与优势/劣势（优势劣势并存时强制抵消为 Normal） */
	static void ComputeCheckModifiers(
		const UTCAbilitySystemComponent* ASC,
		FGameplayTag SkillTag,
		TArray<FTCModifierBreakdown>& OutBreakdown,
		int32& OutTotalBonus,
		ETCAdvantageMode& OutAdvMode);

	/** 读取属性调整值（无 ASC 时返回 0） */
	static int32 GetAbilityModifierFromASC(const UTCAbilitySystemComponent* ASC, FGameplayTag AbilityTag);

	/** 技能总调整值 = 属性调整值 + 熟练加值 + 技能等级 */
	static int32 GetSkillModifierFromASC(const UTCAbilitySystemComponent* ASC, FGameplayTag SkillTag, TArray<FTCModifierBreakdown>* OutBreakdown);
};
