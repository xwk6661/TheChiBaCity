// Copyright TheChiBaCity. All Rights Reserved.

#include "TCGridSnapSuite.h"
#include "TCGridSubsystem.h"
#include "TCLog.h"
#include "Engine/World.h"

bool UTCGridSnapSuite::RunSuite(UWorld* World, FString& OutDetails)
{
	if (!World)
	{
		OutDetails = TEXT("无 World 上下文");
		return false;
	}

	UTCGridSubsystem* Grid = World->GetSubsystem<UTCGridSubsystem>();
	if (!Grid)
	{
		OutDetails = TEXT("网格子系统缺失");
		return false;
	}

	TArray<FString> Failures;
	auto Check = [&Failures](bool bCondition, const FString& Label)
	{
		if (!bCondition)
		{
			Failures.Add(Label);
		}
	};

	// 在远端点阵上构建 5x5 单元，避免与关卡真实烘焙格冲突
	constexpr int32 BaseX = 1000;
	constexpr int32 BaseY = 1000;
	for (int32 X = 0; X < 5; ++X)
	{
		for (int32 Y = 0; Y < 5; ++Y)
		{
			const FTCCellCoord Coord(BaseX + X, BaseY + Y, 0);
			const FVector Center((BaseX + X + 0.5f) * TCGridConstants::CellSizeCm, (BaseY + Y + 0.5f) * TCGridConstants::CellSizeCm, 0.f);
			Grid->AddCell(Coord, Center, 0.f, true);
		}
	}

	// 正向：三人同点吸格必须互斥
	const FVector CrowdedLocation((BaseX + 2 + 0.5f) * TCGridConstants::CellSizeCm, (BaseY + 2 + 0.5f) * TCGridConstants::CellSizeCm, 96.f);
	TArray<FTCSnapCandidate> Candidates;
	for (int32 Index = 0; Index < 3; ++Index)
	{
		FTCSnapCandidate Candidate;
		Candidate.EntityId = FTCEntityId(FName(*FString::Printf(TEXT("Test_Party_%d"), Index)));
		Candidate.WorldLocation = CrowdedLocation;
		Candidate.FootZ = 0.f;
		Candidate.CapsuleHalfHeight = 96.f;
		Candidate.CapsuleRadius = 42.f;
		Candidates.Add(Candidate);
	}

	const TMap<FTCEntityId, FTCGridSnapResult> SnapResults = Grid->AllocateCombatSnapCells(Candidates);
	Check(SnapResults.Num() == 3, TEXT("三人吸格未全部返回"));

	TSet<FTCCellCoord> AssignedCells;
	for (const TPair<FTCEntityId, FTCGridSnapResult>& Pair : SnapResults)
	{
		Check(Pair.Value.AssignedCell.IsValid(), TEXT("吸格结果坐标非法"));
		AssignedCells.Add(Pair.Value.AssignedCell);
	}
	Check(AssignedCells.Num() == 3, TEXT("出现双人同格（互斥占格失效）"));

	// 占格遮挡验证：未忽略已占格时 A* 绕行或被挡；释放占格后恢复直达对角 5 格 / 代价 60
	Grid->ReleaseCombatOccupancyForEncounter({ Candidates[0].EntityId, Candidates[1].EntityId, Candidates[2].EntityId });

	// 正向：对角 A* 代价 = 4 * 15
	FTCGridPathFilter Filter;
	const FTCGridPathResult Path = Grid->FindPath(
		FTCCellCoord(BaseX, BaseY, 0),
		FTCCellCoord(BaseX + 4, BaseY + 4, 0),
		200,
		Filter);
	Check(Path.bSuccess, TEXT("对角寻路失败"));
	Check(Path.Path.Num() == 5, TEXT("对角路径段数应为 5"));
	Check(Path.TotalCostUnits == 60, FString::Printf(TEXT("对角代价应为 60，实际 %d"), Path.TotalCostUnits));

	// 反向：不可通行目标必须拒绝
	Grid->SetCellWalkable(FTCCellCoord(BaseX + 4, BaseY, 0), false);
	const FTCGridPathResult BlockedPath = Grid->FindPath(
		FTCCellCoord(BaseX, BaseY, 0),
		FTCCellCoord(BaseX + 4, BaseY, 0),
		200,
		Filter);
	Check(!BlockedPath.bSuccess, TEXT("不可通行目标仍返回成功路径"));

	// 反向：跨层高差超出 120cm 不得吸格
	const FVector HighPlatformLocation((BaseX + 4 + 0.5f) * TCGridConstants::CellSizeCm, (BaseY + 4 + 0.5f) * TCGridConstants::CellSizeCm, 500.f);
	FTCSnapCandidate HighCandidate;
	HighCandidate.EntityId = FTCEntityId(FName(TEXT("Test_HighPlatform")));
	HighCandidate.WorldLocation = HighPlatformLocation;
	HighCandidate.FootZ = 500.f;
	HighCandidate.CapsuleHalfHeight = 96.f;
	HighCandidate.CapsuleRadius = 42.f;

	const TMap<FTCEntityId, FTCGridSnapResult> HighResults = Grid->AllocateCombatSnapCells({ HighCandidate });
	if (const FTCGridSnapResult* Found = HighResults.Find(HighCandidate.EntityId))
	{
		Check(FMath::Abs(Found->TargetWorldPos.Z - 500.f) <= TCGridConstants::SnapMaxDeltaZCm,
			TEXT("跨层误吸：目标格与足底高差超限"));
	}

	Grid->ReleaseCombatOccupancyForEncounter({ HighCandidate.EntityId });

	// 困难地形：进入该格消耗双倍移动力（泥泞/积水）。用远端独立点阵，避开关卡真实烘焙格。
	{
		constexpr int32 DiffX = BaseX + 10;
		const FTCCellCoord NormalCell(DiffX, BaseY, 0);
		const FTCCellCoord MudCell(DiffX + 1, BaseY, 0);
		Grid->AddCell(NormalCell,
			FVector((DiffX + 0.5f) * TCGridConstants::CellSizeCm, (BaseY + 0.5f) * TCGridConstants::CellSizeCm, 0.f),
			0.f, true, false);
		Grid->AddCell(MudCell,
			FVector((DiffX + 1 + 0.5f) * TCGridConstants::CellSizeCm, (BaseY + 0.5f) * TCGridConstants::CellSizeCm, 0.f),
			0.f, true, true);

		const FTCGridPathResult MudPath = Grid->FindPath(NormalCell, MudCell, 60, Filter);
		Check(MudPath.bSuccess, TEXT("困难地形寻路失败"));
		Check(MudPath.TotalCostUnits == 2 * TCGridConstants::StepCostOrthogonal,
			FString::Printf(TEXT("进入困难格代价应为 %d，实际 %d"),
				2 * TCGridConstants::StepCostOrthogonal, MudPath.TotalCostUnits));

		// 可达范围同步收紧：15 单位预算走不进困难格，20 单位刚好够
		const TArray<FTCReachableCellInfo> TightReach = Grid->QueryReachableCells(NormalCell, 15, Filter);
		bool bTightContainsMud = false;
		for (const FTCReachableCellInfo& Info : TightReach)
		{
			bTightContainsMud |= (Info.Cell == MudCell);
		}
		Check(!bTightContainsMud, TEXT("15 单位预算不应够到困难格（可达范围未吃双倍代价）"));

		const TArray<FTCReachableCellInfo> LooseReach = Grid->QueryReachableCells(NormalCell, 20, Filter);
		bool bLooseContainsMud = false;
		for (const FTCReachableCellInfo& Info : LooseReach)
		{
			bLooseContainsMud |= (Info.Cell == MudCell);
		}
		Check(bLooseContainsMud, TEXT("20 单位预算应够到困难格"));
	}

	if (Failures.Num() == 0)
	{
		OutDetails = FString::Printf(TEXT("吸格互斥 3 人通过；对角路径 %d 段/代价 %d；困难地形双倍代价与可达收紧通过；跨层与不可通行反向拦截通过"),
			Path.Path.Num(), Path.TotalCostUnits);
		return true;
	}

	OutDetails = FString::Join(Failures, TEXT("; "));
	return false;
}
