// Copyright TheChiBaCity. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TCRegressionSuite.h"
#include "TCSaveRoundTripSuite.generated.h"

UCLASS()
class TCAUTOMATION_API UTCSaveRoundTripSuite : public UObject, public ITCRegressionSuite
{
	GENERATED_BODY()

public:
	virtual FString GetSuiteName() const override { return TEXT("VS_CorpseLootAndDeltaSave"); }
	virtual bool RunSuite(UWorld* World, FString& OutDetails) override;
};
