// Copyright TheChiBaCity. All Rights Reserved.
// 回归套件接口：每个模块至少 1 正向 + 1 反向用例（docs/06 §3.1 DoD）。

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "TCRegressionSuite.generated.h"

UINTERFACE(MinimalAPI)
class UTCRegressionSuite : public UInterface
{
	GENERATED_BODY()
};

class TCAUTOMATION_API ITCRegressionSuite
{
	GENERATED_BODY()

public:
	virtual FString GetSuiteName() const = 0;

	/** 返回 true 表示全部通过；Details 用于写 Regression_Summary.json */
	virtual bool RunSuite(UWorld* World, FString& OutDetails) = 0;
};
