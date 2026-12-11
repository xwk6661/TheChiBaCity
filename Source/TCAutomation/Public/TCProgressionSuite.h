// Copyright TheChiBaCity. All Rights Reserved.
// 小队成长 / 短休 / 成长存档 正反向验收。

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TCRegressionSuite.h"
#include "TCProgressionSuite.generated.h"

UCLASS()
class TCAUTOMATION_API UTCProgressionSuite : public UObject, public ITCRegressionSuite
{
	GENERATED_BODY()

public:
	virtual FString GetSuiteName() const override { return TEXT("VS_ProgressionAndShortRest"); }
	virtual bool RunSuite(UWorld* World, FString& OutDetails) override;
};
