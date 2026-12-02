// Copyright TheChiBaCity. All Rights Reserved.
// 3D 多点视线 / 掩体分级 / 潜行视锥（docs/03 §3.3）。

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TCCoreTypes.h"
#include "TCTacticalVisionService.generated.h"

UCLASS()
class TCGRID_API UTCTacticalVisionService : public UObject
{
	GENERATED_BODY()

public:
	void Initialize(UWorld* InWorld);

	/** 多点射线（胸口 90 / 头部 150，允许 ±60cm 探身）判定 LOS 与掩体分级 */
	FTCVisionResult QueryVisionAndCover(const FVector& Origin, const FVector& Target) const;

	/** 110° 视锥 + 距离 + 3D 遮挡 */
	FTCStealthVisionResult QueryStealthDetection(const FVector& ObserverPos, const FVector& ObserverForward, const FVector& TargetPos) const;

private:
	bool TraceCombatLOS(const FVector& From, const FVector& To) const;

	TWeakObjectPtr<UWorld> CachedWorld;
};
