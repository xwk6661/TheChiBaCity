// Copyright TheChiBaCity. All Rights Reserved.
// M2 关卡烘焙验收：网格单元、实体唯一 ID、4 个 Co-op 出生点、探针机位齐全。

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TCRegressionSuite.h"
#include "TCLevelBakeSuite.generated.h"

UCLASS()
class TCAUTOMATION_API UTCLevelBakeSuite : public UObject, public ITCRegressionSuite
{
	GENERATED_BODY()

public:
	virtual FString GetSuiteName() const override { return TEXT("VS_LevelBakeAndGridCoverage"); }
	virtual bool RunSuite(UWorld* World, FString& OutDetails) override;
};
