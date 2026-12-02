// Copyright TheChiBaCity. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TCRegressionSuite.h"
#include "TCRuleMathSuite.generated.h"

UCLASS()
class TCAUTOMATION_API UTCRuleMathSuite : public UObject, public ITCRegressionSuite
{
	GENERATED_BODY()

public:
	virtual FString GetSuiteName() const override { return TEXT("VS_RuleMath"); }
	virtual bool RunSuite(UWorld* World, FString& OutDetails) override;
};
