// Copyright TheChiBaCity. All Rights Reserved.

#include "TCExplorationMovementComponent.h"
#include "TCLog.h"
#include "DrawDebugHelpers.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "Engine/World.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"

UTCExplorationMovementComponent::UTCExplorationMovementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

void UTCExplorationMovementComponent::RequestMoveToLocation(const FVector& InDestination)
{
	Destination = InDestination;
	bHasDestination = true;
	FollowLeader.Reset();
	FollowSlotIndex = INDEX_NONE;
	RecomputePath(Destination);
}

void UTCExplorationMovementComponent::StopMoving()
{
	bHasDestination = false;
	PathPoints.Reset();
	PathIndex = 0;

	if (AActor* Owner = GetOwner())
	{
		if (ACharacter* Character = Cast<ACharacter>(Owner))
		{
			if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
			{
				Movement->StopMovementImmediately();
			}
		}
	}
}

void UTCExplorationMovementComponent::SetFollowTarget(AActor* Leader, int32 SlotIndex)
{
	FollowLeader = Leader;
	FollowSlotIndex = SlotIndex;
	bHasDestination = Leader != nullptr;
	RepathTimer = 0.f;

	if (Leader)
	{
		RecomputeFollowPath();
	}
}

void UTCExplorationMovementComponent::ClearFollowTarget()
{
	FollowLeader.Reset();
	FollowSlotIndex = INDEX_NONE;
	StopMoving();
}

void UTCExplorationMovementComponent::RecomputePath(const FVector& Target)
{
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World)
	{
		return;
	}

	UNavigationSystemV1* NavSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!NavSystem)
	{
		return;
	}

	FNavLocation StartNav;
	FNavLocation GoalNav;
	const FVector StartQuery = Owner->GetActorLocation();
	const FVector StartPoint = NavSystem->ProjectPointToNavigation(StartQuery, StartNav, FVector(120.f, 120.f, 240.f))
		? StartNav.Location
		: StartQuery;
	const FVector GoalPoint = NavSystem->ProjectPointToNavigation(Target, GoalNav, FVector(280.f, 280.f, 260.f))
		? GoalNav.Location
		: Target;

	UNavigationPath* NavPath = NavSystem->FindPathToLocationSynchronously(World, StartPoint, GoalPoint, Owner);
	if (!NavPath || !NavPath->IsValid() || NavPath->PathPoints.Num() < 2)
	{
		UE_LOG(LogTCInteraction, Verbose, TEXT("[Explore] %s 寻路失败 -> %s"), *GetNameSafe(Owner), *Target.ToString());
		PathPoints.Reset();
		PathIndex = 0;
		return;
	}

	PathPoints = NavPath->PathPoints;
	PathIndex = 1;

	// 玩家点击地面时绘制短暂的绿色目标圈与路径线提示，提升“点击寻路”反馈感
	if (!FollowLeader.IsValid()
		&& !IsRunningDedicatedServer()
		&& FApp::CanEverRender()
		&& !FParse::Param(FCommandLine::Get(), TEXT("nullrhi"))
		&& !FParse::Param(FCommandLine::Get(), TEXT("TCVisualProbes")))
	{
		const FVector EndPt = PathPoints.Last() + FVector(0.f, 0.f, 5.f);
		DrawDebugCircle(World, EndPt, 38.f, 24, FColor(70, 230, 120), false, 1.1f, 0, 2.5f, FVector(1, 0, 0), FVector(0, 1, 0), false);
		for (int32 i = 1; i < PathPoints.Num(); ++i)
		{
			DrawDebugLine(World, PathPoints[i - 1] + FVector(0.f, 0.f, 6.f), PathPoints[i] + FVector(0.f, 0.f, 6.f),
				FColor(70, 220, 130), false, 1.1f, 0, 2.0f);
		}
	}
}

void UTCExplorationMovementComponent::RecomputeFollowPath()
{
	AActor* Owner = GetOwner();
	AActor* Leader = FollowLeader.Get();
	if (!Owner || !Leader)
	{
		return;
	}

	// 扇形槽位：领队后方 180~260cm，相邻槽位间距 >= 165cm
	const float AngleDeg = (FollowSlotIndex % 2 == 0)
		? (-35.f - 35.f * (FollowSlotIndex / 2))
		: (35.f + 35.f * (FollowSlotIndex / 2));

	const float Distance = FollowDistanceCm + 20.f * (FollowSlotIndex / 2);
	const FVector Backward = -Leader->GetActorForwardVector();
	const FVector SlotOffset = Backward.RotateAngleAxis(AngleDeg, FVector::UpVector) * Distance;
	const FVector SlotLocation = Leader->GetActorLocation() + SlotOffset;

	RecomputePath(SlotLocation);
}

void UTCExplorationMovementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	AActor* Owner = GetOwner();
	if (!Owner || !bHasDestination)
	{
		return;
	}

	// 跟随时若已接近领队，则保持静止；领队走远后再重算
	if (FollowLeader.IsValid())
	{
		if (FVector::Dist2D(Owner->GetActorLocation(), FollowLeader->GetActorLocation()) <= FollowDistanceCm + 45.f)
		{
			PathPoints.Reset();
			PathIndex = 0;
			return;
		}
		RepathTimer += DeltaTime;
		if (RepathTimer >= RepathInterval)
		{
			RepathTimer = 0.f;
			RecomputeFollowPath();
		}
	}

	if (!PathPoints.IsValidIndex(PathIndex))
	{
		bHasDestination = FollowLeader.IsValid();
		return;
	}

	const FVector CurrentLocation = Owner->GetActorLocation();
	const FVector TargetPoint = PathPoints[PathIndex];
	const FVector ToTarget = TargetPoint - CurrentLocation;

	if (static_cast<float>(ToTarget.Size2D()) <= AcceptanceRadius)
	{
		++PathIndex;
		if (!PathPoints.IsValidIndex(PathIndex))
		{
			bHasDestination = FollowLeader.IsValid();
		}
		return;
	}

	const FVector Direction = ToTarget.GetSafeNormal2D();
	if (ACharacter* Character = Cast<ACharacter>(Owner))
	{
		Character->AddMovementInput(Direction, 1.f);
	}
}
