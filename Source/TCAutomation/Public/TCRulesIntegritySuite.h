// Copyright TheChiBaCity. All Rights Reserved.
// 规则完整性回归：检定优势、攻击骰确定性、奇袭阵营、专注跨 ASC、战后清状态、卸甲 AC、AoE 分层。
// 这些都是此前 9 套件覆盖不到的盲区（见 README §6.1 的回归说明）。

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TCRegressionSuite.h"
#include "TCRulesIntegritySuite.generated.h"

UCLASS()
class TCAUTOMATION_API UTCRulesIntegritySuite : public UObject, public ITCRegressionSuite
{
	GENERATED_BODY()

public:
	virtual FString GetSuiteName() const override { return TEXT("VS_RulesIntegrity"); }
	virtual bool RunSuite(UWorld* World, FString& OutDetails) override;
};
