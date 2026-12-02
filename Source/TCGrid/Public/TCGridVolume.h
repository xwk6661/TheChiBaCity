// Copyright TheChiBaCity. All Rights Reserved.
// 战斗网格体积：声明一块需要烘焙为 150cm 多层网格的空间（对齐 docs/04 §3.1 的 03_Volumes_And_Lighting 层）。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TCGridVolume.generated.h"

class UBoxComponent;

UCLASS()
class TCGRID_API ATCGridVolume : public AActor
{
	GENERATED_BODY()

public:
	ATCGridVolume();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TC|Grid")
	TObjectPtr<UBoxComponent> BoundsComponent;

	/** BeginPlay 时自动向 UTCGridSubsystem 注册并烘焙单元 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Grid")
	bool bAutoBuildOnBeginPlay = true;

	/** 单元边长覆盖（0 表示使用全局 150cm） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Grid")
	float CellSizeOverrideCm = 0.f;

	virtual void BeginPlay() override;

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(BlueprintPure, Category = "TC|Grid")
	FBox GetGridBounds() const;

	UFUNCTION(BlueprintPure, Category = "TC|Grid")
	float GetEffectiveCellSize() const;
};
