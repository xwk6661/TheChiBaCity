// Copyright TheChiBaCity. All Rights Reserved.

#include "TCGridPathfinder.h"
#include "TCGridSubsystem.h"
#include "TCGridTypes.h"
#include "TCLog.h"
#include "Algo/Reverse.h"

namespace
{
	struct FTCOpenNode
	{
		FTCCellCoord Coord;
		int32 G = 0;
		int32 F = 0;
	};
}

int32 UTCGridPathfinder::Heuristic(const FTCCellCoord& A, const FTCCellCoord& B)
{
	const int32 Dx = FMath::Abs(A.X - B.X);
	const int32 Dy = FMath::Abs(A.Y - B.Y);
	const int32 MinStep = FMath::Min(Dx, Dy);
	const int32 MaxStep = FMath::Max(Dx, Dy);
	return TCGridConstants::StepCostDiagonal * MinStep + TCGridConstants::StepCostOrthogonal * (MaxStep - MinStep);
}

bool UTCGridPathfinder::IsCellUsable(const UTCGridSubsystem& Grid, const FTCCellCoord& Coord, const FTCGridPathFilter& Filter)
{
	const FTCGridCellData* Cell = Grid.GetCell(Coord);
	if (!Cell || !Cell->bWalkable)
	{
		return false;
	}

	if (Cell->bDifficultTerrain && !Filter.bAllowDifficultTerrain)
	{
		return false;
	}

	if (Cell->OccupantId.IsValid() && !Filter.IgnoredEntities.Contains(Cell->OccupantId))
	{
		return false;
	}

	return true;
}

FTCGridPathResult UTCGridPathfinder::FindPath(
	const UTCGridSubsystem& Grid,
	const FTCCellCoord& From,
	const FTCCellCoord& To,
	int32 MaxBudget,
	const FTCGridPathFilter& Filter) const
{
	FTCGridPathResult Result;

	if (!From.IsValid() || !To.IsValid())
	{
		return Result;
	}

	if (From == To)
	{
		Result.bSuccess = true;
		Result.Path.Add(From);
		return Result;
	}

	if (!IsCellUsable(Grid, To, Filter))
	{
		return Result;
	}

	TArray<FTCOpenNode> Open;
	TMap<FTCCellCoord, int32> GScore;
	TMap<FTCCellCoord, FTCCellCoord> CameFrom;
	TSet<FTCCellCoord> Closed;

	GScore.Add(From, 0);
	Open.HeapPush(FTCOpenNode{ From, 0, Heuristic(From, To) }, [](const FTCOpenNode& A, const FTCOpenNode& B)
	{
		return A.F < B.F;
	});

	TArray<FTCGridNeighbor> Neighbors;
	const int32 EffectiveBudget = MaxBudget > 0 ? MaxBudget : TNumericLimits<int32>::Max();

	while (Open.Num() > 0)
	{
		FTCOpenNode Current;
		Open.HeapPop(Current, [](const FTCOpenNode& A, const FTCOpenNode& B)
		{
			return A.F < B.F;
		});

		if (Current.Coord == To)
		{
			// 回溯
			FTCCellCoord Step = To;
			Result.Path.Add(Step);
			while (const FTCCellCoord* Prev = CameFrom.Find(Step))
			{
				Step = *Prev;
				Result.Path.Add(Step);
			}
			Algo::Reverse(Result.Path);
			Result.bSuccess = true;
			Result.TotalCostUnits = Current.G;
			return Result;
		}

		if (Closed.Contains(Current.Coord))
		{
			continue;
		}
		Closed.Add(Current.Coord);

		Neighbors.Reset();
		Grid.GetNeighbors(Current.Coord, Neighbors);

		for (const FTCGridNeighbor& Neighbor : Neighbors)
		{
			if (!IsCellUsable(Grid, Neighbor.Coord, Filter) || Closed.Contains(Neighbor.Coord))
			{
				continue;
			}

			const int32 StepCost = Neighbor.CostUnits + Neighbor.ClimbBonus;
			const int32 TentativeG = Current.G + StepCost;
			if (TentativeG > EffectiveBudget)
			{
				continue;
			}

			const int32* KnownG = GScore.Find(Neighbor.Coord);
			if (KnownG && *KnownG <= TentativeG)
			{
				continue;
			}

			GScore.Add(Neighbor.Coord, TentativeG);
			CameFrom.Add(Neighbor.Coord, Current.Coord);
			Open.HeapPush(FTCOpenNode{ Neighbor.Coord, TentativeG, TentativeG + Heuristic(Neighbor.Coord, To) },
				[](const FTCOpenNode& A, const FTCOpenNode& B)
				{
					return A.F < B.F;
				});
		}
	}

	return Result;
}

TArray<FTCReachableCellInfo> UTCGridPathfinder::QueryReachable(
	const UTCGridSubsystem& Grid,
	const FTCCellCoord& Origin,
	int32 Budget,
	const FTCGridPathFilter& Filter) const
{
	TArray<FTCReachableCellInfo> Result;

	if (!Origin.IsValid() || Budget <= 0)
	{
		return Result;
	}

	TMap<FTCCellCoord, int32> BestCost;
	BestCost.Add(Origin, 0);

	TArray<FTCCellCoord> Frontier;
	Frontier.Add(Origin);

	TArray<FTCGridNeighbor> Neighbors;

	while (Frontier.Num() > 0)
	{
		// 代价最小的优先（网格规模小，线性取最小足够；后续可换堆）
		int32 BestIndex = 0;
		int32 BestCostValue = TNumericLimits<int32>::Max();
		for (int32 Index = 0; Index < Frontier.Num(); ++Index)
		{
			const int32 Cost = BestCost.FindRef(Frontier[Index]);
			if (Cost < BestCostValue)
			{
				BestCostValue = Cost;
				BestIndex = Index;
			}
		}

		const FTCCellCoord Current = Frontier[BestIndex];
		Frontier.RemoveAtSwap(BestIndex);

		Neighbors.Reset();
		Grid.GetNeighbors(Current, Neighbors);

		for (const FTCGridNeighbor& Neighbor : Neighbors)
		{
			if (!IsCellUsable(Grid, Neighbor.Coord, Filter))
			{
				continue;
			}

			const int32 NewCost = BestCostValue + Neighbor.CostUnits + Neighbor.ClimbBonus;
			if (NewCost > Budget)
			{
				continue;
			}

			const int32* KnownCost = BestCost.Find(Neighbor.Coord);
			if (KnownCost && *KnownCost <= NewCost)
			{
				continue;
			}

			BestCost.Add(Neighbor.Coord, NewCost);
			Frontier.Add(Neighbor.Coord);
		}
	}

	Result.Reserve(BestCost.Num());
	for (const TPair<FTCCellCoord, int32>& Pair : BestCost)
	{
		FTCReachableCellInfo Info;
		Info.Cell = Pair.Key;
		Info.CostUnits = Pair.Value;
		Result.Add(Info);
	}

	return Result;
}
