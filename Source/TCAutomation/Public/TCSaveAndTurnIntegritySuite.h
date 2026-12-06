// Copyright TheChiBaCity. All Rights Reserved.
// 存档与回合完整性回归：死亡读档、主档损坏回退、对话进度恢复、交互距离 / 工具 / 放行开门、出口结算、阵亡让出回合。

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TCRegressionSuite.h"
#include "TCSaveAndTurnIntegritySuite.generated.h"

UCLASS()
class TCAUTOMATION_API UTCSaveAndTurnIntegritySuite : public UObject, public ITCRegressionSuite
{
	GENERATED_BODY()

public:
	virtual FString GetSuiteName() const override { return TEXT("VS_SaveAndTurnIntegrity"); }
	virtual bool RunSuite(UWorld* World, FString& OutDetails) override;
};
