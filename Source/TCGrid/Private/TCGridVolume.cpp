// Copyright TheChiBaCity. All Rights Reserved.

#include "TCGridVolume.h"
#include "TCGridSubsystem.h"
#include "TCLog.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"

ATCGridVolume::ATCGridVolume()
{
	PrimaryActorTick.bCanEverTick = false;

	BoundsComponent = CreateDefaultSubobject<UBoxComponent>(TEXT("Bounds"));
	BoundsComponent->SetupAttachment(RootComponent);
	BoundsComponent->SetBoxExtent(FVector(1500.f, 1500.f, 500.f));
	BoundsComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BoundsComponent->SetGenerateOverlapEvents(false);
}

void ATCGridVolume::BeginPlay()
{
	Super::BeginPlay();

	if (bAutoBuildOnBeginPlay)
	{
		if (UWorld* World = GetWorld())
		{
			if (UTCGridSubsystem* Grid = World->GetSubsystem<UTCGridSubsystem>())
			{
				Grid->RegisterVolume(this);
				UE_LOG(LogTCGrid, Log, TEXT("[Grid] 体积 %s 注册，边界 %s"), *GetName(), *GetGridBounds().ToString());
			}
		}
	}
}

void ATCGridVolume::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		if (UTCGridSubsystem* Grid = World->GetSubsystem<UTCGridSubsystem>())
		{
			Grid->UnregisterVolume(this);
		}
	}

	Super::EndPlay(EndPlayReason);
}

FBox ATCGridVolume::GetGridBounds() const
{
	if (!BoundsComponent)
	{
		return FBox(GetActorLocation() - FVector(500.f), GetActorLocation() + FVector(500.f));
	}

	return BoundsComponent->Bounds.GetBox();
}

float ATCGridVolume::GetEffectiveCellSize() const
{
	return CellSizeOverrideCm > 1.f ? CellSizeOverrideCm : TCGridConstants::CellSizeCm;
}
