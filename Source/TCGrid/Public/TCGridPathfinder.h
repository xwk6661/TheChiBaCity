// Copyright TheChiBaCity. All Rights Reserved.
// 高度感知 A*（正交 10 / 对角 15 / 爬坡 +10，禁切全阻墙角）。

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TCCoreTypes.h"
#include "TCGridPathfinder.generated.h"

class UTCGridSubsystem;

UCLASS()
class TCGRID_API UTCGridPathfinder : public UObject
{
	GENERATED_BODY()

public:
	FTCGridPathResult FindPath(
		const UTCGridSubsystem& Grid,
		const FTCCellCoord& From,
		const FTCCellCoord& To,
		int32 MaxBudget,
		const FTCGridPathFilter& Filter) const;

	TArray<FTCReachableCellInfo> QueryReachable(
		const UTCGridSubsystem& Grid,
		const FTCCellCoord& Origin,
		int32 Budget,
		const FTCGridPathFilter& Filter) const;

private:
	static int32 Heuristic(const FTCCellCoord& A, const FTCCellCoord& B);

	static bool IsCellUsable(const UTCGridSubsystem& Grid, const FTCCellCoord& Coord, const FTCGridPathFilter& Filter);
};
