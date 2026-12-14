// Copyright TheChiBaCity. All Rights Reserved.
// 战斗动作/法术目录与 5e 命中/优劣势统一求解器：供服务端技能结算与客户端悬停预测共用。

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TCCoreTypes.h"
#include "TCCombatActionCatalog.generated.h"

class UTCAbilitySystemComponent;
class UTCAttributeSet;
class UGameplayEffect;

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
	/** 目标处于近战自动重击状态（麻痹 / 昏迷）；由状态规则表声明 */
	UPROPERTY(BlueprintReadOnly) bool bMeleeAutoCrit = false;
	UPROPERTY(BlueprintReadOnly) TArray<FTCModifierBreakdown> Modifiers;
};

/** 一次 5e 豁免的结果；自动失败 / 优劣势均由状态规则表提供。 */
USTRUCT(BlueprintType)
struct TCRPG_API FTCSavingThrowResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) bool bAutoFailed = false;
	UPROPERTY(BlueprintReadOnly) bool bSaved = false;
	UPROPERTY(BlueprintReadOnly) int32 Roll = 0;
	UPROPERTY(BlueprintReadOnly) int32 Modifier = 0;
	UPROPERTY(BlueprintReadOnly) int32 Total = 0;
	UPROPERTY(BlueprintReadOnly) ETCAdvantageMode AdvantageMode = ETCAdvantageMode::Normal;
};

UCLASS()
class TCRPG_API UTCCombatActionCatalog : public UObject
{
	GENERATED_BODY()

public:
	static const TArray<FTCCombatActionDef>& GetAllActionDefs();

	static const FTCCombatActionDef* FindActionDef(FName AbilityId);

	/** 是否必须接近目标才能施展（近战 GAS 攻击 / 近身对抗 / 处决） */
	static bool IsMeleeAction(const FTCCombatActionDef& Def);

	/** 动作状态 Id -> 原生 Infinite GE；未知状态返回 nullptr（数据里写错时静默跳过而非崩溃） */
	static UClass* FindStatusEffectClass(FName StatusId);

	/** 动作状态 Id -> 用于回合生命周期匹配的 GameplayTag */
	static FGameplayTag FindStatusConditionTag(FName StatusId);

	/** 状态 Id 的中文显示名（日志 / HUD 共用，避免把 Prone 这类内部名直接丢给玩家） */
	static FText GetStatusDisplayName(FName StatusId);

	/** 状态 Id 的完整说明（单位观察 / HUD 共用，集中维护文案而不是散落在 UI if 链里） */
	static FText GetStatusDescription(FName StatusId);

	/** 统一豁免 DC 公式：Fixed / Spellcasting / Strength */
	static int32 ResolveSaveDC(
		const UTCAbilitySystemComponent* SourceASC,
		FGameplayTag AbilityTag,
		ETCSaveDCFormula Formula,
		int32 FixedDC);

	/** 统一豁免掷骰：力量/敏捷自动失败、束缚敏捷劣势等都从状态规则表读取。 */
	static FTCSavingThrowResult ResolveSavingThrow(
		const UTCAbilitySystemComponent* TargetASC,
		FGameplayTag SaveAbilityTag,
		int32 SaveDC,
		int64 Seed);

	/** 豁免失败概率（预览与结算同口径；自动失败=100）。 */
	static int32 ComputeSaveFailChancePct(
		int32 Modifier,
		int32 SaveDC,
		ETCAdvantageMode AdvantageMode,
		bool bAutoFail);

	/**
	 * 通用状态挂载：Apply Infinite GE + 登记回合生命周期 + 广播 StatusChanged。
	 * 动作表只声明 StatusId / 轮数 / 相位 / 是否专注，结算代码不再按 AbilityId 判断。
	 */
	static bool ApplyActionStatus(
		UTCAbilitySystemComponent* SourceASC,
		UTCAbilitySystemComponent* TargetASC,
		const FTCEntityId& SourceId,
		const FTCEntityId& TargetId,
		FName StatusId,
		int32 Rounds,
		ETCTurnTickPhase TickPhase,
		bool bConcentration);

	/** 返回指定角色当前可用的战斗热键动作列表（随装备/职业动态调整） */
	static TArray<FTCCombatActionDef> GetActionsForEntity(const UObject* WorldContext, const FTCEntityId& EntityId);

	/** 默认攻击招式：优先匹配远程/近战偏好，找不到时回退首个 GAS 攻击 */
	static FName GetDefaultAttackActionId(const UObject* WorldContext, const FTCEntityId& EntityId, bool bPreferRanged);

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
