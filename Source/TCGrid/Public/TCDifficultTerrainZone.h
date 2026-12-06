// Copyright TheChiBaCity. All Rights Reserved.
// 困难地形标记区：声明一块"泥泞/积水/碎石"地面，落在其中的战斗格按进入代价 ×2 处理。
//
// 为什么单独一个 Actor 而不是直接写死在烘焙脚里：
//   网格是运行时按体积+碰撞程序化烘焙的（ATCGridVolume::BeginPlay → BuildCellsInBounds），
//   格坐标在编辑器里并不存在，无法像普通道具那样"点选某个格子打标"。
//   所以约定：区域只描述世界空间的一块盒体，格子由 UTCGridSubsystem 在烘焙后反查归属。
//   好处是格子随地形重烘自动跟随，脚本里改盒体尺寸即可，不必维护格坐标清单。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TCDifficultTerrainZone.generated.h"

class UBoxComponent;

UCLASS()
class TCGRID_API ATCDifficultTerrainZone : public AActor
{
	GENERATED_BODY()

public:
	ATCDifficultTerrainZone();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TC|Grid")
	TObjectPtr<UBoxComponent> BoundsComponent;

	/** 为 true 时把范围内的格子标为困难地形；false 可用于临时关闭（例如烘关卡做对比） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Grid")
	bool bMarkDifficult = true;

	/** 只有格面高度落在此容差内才算命中（避免同一 X/Y 的上下层被一起打标） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Grid")
	float HeightToleranceCm = 40.f;

	virtual void BeginPlay() override;

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(BlueprintPure, Category = "TC|Grid")
	FBox GetZoneBounds() const;

	/** 世界点是否落在本区（XY 走盒体，Z 走 FloorZ 容差） */
	UFUNCTION(BlueprintPure, Category = "TC|Grid")
	bool ContainsCellCenter(const FVector& CellCenter, float FloorZ) const;
};
