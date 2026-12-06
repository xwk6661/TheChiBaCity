// Copyright TheChiBaCity. All Rights Reserved.

#include "TCDifficultTerrainZone.h"
#include "TCGridSubsystem.h"
#include "TCLog.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"

ATCDifficultTerrainZone::ATCDifficultTerrainZone()
{
	PrimaryActorTick.bCanEverTick = false;

	BoundsComponent = CreateDefaultSubobject<UBoxComponent>(TEXT("Bounds"));
	BoundsComponent->SetupAttachment(RootComponent);
	BoundsComponent->SetBoxExtent(FVector(225.f, 150.f, 100.f));
	// 纯语义标记：绝不参与碰撞与导航，否则会把地面烘成不可行走或挡住角色胶囊
	BoundsComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BoundsComponent->SetGenerateOverlapEvents(false);
	BoundsComponent->SetCanEverAffectNavigation(false);
}

void ATCDifficultTerrainZone::BeginPlay()
{
	Super::BeginPlay();

	if (!bMarkDifficult)
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		if (UTCGridSubsystem* Grid = World->GetSubsystem<UTCGridSubsystem>())
		{
			Grid->RegisterDifficultZone(this);
			UE_LOG(LogTCGrid, Log, TEXT("[Grid] 困难地形区 %s 注册，边界 %s"), *GetName(), *GetZoneBounds().ToString());
		}
	}
}

void ATCDifficultTerrainZone::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		if (UTCGridSubsystem* Grid = World->GetSubsystem<UTCGridSubsystem>())
		{
			Grid->UnregisterDifficultZone(this);
		}
	}

	Super::EndPlay(EndPlayReason);
}

FBox ATCDifficultTerrainZone::GetZoneBounds() const
{
	if (!BoundsComponent)
	{
		return FBox(GetActorLocation() - FVector(225.f, 150.f, 100.f), GetActorLocation() + FVector(225.f, 150.f, 100.f));
	}

	return BoundsComponent->Bounds.GetBox();
}

bool ATCDifficultTerrainZone::ContainsCellCenter(const FVector& CellCenter, float FloorZ) const
{
	const FBox Bounds = GetZoneBounds();

	// XY 取盒体范围；Z 用格面高度 + 容差，避免把同列的楼上/楼下格一起打标
	if (CellCenter.X < Bounds.Min.X || CellCenter.X > Bounds.Max.X
		|| CellCenter.Y < Bounds.Min.Y || CellCenter.Y > Bounds.Max.Y)
	{
		return false;
	}

	const float MinZ = Bounds.Min.Z - HeightToleranceCm;
	const float MaxZ = Bounds.Max.Z + HeightToleranceCm;
	return FloorZ >= MinZ && FloorZ <= MaxZ;
}
