// Copyright TheChiBaCity. All Rights Reserved.
// 战斗系统重构（ExecCalc/技能经济/悬停预测/AoE）与全游戏 UI（背包/装备/角色属性/日志/模态互斥）正反向验收。

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TCRegressionSuite.h"
#include "TCCombatAndUISuite.generated.h"

UCLASS()
class TCAUTOMATION_API UTCCombatAndUISuite : public UObject, public ITCRegressionSuite
{
	GENERATED_BODY()

public:
	virtual FString GetSuiteName() const override { return TEXT("VS_CombatActionsEquipmentAndUI"); }
	virtual bool RunSuite(UWorld* World, FString& OutDetails) override;
};
