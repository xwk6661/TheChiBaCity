// Copyright TheChiBaCity. All Rights Reserved.
// 倒地濒死 / 死亡豁免（小队成员可被治疗救起）正反向验收。

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TCRegressionSuite.h"
#include "TCDownedSuite.generated.h"

UCLASS()
class TCAUTOMATION_API UTCDownedSuite : public UObject, public ITCRegressionSuite
{
	GENERATED_BODY()

public:
	virtual FString GetSuiteName() const override { return TEXT("VS_DownedAndDeathSaves"); }
	virtual bool RunSuite(UWorld* World, FString& OutDetails) override;
};
