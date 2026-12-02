// Copyright TheChiBaCity. All Rights Reserved.
// 150cm 稀疏多层网格内部数据类型（仅 TCGrid 私有语义，跨模块传输仍走 TCCore 契约）。

#pragma once

#include "CoreMinimal.h"
#include "TCCoreTypes.h"
#include "TCGridTypes.generated.h"

/** 战斗 3D 视线专用碰撞通道（Config/DefaultEngine.ini 已登记 TC_CombatLOS） */
#define ECC_TC_CombatLOS ECC_GameTraceChannel1

/** 交互检测专用追踪通道 */
#define ECC_TC_Interaction ECC_GameTraceChannel2

/** 单个网格单元 */
USTRUCT()
struct TCGRID_API FTCGridCellData
{
	GENERATED_BODY()

	UPROPERTY()
	FTCCellCoord Coord;

	UPROPERTY()
	FVector Center = FVector::ZeroVector;

	UPROPERTY()
	float FloorZ = 0.f;

	UPROPERTY()
	bool bWalkable = true;

	UPROPERTY()
	bool bDifficultTerrain = false;

	UPROPERTY()
	FTCEntityId OccupantId;
};

/** 邻接边（供寻路与借机攻击判定复用） */
USTRUCT()
struct TCGRID_API FTCGridNeighbor
{
	GENERATED_BODY()

	UPROPERTY()
	FTCCellCoord Coord;

	UPROPERTY()
	int32 CostUnits = TCGridConstants::StepCostOrthogonal;

	/** 由高差/GridLink 造成的爬坡附加代价 */
	UPROPERTY()
	int32 ClimbBonus = 0;
};

/** 格子表面采样高度（与 04 场景规范一致：胸口 90cm / 头部 150cm） */
namespace TCGridSamples
{
	static constexpr float ChestHeightCm = 90.f;
	static constexpr float HeadHeightCm = 150.f;
	static constexpr float ProbeLateralOffsetCm = 60.f;
	static constexpr float StealthConeHalfAngleDeg = 55.f;
	static constexpr float StealthMaxDistanceCm = 2400.f;
}
