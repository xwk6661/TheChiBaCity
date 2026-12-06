// Copyright TheChiBaCity. All Rights Reserved.
// 150cm 稀疏多层网格：单元烘焙、互斥占格、防穿墙吸格、可达性、AoE 取格。

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TCCoreTypes.h"
#include "TCInterfaces.h"
#include "TCGridTypes.h"
#include "TCGridSubsystem.generated.h"

class ATCGridVolume;
class ATCDifficultTerrainZone;
class UTCGridPathfinder;
class UTCTacticalVisionService;

UCLASS()
class TCGRID_API UTCGridSubsystem : public UWorldSubsystem, public ITCGridQueryService
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	virtual void Deinitialize() override;

	// ---- 体积与烘焙 ----
	void RegisterVolume(ATCGridVolume* Volume);

	void UnregisterVolume(ATCGridVolume* Volume);

	void RebuildFromVolumes();

	void BuildCellsInBounds(const FBox& Bounds, float CellSizeCm);

	/**
	 * 困难地形标记区：区域在世界空间描述一块盒体，格子归属由烘焙后反查决定。
	 * 注册顺序无关——区先注册、格后烘焙，或格先烘焙、区后注册，都会重算一遍标记。
	 */
	void RegisterDifficultZone(ATCDifficultTerrainZone* Zone);

	void UnregisterDifficultZone(ATCDifficultTerrainZone* Zone);

	/** 按当前所有困难地形区重算单元的 bDifficultTerrain（不会翻转 bWalkable） */
	void ApplyDifficultTerrainZones();

	int32 GetDifficultCellCount() const;

	/**
	 * 网格审计导出（`-TCGridAudit` 时在烘焙末尾自动调用）：
	 * 每格一行 CSV（坐标/层/格面/可走/困难/占格/阻挡 Actor），供离线核对"场景摆放 ↔ 格子覆盖"。
	 */
	void DumpGridAudit() const;

	void ClearAllCells();

	int32 GetCellCount() const { return Cells.Num(); }

	/**
	 * 最近一次关卡烘焙产出的单元数（仅统计 BuildCellsInBounds 的产物，不含测试用例 AddCell 注入的格子）。
	 * 回归断言用这个数，避免与"共享 World 里其它套件临时加的格子"混算。
	 */
	int32 GetBakedCellCount() const { return BakedCellCount; }

	float GetCellSize() const { return CellSizeCm; }

	const FTCGridCellData* GetCell(const FTCCellCoord& Coord) const;

	/** 只读单元表（验收巡检与编辑器工具使用） */
	const TMap<FTCCellCoord, FTCGridCellData>& GetAllCells() const { return Cells; }

	void GetNeighbors(const FTCCellCoord& Coord, TArray<FTCGridNeighbor>& OutNeighbors) const;

	void SetCellWalkable(const FTCCellCoord& Coord, bool bWalkable);

	/** 直接登记单元（编辑器烘焙与无头用例共用） */
	void AddCell(const FTCCellCoord& Coord, const FVector& Center, float FloorZ, bool bWalkable, bool bDifficultTerrain = false);

	/** 楼梯/梯子/跳跃等显式格连接（双向） */
	void AddGridLink(const FTCCellCoord& A, const FTCCellCoord& B);

	bool HasGridLink(const FTCCellCoord& A, const FTCCellCoord& B) const;

	FTCCellCoord FindNearestWalkableCell(const FVector& FootWorldPos, int32 MaxRadius) const;

	/** 更新战斗格占用（单位移动时清理旧格、占领新格） */
	void MoveOccupant(const FTCEntityId& EntityId, const FTCCellCoord& FromCell, const FTCCellCoord& ToCell);

	/** 清理指定实体的格占用（死亡或退战时使用） */
	void ClearOccupant(const FTCEntityId& EntityId);

	// ---- ITCGridQueryService ----
	virtual FTCCellCoord WorldToCell(const FVector& WorldPos) const override;
	virtual FVector CellToWorld(const FTCCellCoord& Cell) const override;
	virtual void RefreshDynamicObstacles(const FBox& Bounds) override;
	virtual TMap<FTCEntityId, FTCGridSnapResult> AllocateCombatSnapCells(const TArray<FTCSnapCandidate>& OrderedCandidates) override;
	virtual void ReleaseCombatOccupancyForEncounter(const TArray<FTCEntityId>& Entities) override;
	virtual TArray<FTCReachableCellInfo> QueryReachableCells(const FTCCellCoord& Origin, int32 MoveBudgetUnits, const FTCGridPathFilter& Filter) const override;
	virtual FTCGridPathResult FindPath(const FTCCellCoord& From, const FTCCellCoord& To, int32 MaxBudget, const FTCGridPathFilter& Filter) const override;
	virtual FTCVisionResult QueryVisionAndCover(const FVector& Origin, const FVector& Target) const override;
	virtual FTCStealthVisionResult QueryStealthDetection(const FVector& ObserverPos, const FVector& ObserverForward, const FVector& TargetPos) const override;
	virtual TArray<FTCCellCoord> QueryAoECells(const FTCCellCoord& Origin, const FTCCellCoord& Target, ETCAoEShape Shape, int32 RadiusCells) const override;

private:
	FTCGridCellData* FindMutableCell(const FTCCellCoord& Coord);

	bool IsCellBlockedByObstacle(const FVector& FloorCenter) const;

	/** 胶囊体防穿墙扫掠：撞墙直接判非法 */
	bool IsSnapSweepClear(const FTCSnapCandidate& Candidate, const FVector& TargetCenter) const;

	void IndexCell(const FTCCellCoord& Coord, const FTCGridCellData& Data);

	UPROPERTY()
	TMap<FTCCellCoord, FTCGridCellData> Cells;

	/** 列索引：X/Y -> 该列所有层（派生缓存，不参与序列化） */
	TMap<FIntPoint, TArray<FTCCellCoord>> ColumnIndex;

	UPROPERTY()
	TSet<FTCCellCoord> ReservedCells;

	/** 显式格连接（楼梯/梯子/跳跃），双向（派生缓存） */
	TMap<FTCCellCoord, TSet<FTCCellCoord>> GridLinks;

	UPROPERTY()
	TArray<TObjectPtr<ATCGridVolume>> Volumes;

	UPROPERTY()
	TArray<TObjectPtr<ATCDifficultTerrainZone>> DifficultZones;

	/** 上一轮由困难地形区打上的格（重算时只回滚这些，避免抹掉 AddCell 显式指定的困难格） */
	TSet<FTCCellCoord> ZoneMarkedCells;

	UPROPERTY()
	TObjectPtr<UTCGridPathfinder> Pathfinder;

	UPROPERTY()
	TObjectPtr<UTCTacticalVisionService> VisionService;

	float CellSizeCm = TCGridConstants::CellSizeCm;

	/** 烘焙产物计数（ClearAllCells 归零，BuildCellsInBounds 累加） */
	int32 BakedCellCount = 0;
};
