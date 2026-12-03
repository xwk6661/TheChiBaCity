// Copyright TheChiBaCity. All Rights Reserved.

#include "TCCombatMovementComponent.h"
#include "TCLog.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

UTCCombatMovementComponent::UTCCombatMovementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

void UTCCombatMovementComponent::StartPathMove(const TArray<FTCCellCoord>& InPath, const TArray<FTCCellCoord>& InOpportunityCells, const TArray<FVector>& InWaypoints, float InSpeedCmPerSec)
{
	if (InWaypoints.Num() == 0)
	{
		return;
	}

	PathCells = InPath;
	OpportunityCells = InOpportunityCells;
	Waypoints = InWaypoints;
	WaypointIndex = 0;
	SpeedCmPerSec = FMath::Max(10.f, InSpeedCmPerSec);
	bIsMoving = true;
	bAwaitingReaction = false;
	bSnapping = false;

	if (AActor* Owner = GetOwner())
	{
		if (ACharacter* Character = Cast<ACharacter>(Owner))
		{
			if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
			{
				Movement->StopMovementImmediately();
				Movement->DisableMovement();
			}
		}
	}

	UE_LOG(LogTCCombat, Verbose, TEXT("[CombatMove] %s 开始沿格移动，%d 段"), *GetNameSafe(GetOwner()), Waypoints.Num());
}

void UTCCombatMovementComponent::StartSnapTo(const FVector& TargetWorldPos, float DurationSeconds)
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	if (DurationSeconds <= KINDA_SMALL_NUMBER)
	{
		Owner->SetActorLocation(TargetWorldPos, false, nullptr, ETeleportType::TeleportPhysics);
		OnPathFinished.Broadcast(true);
		return;
	}

	SnapStart = Owner->GetActorLocation();
	SnapTarget = TargetWorldPos;
	SnapElapsed = 0.f;
	SnapDuration = DurationSeconds;
	bSnapping = true;
}

void UTCCombatMovementComponent::StopMovement()
{
	bIsMoving = false;
	bSnapping = false;
	bAwaitingReaction = false;
	Waypoints.Reset();
	PathCells.Reset();
	OpportunityCells.Reset();
	WaypointIndex = 0;

	if (AActor* Owner = GetOwner())
	{
		if (ACharacter* Character = Cast<ACharacter>(Owner))
		{
			if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
			{
				Movement->Velocity = FVector::ZeroVector;
				Movement->SetMovementMode(MOVE_Walking);
			}
		}
	}
}

void UTCCombatMovementComponent::ResumeAfterReactionWindow()
{
	if (!bAwaitingReaction)
	{
		return;
	}

	bAwaitingReaction = false;
	bIsMoving = true;
	AdvanceWaypoint();
}

void UTCCombatMovementComponent::AdvanceWaypoint()
{
	++WaypointIndex;
	if (WaypointIndex >= Waypoints.Num())
	{
		bIsMoving = false;
		if (AActor* Owner = GetOwner())
		{
			if (ACharacter* Character = Cast<ACharacter>(Owner))
			{
				if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
				{
					Movement->Velocity = FVector::ZeroVector;
					Movement->SetMovementMode(MOVE_Walking);
				}
			}
		}
		OnPathFinished.Broadcast(true);
		return;
	}

	if (OpportunityCells.Num() > 0 && PathCells.IsValidIndex(WaypointIndex))
	{
		const FTCCellCoord NextCell = PathCells[WaypointIndex];
		if (OpportunityCells.Contains(NextCell))
		{
			// 离开威胁格：挂起移动，等待反应窗口结算
			bIsMoving = false;
			bAwaitingReaction = true;
			PendingReactionCell = NextCell;
			ReactionTimer = ReactionWindowSeconds;
			OnReactionWindow.Broadcast(true, NextCell);
			UE_LOG(LogTCCombat, Verbose, TEXT("[CombatMove] %s 在 %s 触发借机攻击断点"),
				*GetNameSafe(GetOwner()), *NextCell.ToString());
			return;
		}
	}
}

void UTCCombatMovementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	if (bSnapping)
	{
		SnapElapsed += DeltaTime;
		const float Alpha = FMath::Clamp(SnapElapsed / FMath::Max(SnapDuration, KINDA_SMALL_NUMBER), 0.f, 1.f);
		const FVector NewLocation = FMath::Lerp(SnapStart, SnapTarget, Alpha);
		Owner->SetActorLocation(NewLocation, false, nullptr, ETeleportType::None);

		if (Alpha >= 1.f)
		{
			bSnapping = false;
			OnPathFinished.Broadcast(true);
		}
		return;
	}

	if (!bIsMoving || !Waypoints.IsValidIndex(WaypointIndex))
	{
		if (bAwaitingReaction)
		{
			ReactionTimer -= DeltaTime;
			if (ReactionTimer <= 0.f)
			{
				OnReactionWindow.Broadcast(false, PendingReactionCell);
				ResumeAfterReactionWindow();
			}
		}
		return;
	}

	const FVector Current = Owner->GetActorLocation();
	const FVector Target = Waypoints[WaypointIndex];
	const FVector ToTarget = Target - Current;
	const float Distance = static_cast<float>(ToTarget.Size());

	if (Distance <= 2.f)
	{
		AdvanceWaypoint();
		return;
	}

	const float StepDistance = FMath::Min(SpeedCmPerSec * DeltaTime, Distance);
	const FVector Direction = ToTarget / Distance;
	Owner->SetActorLocation(Current + Direction * StepDistance, true, nullptr, ETeleportType::None);

	const FVector HorizontalDir(Direction.X, Direction.Y, 0.f);
	if (!HorizontalDir.IsNearlyZero())
	{
		Owner->SetActorRotation(HorizontalDir.Rotation());
		if (ACharacter* Character = Cast<ACharacter>(Owner))
		{
			if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
			{
				Movement->Velocity = HorizontalDir.GetSafeNormal() * SpeedCmPerSec;
			}
		}
	}

	if (PathCells.IsValidIndex(WaypointIndex))
	{
		OnPathProgress.Broadcast(WaypointIndex, PathCells[WaypointIndex]);
	}

	if (StepDistance >= Distance - KINDA_SMALL_NUMBER)
	{
		AdvanceWaypoint();
	}
}
