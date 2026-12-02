// Copyright TheChiBaCity. All Rights Reserved.

#include "TCExplorationMovementComponent.h"
#include "TCLog.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "Engine/World.h"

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

	UNavigationPath* NavPath = NavSystem->FindPathToLocationSynchronously(World, Owner->GetActorLocation(), Target, Owner);
	if (!NavPath || !NavPath->IsValid() || NavPath->PathPoints.Num() < 2)
	{
		UE_LOG(LogTCInteraction, Verbose, TEXT("[Explore] %s 寻路失败 -> %s"), *GetNameSafe(Owner), *Target.ToString());
		PathPoints.Reset();
		PathIndex = 0;
		return;
	}

	PathPoints = NavPath->PathPoints;
	PathIndex = 1;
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

	// 跟随时定期重算路径，避免领队走远后原地卡住
	if (FollowLeader.IsValid())
	{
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
