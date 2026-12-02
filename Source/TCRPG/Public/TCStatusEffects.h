// Copyright TheChiBaCity. All Rights Reserved.
// 原生回合状态 GE：全部 Infinite，由 UTCTurnManagerSubsystem 的回合计数器移除（docs/03 §1.2 铁律）。

#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "TCStatusEffects.generated.h"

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

/** 高地远程：Infinite，命中加值以标签形式挂载（具体命中公式在 ExecCalc 落地时接） */
UCLASS()
class TCRPG_API UTCGE_HighGround_Ranged : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UTCGE_HighGround_Ranged();
};
