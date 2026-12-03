// Copyright TheChiBaCity. All Rights Reserved.
// 原生回合状态 GE 与伤害/治疗 ExecCalc：回合状态全部 Infinite，由 UTCTurnManagerSubsystem 移除（docs/03 §1.2）。

#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "GameplayEffectExecutionCalculation.h"
#include "TCStatusEffects.generated.h"

/** GAS 伤害结算执行计算（支持 SetByCaller Data.Damage -> 写入 IncomingDamage） */
UCLASS()
class TCRPG_API UTCDamageExecution : public UGameplayEffectExecutionCalculation
{
	GENERATED_BODY()

public:
	UTCDamageExecution();

	virtual void Execute_Implementation(
		const FGameplayEffectCustomExecutionParameters& ExecutionParams,
		FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const override;
};

/** Instant 伤害 GE：走 UTCDamageExecution + SetByCaller Data.Damage */
UCLASS()
class TCRPG_API UTCGE_Damage_Instant : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UTCGE_Damage_Instant();
};

/** Instant 治疗 GE：SetByCaller Data.Healing -> IncomingHealing */
UCLASS()
class TCRPG_API UTCGE_Healing_Instant : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UTCGE_Healing_Instant();
};

/** 倒地：Infinite，附带 State.Condition.Prone */
UCLASS()
class TCRPG_API UTCGE_Status_Prone : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UTCGE_Status_Prone();
};

/** 中毒：Infinite，附带 State.Condition.Poisoned */
UCLASS()
class TCRPG_API UTCGE_Status_Poisoned : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UTCGE_Status_Poisoned();
};

/** 燃烧：Infinite，附带 State.Condition.Burning */
UCLASS()
class TCRPG_API UTCGE_Status_Burning : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UTCGE_Status_Burning();
};

/** 祝福术：Infinite，附带 State.Condition.Bless（命中/豁免 +1d4，需专注） */
UCLASS()
class TCRPG_API UTCGE_Status_Bless : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UTCGE_Status_Bless();
};

/** 回避姿态：Infinite，附带 State.Condition.Dodging（受击攻击方劣势） */
UCLASS()
class TCRPG_API UTCGE_Action_Dodge : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UTCGE_Action_Dodge();
};

/** 撤离姿态：Infinite，附带 Action.Disengage + State.Condition.Disengaged */
UCLASS()
class TCRPG_API UTCGE_Action_Disengage : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UTCGE_Action_Disengage();
};

/** 半身掩体：Infinite，ArmorClass +2 */
UCLASS()
class TCRPG_API UTCGE_Cover_Half : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UTCGE_Cover_Half();
};

/** 四分之三掩体：Infinite，ArmorClass +5 */
UCLASS()
class TCRPG_API UTCGE_Cover_ThreeQuarters : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UTCGE_Cover_ThreeQuarters();
};

/** 高地远程：Infinite，命中加值以标签形式挂载 */
UCLASS()
class TCRPG_API UTCGE_HighGround_Ranged : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UTCGE_HighGround_Ranged();
};
