// Copyright TheChiBaCity. All Rights Reserved.

#include "TCTerrainLibrary.h"
#include "TCLog.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "CollisionQueryParams.h"

bool UTCTerrainLibrary::TryGetGroundZ(const UObject* WorldContextObject, const FVector& Location, float& OutGroundZ)
{
	// 失败哨兵：Python 绑定只回传 out 参数，需要一个可判定的值
	OutGroundZ = -1000000.f;
	UWorld* World = nullptr;
	if (WorldContextObject && GEngine)
	{
		World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull);
	}

	// 编辑器 Python 烘焙脚本无法把 World 当 Object 传入，允许传 None 并回退到编辑器世界
	if (!World && GEngine)
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType == EWorldType::Editor && Context.World())
			{
				World = Context.World();
				break;
			}
		}
	}

	if (!World)
	{
		return false;
	}

	const FVector Start = Location + FVector(0.f, 0.f, 2000.f);
	const FVector End = Location - FVector(0.f, 0.f, 2000.f);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(TCSnapToGround), false);
	FHitResult Hit;

	if (World->LineTraceSingleByChannel(Hit, Start, End, ECC_WorldStatic, Params))
	{
		OutGroundZ = static_cast<float>(Hit.ImpactPoint.Z);
		return true;
	}

	UE_LOG(LogTCCore, Warning, TEXT("[Terrain] Z 贴合射线未命中地面：%s"), *Location.ToString());
	return false;
}

FVector UTCTerrainLibrary::SnapItemToGround(const UObject* WorldContextObject, const FVector& Location)
{
	float GroundZ = static_cast<float>(Location.Z);
	if (!TryGetGroundZ(WorldContextObject, Location, GroundZ))
	{
		return Location;
	}

	return FVector(Location.X, Location.Y, GroundZ + 15.f);
}

FVector UTCTerrainLibrary::SnapCharacterToGround(const UObject* WorldContextObject, const FVector& Location, float CapsuleHalfHeight)
{
	float GroundZ = static_cast<float>(Location.Z);
	if (!TryGetGroundZ(WorldContextObject, Location, GroundZ))
	{
		return Location;
	}

	return FVector(Location.X, Location.Y, GroundZ + FMath::Max(0.f, CapsuleHalfHeight) + 2.f);
}

FVector UTCTerrainLibrary::SnapBaseToGround(const UObject* WorldContextObject, const FVector& Location)
{
	float GroundZ = static_cast<float>(Location.Z);
	if (!TryGetGroundZ(WorldContextObject, Location, GroundZ))
	{
		return Location;
	}

	return FVector(Location.X, Location.Y, GroundZ);
}
