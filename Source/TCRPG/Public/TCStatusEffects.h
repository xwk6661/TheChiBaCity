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

/** 高地远程：Infinite，命中加值以标签形式挂载 */
UCLASS()
class TCRPG_API UTCGE_HighGround_Ranged : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UTCGE_HighGround_Ranged();
};

// ── 数据驱动状态族：类只负责把对应 GameplayTag 挂到目标身上；
//    具体机制（优势 / 禁行动 / 豁免自动失败）由 DT_StatusRules.csv 声明。

UCLASS()
class TCRPG_API UTCGE_Status_Blinded : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UTCGE_Status_Blinded();
};

UCLASS()
class TCRPG_API UTCGE_Status_Charmed : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UTCGE_Status_Charmed();
};

UCLASS()
class TCRPG_API UTCGE_Status_Frightened : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UTCGE_Status_Frightened();
};

UCLASS()
class TCRPG_API UTCGE_Status_Grappled : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UTCGE_Status_Grappled();
};

UCLASS()
class TCRPG_API UTCGE_Status_Incapacitated : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UTCGE_Status_Incapacitated();
};

UCLASS()
class TCRPG_API UTCGE_Status_Paralyzed : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UTCGE_Status_Paralyzed();
};

UCLASS()
class TCRPG_API UTCGE_Status_Restrained : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UTCGE_Status_Restrained();
};

UCLASS()
class TCRPG_API UTCGE_Status_Stunned : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UTCGE_Status_Stunned();
};

UCLASS()
class TCRPG_API UTCGE_Status_Invisible : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UTCGE_Status_Invisible();
};

UCLASS()
class TCRPG_API UTCGE_Status_Exhaustion : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UTCGE_Status_Exhaustion();
};
