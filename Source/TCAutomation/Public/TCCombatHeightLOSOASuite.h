// Copyright TheChiBaCity. All Rights Reserved.
// M2 战斗高地/LOS掩体/主线防逃课门禁/专注打断与借机断点验收。

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TCRegressionSuite.h"
#include "TCCombatHeightLOSOASuite.generated.h"

UCLASS()
class TCAUTOMATION_API UTCCombatHeightLOSOASuite : public UObject, public ITCRegressionSuite
{
	GENERATED_BODY()

public:
	virtual FString GetSuiteName() const override { return TEXT("VS_CombatHeightLOSAndOA"); }
	virtual bool RunSuite(UWorld* World, FString& OutDetails) override;
};
