// Copyright TheChiBaCity. All Rights Reserved.

#include "TCGridSubsystem.h"
#include "TCGridPathfinder.h"
#include "TCGridVolume.h"
#include "TCDifficultTerrainZone.h"
#include "TCTacticalVisionService.h"
#include "TCServiceRegistry.h"
#include "TCLog.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "EngineUtils.h"
#include "CollisionQueryParams.h"
#include "Misc/FileHelper.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"

namespace
{
	constexpr int32 SnapSearchMaxRadius = 8;

	int32 ChebyshevDistance(const FTCCellCoord& A, const FTCCellCoord& B)
	{
		return FMath::Max(FMath::Abs(A.X - B.X), FMath::Abs(A.Y - B.Y));
	}
}

bool UTCGridSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}

	const UWorld* World = Cast<UWorld>(Outer);
	return World != nullptr
		&& (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UTCGridSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	Pathfinder = NewObject<UTCGridPathfinder>(this, TEXT("TCGridPathfinder"));
	VisionService = NewObject<UTCTacticalVisionService>(this, TEXT("TCTacticalVisionService"));
	if (VisionService)
	{
		VisionService->Initialize(GetWorld());
	}

	if (UTCServiceRegistry* Registry = GetWorld() ? GetWorld()->GetSubsystem<UTCServiceRegistry>() : nullptr)
	{
		Registry->RegisterService(TCServiceKeys::GridQuery, this);
	}

	UE_LOG(LogTCGrid, Log, TEXT("[Grid] 子系统初始化（单元边长 %.0fcm）"), CellSizeCm);
}

void UTCGridSubsystem::Deinitialize()
{
	if (UTCServiceRegistry* Registry = GetWorld() ? GetWorld()->GetSubsystem<UTCServiceRegistry>() : nullptr)
	{
		Registry->UnregisterService(TCServiceKeys::GridQuery, this);
	}

	ClearAllCells();
	Super::Deinitialize();
}

void UTCGridSubsystem::RegisterVolume(ATCGridVolume* Volume)
{
	if (!IsValid(Volume))
	{
		return;
	}

	Volumes.AddUnique(Volume);
	BuildCellsInBounds(Volume->GetGridBounds(), Volume->GetEffectiveCellSize());
}

void UTCGridSubsystem::UnregisterVolume(ATCGridVolume* Volume)
{
	Volumes.Remove(Volume);
}

void UTCGridSubsystem::RebuildFromVolumes()
{
	ClearAllCells();
	for (const TObjectPtr<ATCGridVolume>& Volume : Volumes)
	{
		if (IsValid(Volume))
		{
			BuildCellsInBounds(Volume->GetGridBounds(), Volume->GetEffectiveCellSize());
		}
	}
}

void UTCGridSubsystem::ClearAllCells()
{
	Cells.Reset();
	ColumnIndex.Reset();
	ReservedCells.Reset();
	GridLinks.Reset();
	ZoneMarkedCells.Reset();
	BakedCellCount = 0;
}

void UTCGridSubsystem::IndexCell(const FTCCellCoord& Coord, const FTCGridCellData& Data)
{
	Cells.Add(Coord, Data);
	ColumnIndex.FindOrAdd(FIntPoint(Coord.X, Coord.Y)).Add(Coord);
}

bool UTCGridSubsystem::IsCellBlockedByObstacle(const FVector& FloorCenter) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	// 只允许"几何体/道具"充当障碍：按碰撞对象类型查询，Pawn（角色胶囊）自然被排除。
	// 历史 Bug：此处曾用 ECC_WorldStatic 通道做 OverlapBlockingTest，而 Pawn 胶囊对该通道
	// 是 Block，烘焙发生在 BeginPlay（小队正站在场上），于是每个角色的 120×120×180 包围盒
	// 会把自身与相邻格一并永久判成不可行走 —— 表现为"移动范围只剩一条 1 格宽走廊"，
	// 且事后回查该格 Overlap 为空（角色早已被吸格移走），极难定位。
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjectParams.AddObjectTypesToQuery(ECC_WorldDynamic);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(TCGridCellObstacle), false);
	const FCollisionShape Shape = FCollisionShape::MakeBox(FVector(CellSizeCm * 0.4f, CellSizeCm * 0.4f, 90.f));
	const FVector BoxCenter = FloorCenter + FVector(0.f, 0.f, 95.f);

	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps, BoxCenter, FQuat::Identity, ObjectParams, Shape, Params);

	// 只有"真的会挡住角色"的几何才算障碍。
	// 历史坑（2026-12-06 实测）：ATCExitZone 是 QueryOnly + WorldDynamic 的触发盒，按对象类型
	// 查询会和箱子一样被命中，于是出口把自己脚下 2 格烘成不可走 —— 出口永远进不去，而回归
	// 用的是合成用例，看不出这个坑。现在按"对 Pawn 通道是否 Block"过滤：
	// 触发器/纯查询体积（Overlap/Ignore）不再参与可通行性判定。
	for (const FOverlapResult& Overlap : Overlaps)
	{
		const UPrimitiveComponent* Component = Overlap.GetComponent();
		if (Component && Component->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block)
		{
			return true;
		}
	}

	return false;
}

void UTCGridSubsystem::BuildCellsInBounds(const FBox& Bounds, float InCellSizeCm)
{
	UWorld* World = GetWorld();
	if (!World || Bounds.GetSize().IsNearlyZero())
	{
		return;
	}

	if (InCellSizeCm > 1.f)
	{
		CellSizeCm = InCellSizeCm;
	}

	const int32 MinX = FMath::FloorToInt(Bounds.Min.X / CellSizeCm);
	const int32 MaxX = FMath::FloorToInt(Bounds.Max.X / CellSizeCm);
	const int32 MinY = FMath::FloorToInt(Bounds.Min.Y / CellSizeCm);
	const int32 MaxY = FMath::FloorToInt(Bounds.Max.Y / CellSizeCm);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(TCGridBake), false);

	// 道具（`TCNoWalkSurface`）不参与"地面"探测。
	// 两个坑叠在一起：① 道具顶面不该成为战斗格；② `LineTraceMultiByChannel` **遇到第一个
	// blocking hit 就结束**——如果只在命中回调里 `continue` 跳过道具，箱子底下那格会直接
	// 消失（实测少 8 格，掩体位置变成空洞），而不是变成"不可走"。必须在射线参数里忽略它们，
	// 让射线打到真正的地面，再由 IsCellBlockedByObstacle 的重叠查询把该格判为不可走。
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (It->ActorHasTag(FName(TEXT("TCNoWalkSurface"))))
		{
			Params.AddIgnoredActor(*It);
		}
	}

	int32 Created = 0;
	for (int32 X = MinX; X <= MaxX; ++X)
	{
		for (int32 Y = MinY; Y <= MaxY; ++Y)
		{
			const float CenterX = (static_cast<float>(X) + 0.5f) * CellSizeCm;
			const float CenterY = (static_cast<float>(Y) + 0.5f) * CellSizeCm;
			const FVector Top(CenterX, CenterY, Bounds.Max.Z + 50.f);
			const FVector Bottom(CenterX, CenterY, Bounds.Min.Z - 50.f);

			TArray<FHitResult> Hits;
			World->LineTraceMultiByChannel(Hits, Top, Bottom, ECC_WorldStatic, Params);

			for (const FHitResult& Hit : Hits)
			{
				if (Hit.ImpactNormal.Z < 0.7f)
				{
					continue;
				}

				// 占格契约：只有地形/建筑面能成为战斗格，道具（箱/桶/掩体墙）的顶面不算。
				// 否则把 120cm 掩体对齐格心后，它会给自己头顶造一格"可站立的箱子顶"——
				// 实测会出现 100/155/240cm 的孤立高格，角色能爬上箱子/墙头。道具应由
				// "脚下那格被判为不可走"来表达，而不是"多出一格地板"。
				if (const AActor* HitActor = Hit.GetActor())
				{
					if (HitActor->ActorHasTag(FName(TEXT("TCNoWalkSurface"))))
					{
						continue;
					}
				}

				const float FloorZ = static_cast<float>(Hit.ImpactPoint.Z);
				const int32 Layer = FMath::RoundToInt(FloorZ / TCGridConstants::LayerHeightCm);
				const FTCCellCoord Coord(X, Y, Layer);

				if (Cells.Contains(Coord))
				{
					continue;
				}

				// 多层净空：同列内上下可站面间距 < 220cm 视为冲突
				bool bClearanceConflict = false;
				if (const TArray<FTCCellCoord>* Column = ColumnIndex.Find(FIntPoint(X, Y)))
				{
					for (const FTCCellCoord& Existing : *Column)
					{
						if (const FTCGridCellData* ExistingCell = Cells.Find(Existing))
						{
							if (FMath::Abs(ExistingCell->FloorZ - FloorZ) < TCGridConstants::MinLayerClearanceCm)
							{
								bClearanceConflict = true;
								break;
							}
						}
					}
				}

				if (bClearanceConflict)
				{
					continue;
				}

				FTCGridCellData Data;
				Data.Coord = Coord;
				Data.Center = FVector(CenterX, CenterY, FloorZ);
				Data.FloorZ = FloorZ;
				Data.bWalkable = !IsCellBlockedByObstacle(Data.Center);

				IndexCell(Coord, Data);
				++Created;
			}
		}
	}

	UE_LOG(LogTCGrid, Log, TEXT("[Grid] 烘焙单元 %d 个（累计 %d），边界 %s"),
		Created, Cells.Num(), *Bounds.ToString());

	BakedCellCount += Created;

	// 区先注册、格后烘焙：这一步把先前登记的困难地形区补打到新格上
	ApplyDifficultTerrainZones();

	// 场景摆放 ↔ 格子覆盖的离线核对通道（默认关闭，仅 -TCGridAudit 时导出）
	if (FParse::Param(FCommandLine::Get(), TEXT("TCGridAudit")))
	{
		DumpGridAudit();
	}
}

void UTCGridSubsystem::DumpGridAudit() const
{
	const FString CsvPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("GridAudit.csv"));
	UWorld* World = GetWorld();

	FString Out = TEXT("X,Y,Layer,FloorZ,Walkable,Difficult,Occupant,Blockers\n");
	for (const TPair<FTCCellCoord, FTCGridCellData>& Pair : Cells)
	{
		const FTCGridCellData& Cell = Pair.Value;
		FString Blockers;

		if (!Cell.bWalkable && World)
		{
			// 与 IsCellBlockedByObstacle 同一探测盒，只为把"谁把它烘死的"记下来
			FCollisionObjectQueryParams ObjectParams;
			ObjectParams.AddObjectTypesToQuery(ECC_WorldStatic);
			ObjectParams.AddObjectTypesToQuery(ECC_WorldDynamic);
			FCollisionQueryParams Params(SCENE_QUERY_STAT(TCGridAuditCell), false);
			const FCollisionShape Shape = FCollisionShape::MakeBox(
				FVector(CellSizeCm * 0.4f, CellSizeCm * 0.4f, 90.f));

			TArray<FOverlapResult> Overlaps;
			World->OverlapMultiByObjectType(Overlaps, Cell.Center + FVector(0.f, 0.f, 95.f),
				FQuat::Identity, ObjectParams, Shape, Params);

			TArray<FString> Names;
			for (const FOverlapResult& Overlap : Overlaps)
			{
				if (const AActor* Blocker = Overlap.GetActor())
				{
					Names.AddUnique(Blocker->GetActorNameOrLabel());
				}
			}
			Blockers = FString::Join(Names, TEXT("|"));
		}

		Out += FString::Printf(TEXT("%d,%d,%d,%.1f,%d,%d,%s,%s\n"),
			Cell.Coord.X, Cell.Coord.Y, Cell.Coord.Layer, Cell.FloorZ,
			Cell.bWalkable ? 1 : 0, Cell.bDifficultTerrain ? 1 : 0,
			*Cell.OccupantId.ToString(), *Blockers);
	}

	FFileHelper::SaveStringToFile(Out, *CsvPath);
	UE_LOG(LogTCGrid, Log, TEXT("[GridAudit] 已导出 %d 格 -> %s"), Cells.Num(), *CsvPath);
}

void UTCGridSubsystem::RegisterDifficultZone(ATCDifficultTerrainZone* Zone)
{
	if (!IsValid(Zone))
	{
		return;
	}

	DifficultZones.AddUnique(Zone);
	ApplyDifficultTerrainZones();
}

void UTCGridSubsystem::UnregisterDifficultZone(ATCDifficultTerrainZone* Zone)
{
	DifficultZones.Remove(Zone);
	ApplyDifficultTerrainZones();
}

void UTCGridSubsystem::ApplyDifficultTerrainZones()
{
	// 只清理"上一轮由区打上的标"，不碰 AddCell 显式指定的困难格（回归用例会自己造困难格）
	for (const FTCCellCoord& Coord : ZoneMarkedCells)
	{
		if (FTCGridCellData* Cell = Cells.Find(Coord))
		{
			Cell->bDifficultTerrain = false;
		}
	}
	ZoneMarkedCells.Reset();

	for (TPair<FTCCellCoord, FTCGridCellData>& Pair : Cells)
	{
		for (const TObjectPtr<ATCDifficultTerrainZone>& Zone : DifficultZones)
		{
			if (!IsValid(Zone) || !Zone->bMarkDifficult)
			{
				continue;
			}

			if (Zone->ContainsCellCenter(Pair.Value.Center, Pair.Value.FloorZ))
			{
				Pair.Value.bDifficultTerrain = true;
				ZoneMarkedCells.Add(Pair.Key);
				break;
			}
		}
	}

	UE_LOG(LogTCGrid, Log, TEXT("[Grid] 困难地形区 %d 个，标定格 %d 个"), DifficultZones.Num(), ZoneMarkedCells.Num());
}

int32 UTCGridSubsystem::GetDifficultCellCount() const
{
	int32 Count = 0;
	for (const TPair<FTCCellCoord, FTCGridCellData>& Pair : Cells)
	{
		if (Pair.Value.bWalkable && Pair.Value.bDifficultTerrain)
		{
			++Count;
		}
	}
	return Count;
}

const FTCGridCellData* UTCGridSubsystem::GetCell(const FTCCellCoord& Coord) const
{
	return Cells.Find(Coord);
}

FTCGridCellData* UTCGridSubsystem::FindMutableCell(const FTCCellCoord& Coord)
{
	return Cells.Find(Coord);
}

void UTCGridSubsystem::SetCellWalkable(const FTCCellCoord& Coord, bool bWalkable)
{
	if (FTCGridCellData* Cell = FindMutableCell(Coord))
	{
		Cell->bWalkable = bWalkable;
	}
}

void UTCGridSubsystem::AddCell(const FTCCellCoord& Coord, const FVector& Center, float FloorZ, bool bWalkable, bool bDifficultTerrain)
{
	if (!Coord.IsValid() || Cells.Contains(Coord))
	{
		return;
	}

	FTCGridCellData Data;
	Data.Coord = Coord;
	Data.Center = Center;
	Data.FloorZ = FloorZ;
	Data.bWalkable = bWalkable;
	Data.bDifficultTerrain = bDifficultTerrain;

	IndexCell(Coord, Data);
}

void UTCGridSubsystem::AddGridLink(const FTCCellCoord& A, const FTCCellCoord& B)
{
	if (!A.IsValid() || !B.IsValid())
	{
		return;
	}

	GridLinks.FindOrAdd(A).Add(B);
	GridLinks.FindOrAdd(B).Add(A);
}

bool UTCGridSubsystem::HasGridLink(const FTCCellCoord& A, const FTCCellCoord& B) const
{
	const TSet<FTCCellCoord>* Linked = GridLinks.Find(A);
	return Linked && Linked->Contains(B);
}

void UTCGridSubsystem::GetNeighbors(const FTCCellCoord& Coord, TArray<FTCGridNeighbor>& OutNeighbors) const
{
	OutNeighbors.Reset();

	const FTCGridCellData* From = GetCell(Coord);
	if (!From)
	{
		return;
	}

	static const int32 DirX[8] = { 1, -1, 0, 0, 1, 1, -1, -1 };
	static const int32 DirY[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };

	for (int32 Index = 0; Index < 8; ++Index)
	{
		const int32 Dx = DirX[Index];
		const int32 Dy = DirY[Index];
		const bool bDiagonal = (Dx != 0 && Dy != 0);

		if (bDiagonal)
		{
			// 禁切全阻墙角
			const FTCGridCellData* SideA = GetCell(FTCCellCoord(Coord.X + Dx, Coord.Y, Coord.Layer));
			const FTCGridCellData* SideB = GetCell(FTCCellCoord(Coord.X, Coord.Y + Dy, Coord.Layer));
			if (!SideA || !SideA->bWalkable || !SideB || !SideB->bWalkable)
			{
				continue;
			}
		}

		const int32 TargetX = Coord.X + Dx;
		const int32 TargetY = Coord.Y + Dy;

		const FTCGridCellData* TargetCell = GetCell(FTCCellCoord(TargetX, TargetY, Coord.Layer));
		int32 ClimbBonus = 0;

		if (!TargetCell)
		{
			// 同列跨层（台阶/斜坡）：找高差在可爬范围内最近的一层
			if (const TArray<FTCCellCoord>* Column = ColumnIndex.Find(FIntPoint(TargetX, TargetY)))
			{
				float BestDelta = TNumericLimits<float>::Max();
				for (const FTCCellCoord& Candidate : *Column)
				{
					const FTCGridCellData* CandidateCell = Cells.Find(Candidate);
					if (!CandidateCell)
					{
						continue;
					}

					const float Delta = FMath::Abs(CandidateCell->FloorZ - From->FloorZ);
					if (Delta <= TCGridConstants::MaxClimbCm && Delta < BestDelta)
					{
						BestDelta = Delta;
						TargetCell = CandidateCell;
					}
				}

				if (TargetCell)
				{
					ClimbBonus = BestDelta > TCGridConstants::MaxStepUpCm ? TCGridConstants::StepCostClimbBonus : 0;
				}
			}
		}

		if (!TargetCell)
		{
			// 显式 GridLink（楼梯/梯子/跳跃）
			if (const TSet<FTCCellCoord>* Linked = GridLinks.Find(Coord))
			{
				for (const FTCCellCoord& LinkedCoord : *Linked)
				{
					if (LinkedCoord.X == TargetX && LinkedCoord.Y == TargetY)
					{
						TargetCell = GetCell(LinkedCoord);
						ClimbBonus = TCGridConstants::StepCostClimbBonus;
						break;
					}
				}
			}
		}

		if (!TargetCell)
		{
			continue;
		}

		FTCGridNeighbor Neighbor;
		Neighbor.Coord = TargetCell->Coord;
		// 困难地形：进入该格消耗双倍移动力（5e）。这里只翻倍"进入"的基础步距，
		// 爬坡附加代价按原值叠加——否则爬一层泥坡会被罚两次。
		const int32 BaseStepCost = bDiagonal ? TCGridConstants::StepCostDiagonal : TCGridConstants::StepCostOrthogonal;
		Neighbor.CostUnits = TargetCell->bDifficultTerrain
			? BaseStepCost * TCGridConstants::DifficultTerrainCostMultiplier
			: BaseStepCost;
		Neighbor.ClimbBonus = ClimbBonus;
		OutNeighbors.Add(Neighbor);
	}
}

FTCCellCoord UTCGridSubsystem::WorldToCell(const FVector& WorldPos) const
{
	const int32 X = FMath::FloorToInt(WorldPos.X / CellSizeCm);
	const int32 Y = FMath::FloorToInt(WorldPos.Y / CellSizeCm);

	const TArray<FTCCellCoord>* Column = ColumnIndex.Find(FIntPoint(X, Y));
	if (!Column || Column->Num() == 0)
	{
		return FTCCellCoord::Invalid();
	}

	const FTCCellCoord* Best = nullptr;
	float BestDelta = TNumericLimits<float>::Max();
	for (const FTCCellCoord& Candidate : *Column)
	{
		const FTCGridCellData* Cell = Cells.Find(Candidate);
		if (!Cell)
		{
			continue;
		}

		const float Delta = FMath::Abs(Cell->FloorZ - static_cast<float>(WorldPos.Z));
		if (Delta < BestDelta)
		{
			BestDelta = Delta;
			Best = &Candidate;
		}
	}

	return Best ? *Best : FTCCellCoord::Invalid();
}

FVector UTCGridSubsystem::CellToWorld(const FTCCellCoord& Cell) const
{
	if (const FTCGridCellData* Data = GetCell(Cell))
	{
		return Data->Center;
	}

	return FVector(
		(static_cast<float>(Cell.X) + 0.5f) * CellSizeCm,
		(static_cast<float>(Cell.Y) + 0.5f) * CellSizeCm,
		static_cast<float>(Cell.Layer) * TCGridConstants::LayerHeightCm);
}

FTCCellCoord UTCGridSubsystem::FindNearestWalkableCell(const FVector& FootWorldPos, int32 MaxRadius) const
{
	const FTCCellCoord StartCell = WorldToCell(FootWorldPos);
	if (!StartCell.IsValid())
	{
		return FTCCellCoord::Invalid();
	}

	for (int32 Radius = 0; Radius <= MaxRadius; ++Radius)
	{
		for (const TPair<FTCCellCoord, FTCGridCellData>& Pair : Cells)
		{
			if (ChebyshevDistance(Pair.Key, StartCell) != Radius)
			{
				continue;
			}

			if (Pair.Value.bWalkable && !ReservedCells.Contains(Pair.Key))
			{
				return Pair.Key;
			}
		}
	}

	return FTCCellCoord::Invalid();
}

void UTCGridSubsystem::RefreshDynamicObstacles(const FBox& Bounds)
{
	int32 Changed = 0;
	for (TPair<FTCCellCoord, FTCGridCellData>& Pair : Cells)
	{
		if (!Bounds.IsInsideOrOn(Pair.Value.Center))
		{
			continue;
		}

		const bool bBlocked = IsCellBlockedByObstacle(Pair.Value.Center);
		const bool bNewWalkable = !bBlocked;
		if (Pair.Value.bWalkable != bNewWalkable)
		{
			Pair.Value.bWalkable = bNewWalkable;
			++Changed;
		}
	}

	UE_LOG(LogTCGrid, Log, TEXT("[Grid] 动态障碍刷新：%d 个单元可通行性变化"), Changed);
}

bool UTCGridSubsystem::IsSnapSweepClear(const FTCSnapCandidate& Candidate, const FVector& TargetCenter) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(TCSnapSweep), false);
	// 关键：必须忽略角色自身胶囊。否则扫掠起点就在自己身上，每次都判定"撞墙"，
	// 结果全部退化为"足下临时格"，角色永远吸不到格心（历史 bug）。
	if (AActor* OwnerActor = Candidate.OwnerActor)
	{
		Params.AddIgnoredActor(OwnerActor);
	}

	FHitResult Hit;

	// 略微抬高起点/终点并收缩胶囊：避免贴地扫掠时与地板/坡面产生"接触命中"误判
	const FVector Start = Candidate.WorldLocation + FVector(0.f, 0.f, 2.f);
	const FVector End = TargetCenter + FVector(0.f, 0.f, 4.f);
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(
		FMath::Max(8.f, Candidate.CapsuleRadius - 4.f),
		FMath::Max(16.f, Candidate.CapsuleHalfHeight - 6.f));

	const bool bBlocked = World->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_WorldStatic, Shape, Params);
	return !bBlocked;
}

TMap<FTCEntityId, FTCGridSnapResult> UTCGridSubsystem::AllocateCombatSnapCells(const TArray<FTCSnapCandidate>& OrderedCandidates)
{
	TMap<FTCEntityId, FTCGridSnapResult> Results;

	for (const FTCSnapCandidate& Candidate : OrderedCandidates)
	{
		if (!Candidate.EntityId.IsValid())
		{
			continue;
		}

		FTCCellCoord StartCell = WorldToCell(FVector(Candidate.WorldLocation.X, Candidate.WorldLocation.Y, Candidate.FootZ));
		if (!StartCell.IsValid())
		{
			StartCell = FTCCellCoord(
				FMath::FloorToInt(Candidate.WorldLocation.X / CellSizeCm),
				FMath::FloorToInt(Candidate.WorldLocation.Y / CellSizeCm),
				FMath::RoundToInt(Candidate.FootZ / TCGridConstants::LayerHeightCm));
		}

		bool bAssigned = false;
		for (int32 Radius = 0; Radius <= SnapSearchMaxRadius && !bAssigned; ++Radius)
		{
			TArray<FTCCellCoord> Ring;
			for (const TPair<FTCCellCoord, FTCGridCellData>& Pair : Cells)
			{
				if (ChebyshevDistance(Pair.Key, StartCell) == Radius)
				{
					Ring.Add(Pair.Key);
				}
			}

			// 确定性排序：先按到实际坐标的距离，再按坐标字典序
			Ring.Sort([this, &Candidate](const FTCCellCoord& A, const FTCCellCoord& B)
			{
				const float DistA = FVector::DistSquared(CellToWorld(A), Candidate.WorldLocation);
				const float DistB = FVector::DistSquared(CellToWorld(B), Candidate.WorldLocation);
				if (!FMath::IsNearlyEqual(DistA, DistB, 1.0f))
				{
					return DistA < DistB;
				}
				if (A.X != B.X)
				{
					return A.X < B.X;
				}
				if (A.Y != B.Y)
				{
					return A.Y < B.Y;
				}
				return A.Layer < B.Layer;
			});

			for (const FTCCellCoord& CellCoord : Ring)
			{
				const FTCGridCellData& Cell = Cells[CellCoord];
				if (!Cell.bWalkable || ReservedCells.Contains(CellCoord))
				{
					continue;
				}

				if (Cell.OccupantId.IsValid() && !(Cell.OccupantId == Candidate.EntityId))
				{
					continue;
				}

				// 同层校验：禁止一楼吸到二楼
				if (FMath::Abs(Cell.FloorZ - Candidate.FootZ) > TCGridConstants::SnapMaxDeltaZCm)
				{
					continue;
				}

				const FVector TargetCenter = Cell.Center + FVector(0.f, 0.f, Candidate.CapsuleHalfHeight);
				if (!IsSnapSweepClear(Candidate, TargetCenter))
				{
					continue;
				}

				FTCGridSnapResult Result;
				Result.EntityId = Candidate.EntityId;
				Result.AssignedCell = CellCoord;
				Result.TargetWorldPos = Cell.Center;
				Result.bUsedFallback = false;
				Results.Add(Candidate.EntityId, Result);

				ReservedCells.Add(CellCoord);
				if (FTCGridCellData* MutableCell = FindMutableCell(CellCoord))
				{
					MutableCell->OccupantId = Candidate.EntityId;
				}

				bAssigned = true;
				break;
			}
		}

		if (!bAssigned)
		{
			// 极端兜底：足下生成临时单格，确保不崩不叠
			FTCGridCellData FallbackCell;
			FallbackCell.Coord = StartCell;
			FallbackCell.Center = FVector(Candidate.WorldLocation.X, Candidate.WorldLocation.Y, Candidate.FootZ);
			FallbackCell.FloorZ = Candidate.FootZ;
			FallbackCell.bWalkable = true;
			FallbackCell.OccupantId = Candidate.EntityId;

			if (!Cells.Contains(StartCell))
			{
				IndexCell(StartCell, FallbackCell);
			}
			else
			{
				FindMutableCell(StartCell)->OccupantId = Candidate.EntityId;
			}
			ReservedCells.Add(StartCell);

			FTCGridSnapResult Result;
			Result.EntityId = Candidate.EntityId;
			Result.AssignedCell = StartCell;
			Result.TargetWorldPos = FallbackCell.Center;
			Result.bUsedFallback = true;
			Results.Add(Candidate.EntityId, Result);

			UE_LOG(LogTCGrid, Warning, TEXT("[Grid] 实体 %s 无可用格，已生成足下兜底格 %s"),
				*Candidate.EntityId.ToString(), *StartCell.ToString());
		}
	}

	UE_LOG(LogTCGrid, Log, TEXT("[Grid] 吸格完成：%d/%d 个实体分配单元"), Results.Num(), OrderedCandidates.Num());
	return Results;
}

void UTCGridSubsystem::ReleaseCombatOccupancyForEncounter(const TArray<FTCEntityId>& Entities)
{
	for (TPair<FTCCellCoord, FTCGridCellData>& Pair : Cells)
	{
		if (Pair.Value.OccupantId.IsValid() && Entities.Contains(Pair.Value.OccupantId))
		{
			ReservedCells.Remove(Pair.Key);
			Pair.Value.OccupantId = FTCEntityId();
		}
	}
}

void UTCGridSubsystem::MoveOccupant(const FTCEntityId& EntityId, const FTCCellCoord& FromCell, const FTCCellCoord& ToCell)
{
	if (!EntityId.IsValid())
	{
		return;
	}

	if (FromCell.IsValid())
	{
		if (FTCGridCellData* OldCell = FindMutableCell(FromCell))
		{
			if (OldCell->OccupantId == EntityId)
			{
				OldCell->OccupantId = FTCEntityId();
				ReservedCells.Remove(FromCell);
			}
		}
	}

	for (TPair<FTCCellCoord, FTCGridCellData>& Pair : Cells)
	{
		if (Pair.Value.OccupantId == EntityId && !(Pair.Key == ToCell))
		{
			Pair.Value.OccupantId = FTCEntityId();
			ReservedCells.Remove(Pair.Key);
		}
	}

	if (ToCell.IsValid())
	{
		if (FTCGridCellData* NewCell = FindMutableCell(ToCell))
		{
			NewCell->OccupantId = EntityId;
			ReservedCells.Add(ToCell);
		}
	}
}

void UTCGridSubsystem::ClearOccupant(const FTCEntityId& EntityId)
{
	if (!EntityId.IsValid())
	{
		return;
	}

	for (TPair<FTCCellCoord, FTCGridCellData>& Pair : Cells)
	{
		if (Pair.Value.OccupantId == EntityId)
		{
			Pair.Value.OccupantId = FTCEntityId();
			ReservedCells.Remove(Pair.Key);
		}
	}
}

TArray<FTCReachableCellInfo> UTCGridSubsystem::QueryReachableCells(const FTCCellCoord& Origin, int32 MoveBudgetUnits, const FTCGridPathFilter& Filter) const
{
	if (!Pathfinder)
	{
		return TArray<FTCReachableCellInfo>();
	}

	return Pathfinder->QueryReachable(*this, Origin, MoveBudgetUnits, Filter);
}

FTCGridPathResult UTCGridSubsystem::FindPath(const FTCCellCoord& From, const FTCCellCoord& To, int32 MaxBudget, const FTCGridPathFilter& Filter) const
{
	if (!Pathfinder)
	{
		return FTCGridPathResult();
	}

	return Pathfinder->FindPath(*this, From, To, MaxBudget, Filter);
}

FTCVisionResult UTCGridSubsystem::QueryVisionAndCover(const FVector& Origin, const FVector& Target) const
{
	if (!VisionService)
	{
		FTCVisionResult Fallback;
		Fallback.bHasLineOfSight = true;
		return Fallback;
	}

	return VisionService->QueryVisionAndCover(Origin, Target);
}

FTCStealthVisionResult UTCGridSubsystem::QueryStealthDetection(const FVector& ObserverPos, const FVector& ObserverForward, const FVector& TargetPos) const
{
	if (!VisionService)
	{
		return FTCStealthVisionResult();
	}

	return VisionService->QueryStealthDetection(ObserverPos, ObserverForward, TargetPos);
}

TArray<FTCCellCoord> UTCGridSubsystem::QueryAoECells(const FTCCellCoord& Origin, const FTCCellCoord& Target, ETCAoEShape Shape, int32 RadiusCells) const
{
	TArray<FTCCellCoord> Result;

	if (!Target.IsValid() || RadiusCells < 0)
	{
		return Result;
	}

	const float OriginYaw = FMath::Atan2(
		static_cast<float>(Target.Y - Origin.Y),
		static_cast<float>(Target.X - Origin.X));

	for (const TPair<FTCCellCoord, FTCGridCellData>& Pair : Cells)
	{
		const FTCCellCoord& Coord = Pair.Key;

		// AoE 只作用于目标格所在的层：楼下的爆炸不会波及头顶高台上的格子
		if (Coord.Layer != Target.Layer)
		{
			continue;
		}

		const int32 Dx = Coord.X - Target.X;
		const int32 Dy = Coord.Y - Target.Y;
		const float DistanceCells = FMath::Sqrt(static_cast<float>(Dx * Dx + Dy * Dy));

		bool bInclude = false;
		switch (Shape)
		{
		case ETCAoEShape::Sphere:
			bInclude = DistanceCells <= RadiusCells + KINDA_SMALL_NUMBER;
			break;
		case ETCAoEShape::Cube:
			bInclude = FMath::Abs(Dx) <= RadiusCells && FMath::Abs(Dy) <= RadiusCells;
			break;
		case ETCAoEShape::Cone:
		{
			if (DistanceCells > RadiusCells + KINDA_SMALL_NUMBER || DistanceCells < KINDA_SMALL_NUMBER)
			{
				bInclude = DistanceCells < KINDA_SMALL_NUMBER;
				break;
			}
			const float CellYaw = FMath::Atan2(static_cast<float>(Coord.Y - Origin.Y), static_cast<float>(Coord.X - Origin.X));
			const float DeltaDeg = FMath::Abs(FMath::RadiansToDegrees(FMath::FindDeltaAngleRadians(OriginYaw, CellYaw)));
			bInclude = DeltaDeg <= 45.f;
			break;
		}
		case ETCAoEShape::Line:
		{
			// 以目标点为中心、沿 Origin->Target 方向的 1 格宽直线
			const float CellYaw = FMath::Atan2(static_cast<float>(Coord.Y - Origin.Y), static_cast<float>(Coord.X - Origin.X));
			const float DeltaDeg = FMath::Abs(FMath::RadiansToDegrees(FMath::FindDeltaAngleRadians(OriginYaw, CellYaw)));
			bInclude = DistanceCells <= RadiusCells + KINDA_SMALL_NUMBER && DeltaDeg <= 20.f;
			break;
		}
		default:
			bInclude = false;
			break;
		}

		if (bInclude)
		{
			Result.Add(Coord);
		}
	}

	return Result;
}
