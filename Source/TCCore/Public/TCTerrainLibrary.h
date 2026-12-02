// Copyright TheChiBaCity. All Rights Reserved.
// 统一 Z 贴合工具（docs/04 §3.2 第 4 条）：禁止任何脚本/代码手填估算 Z 值。

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "TCTerrainLibrary.generated.h"

UCLASS()
class TCCORE_API UTCTerrainLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** 向下射线取地面 Z；失败返回 false 并保留原值 */
	UFUNCTION(BlueprintCallable, Category = "TC|Terrain", meta = (WorldContext = "WorldContextObject"))
	static bool TryGetGroundZ(const UObject* WorldContextObject, const FVector& Location, float& OutGroundZ);

	/** 可拾取物品/小道具：ImpactPoint.Z + 15cm */
	UFUNCTION(BlueprintCallable, Category = "TC|Terrain", meta = (WorldContext = "WorldContextObject"))
	static FVector SnapItemToGround(const UObject* WorldContextObject, const FVector& Location);

	/** 角色/NPC：ImpactPoint.Z + CapsuleHalfHeight + 2cm 余量 */
	UFUNCTION(BlueprintCallable, Category = "TC|Terrain", meta = (WorldContext = "WorldContextObject"))
	static FVector SnapCharacterToGround(const UObject* WorldContextObject, const FVector& Location, float CapsuleHalfHeight);

	/** 容器/油桶/门框等底部锚点：严格落在 ImpactPoint.Z */
	UFUNCTION(BlueprintCallable, Category = "TC|Terrain", meta = (WorldContext = "WorldContextObject"))
	static FVector SnapBaseToGround(const UObject* WorldContextObject, const FVector& Location);
};
