// Copyright TheChiBaCity. All Rights Reserved.
// M2 防 S/L 确定性与原子存档 .bak 回退验收。

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TCRegressionSuite.h"
#include "TCAntiSaveScumSuite.generated.h"

UCLASS()
class TCAUTOMATION_API UTCAntiSaveScumSuite : public UObject, public ITCRegressionSuite
{
	GENERATED_BODY()

public:
	virtual FString GetSuiteName() const override { return TEXT("VS_AntiSaveScumDeterminism"); }
	virtual bool RunSuite(UWorld* World, FString& OutDetails) override;
};
