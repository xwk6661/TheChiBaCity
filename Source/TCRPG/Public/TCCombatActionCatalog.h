// Copyright TheChiBaCity. All Rights Reserved.
// 战斗动作/法术目录与 5e 命中/优劣势统一求解器：供服务端技能结算与客户端悬停预测共用。

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TCCoreTypes.h"
#include "TCCombatActionCatalog.generated.h"

class UTCAbilitySystemComponent;
class UTCAttributeSet;

/** 单次攻击公式求解结果（命中拆解 + 优劣势 + 伤害骰 + 精确胜率） */
USTRUCT(BlueprintType)
struct TCRPG_API FTCResolvedAttackFormula
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) int32 AttackBonus = 0;
	UPROPERTY(BlueprintReadOnly) int32 BonusDieSides = 0; // 例如 Bless +1d4
	UPROPERTY(BlueprintReadOnly) int32 TargetAC = 10;
	UPROPERTY(BlueprintReadOnly) ETCAdvantageMode AdvMode = ETCAdvantageMode::Normal;
	UPROPERTY(BlueprintReadOnly) int32 HitChancePct = 50;
	UPROPERTY(BlueprintReadOnly) FTCDiceExpr DamageDice;
	UPROPERTY(BlueprintReadOnly) FString WeaponName;
	UPROPERTY(BlueprintReadOnly) bool bHighGround = false;
	UPROPERTY(BlueprintReadOnly) bool bRanged = false;
	UPROPERTY(BlueprintReadOnly) TArray<FTCModifierBreakdown> Modifiers;
};

UCLASS()
class TCRPG_API UTCCombatActionCatalog : public UObject
{
	GENERATED_BODY()

public:
	static const TArray<FTCCombatActionDef>& GetAllActionDefs();

	static const FTCCombatActionDef* FindActionDef(FName AbilityId);

	/** 返回指定角色当前可用的战斗热键动作列表（随装备/职业动态调整） */
	static TArray<FTCCombatActionDef> GetActionsForEntity(const UObject* WorldContext, const FTCEntityId& EntityId);

	/** 统一 5e 攻击求解：算出命中加值、优劣势、目标含掩体 AC、伤害骰与精确命中率 */
	static FTCResolvedAttackFormula ResolveAttackFormula(
		const UObject* WorldContext,
		const FTCEntityId& AttackerId,
		const FTCEntityId& TargetId,
		FName AbilityId,
		const FTCVisionResult& Vision);

	/** 精确计算 1d20（含优劣势与 1/20 自然规则）对抗目标 AC 的命中概率百分比 */
	static int32 ComputeHitChancePct(int32 AttackBonus, int32 BonusDieSides, int32 TargetAC, ETCAdvantageMode AdvMode);

	/** 通过 GAS Instant GE + ExecCalc 施加伤害 */
	static void ApplyGasDamage(UTCAbilitySystemComponent* SourceASC, UTCAbilitySystemComponent* TargetASC, float DamageAmount);

	/** 通过 GAS Instant GE 施加治疗 */
	static void ApplyGasHealing(UTCAbilitySystemComponent* SourceASC, UTCAbilitySystemComponent* TargetASC, float HealAmount);
};
