// Copyright TheChiBaCity. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TCRegressionSuite.h"
#include "TCGridSnapSuite.generated.h"

UCLASS()
class TCAUTOMATION_API UTCGridSnapSuite : public UObject, public ITCRegressionSuite
{
	GENERATED_BODY()

public:
	virtual FString GetSuiteName() const override { return TEXT("VS_NavMeshToGridAntiWallSnap"); }
	virtual bool RunSuite(UWorld* World, FString& OutDetails) override;
};
