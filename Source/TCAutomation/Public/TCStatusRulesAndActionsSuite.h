// 状态规则表与控制类动作回归：规则标志、豁免自动失败/劣势、状态 GE 生命周期、动作目录与 CSV 完整性。

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TCRegressionSuite.h"
#include "TCStatusRulesAndActionsSuite.generated.h"

UCLASS()
class TCAUTOMATION_API UTCStatusRulesAndActionsSuite : public UObject, public ITCRegressionSuite
{
	GENERATED_BODY()

public:
	virtual FString GetSuiteName() const override { return TEXT("VS_StatusRulesAndActions"); }
	virtual bool RunSuite(UWorld* World, FString& OutDetails) override;
};
