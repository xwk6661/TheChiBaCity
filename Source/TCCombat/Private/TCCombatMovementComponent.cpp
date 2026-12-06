// Copyright TheChiBaCity. All Rights Reserved.

#include "TCCombatMovementComponent.h"
#include "TCLog.h"
#include "TCGridSubsystem.h"
#include "TCTurnManagerSubsystem.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCInterfaces.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

UTCCombatMovementComponent::UTCCombatMovementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void UTCCombatMovementComponent::SettleAt(const FVector& ExactLocation)
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	// 精确落位：不做扫掠，避免最后一帧被墙体/地板推挤产生残差
	Owner->SetActorLocation(ExactLocation, false, nullptr, ETeleportType::TeleportPhysics);

	if (ACharacter* Character = Cast<ACharacter>(Owner))
	{
		if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
		{
			Movement->Velocity = FVector::ZeroVector;
			// 归位期间被 DisableMovement 关掉，必须显式恢复，否则角色无法再移动/重力失效
			if (Movement->MovementMode == MOVE_None)
			{
				Movement->SetMovementMode(MOVE_Walking);
			}
			// 贴合地面：让胶囊重新校正一次离地高度，消除半高换算误差
			Movement->FindFloor(Owner->GetActorLocation(), Movement->CurrentFloor, false);
		}
	}
}

void UTCCombatMovementComponent::StartPathMove(const TArray<FTCCellCoord>& InPath, const TArray<FTCCellCoord>& InOpportunityCells, const TArray<FVector>& InWaypoints, float InSpeedCmPerSec)
{
	if (InWaypoints.Num() == 0)
	{
		return;
	}

	// 归位还没结束时被要求移动：先精确落位，避免"边走边插值"互相撕扯
	if (bSnapping)
	{
		FinishSnapImmediately();
	}

	PathCells = InPath;
	OpportunityCells = InOpportunityCells;
	Waypoints = InWaypoints;
	WaypointIndex = 0;
	SpeedCmPerSec = FMath::Max(10.f, InSpeedCmPerSec);
	FinalDestination = Waypoints.Last();
	bIsMoving = true;
	bAwaitingReaction = false;
	bSnapping = false;
	OnMoveAnimStateChanged.Broadcast(true);

	if (AActor* Owner = GetOwner())
	{
		if (ACharacter* Character = Cast<ACharacter>(Owner))
		{
			if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
			{
				Movement->StopMovementImmediately();
				// 关掉角色移动组件，避免重力/加速度与逐格位移互搏（位移由本组件全权驱动）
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

	SnapTarget = TargetWorldPos;
	FinalDestination = TargetWorldPos;
	OnMoveAnimStateChanged.Broadcast(false);

	if (DurationSeconds <= KINDA_SMALL_NUMBER)
	{
		bSnapping = false;
		SettleAt(TargetWorldPos);
		OnPathFinished.Broadcast(true);
		return;
	}

	if (ACharacter* Character = Cast<ACharacter>(Owner))
	{
		if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
		{
			// 归位期间同样要停掉重力/加速度，否则胶囊会被地板顶起、X/Y 被速度带偏
			Movement->StopMovementImmediately();
			Movement->DisableMovement();
		}
	}

	SnapStart = Owner->GetActorLocation();
	SnapElapsed = 0.f;
	SnapDuration = DurationSeconds;
	bIsMoving = false;
	bAwaitingReaction = false;
	bSnapping = true;
	OnMoveAnimStateChanged.Broadcast(false);
}

void UTCCombatMovementComponent::FinishSnapImmediately()
{
	if (!bSnapping)
	{
		return;
	}

	bSnapping = false;
	SettleAt(SnapTarget);
	OnMoveAnimStateChanged.Broadcast(false);
	OnPathFinished.Broadcast(true);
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
	OnMoveAnimStateChanged.Broadcast(false);

	if (AActor* Owner = GetOwner())
	{
		if (ACharacter* Character = Cast<ACharacter>(Owner))
		{
			if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
			{
				Movement->Velocity = FVector::ZeroVector;
				if (Movement->MovementMode == MOVE_None)
				{
					Movement->SetMovementMode(MOVE_Walking);
				}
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

	// 注意：这里**不能**再调 AdvanceWaypoint()——它内部会 ++WaypointIndex，
	// 续走时会跳过一个格子（旧实现在多格移动里表现为"卡一下然后瞬移"）。
	if (WaypointIndex >= Waypoints.Num())
	{
		FinishPath(true);
		return;
	}

	bIsMoving = true;
	OnMoveAnimStateChanged.Broadcast(true);
}

void UTCCombatMovementComponent::FinishPath(bool bCompleted)
{
	bIsMoving = false;
	bAwaitingReaction = false;
	OnMoveAnimStateChanged.Broadcast(false);

	// 最终落位到路径终点：消除"提前 2cm 进入下一段"累积的漂移，保证落在格心
	SettleAt(FinalDestination);

	OnPathFinished.Broadcast(bCompleted);
}

void UTCCombatMovementComponent::AdvanceWaypoint()
{
	++WaypointIndex;

	// 先判"刚进入的格"是否为脱离威胁格（含移动的最后一步）。
	// 旧实现把这一步放在 `WaypointIndex >= Waypoints.Num()` 之后，导致只走一格的移动
	// 直接 FinishPath、永远不触发借机攻击（表现为"当着敌人的面跑开也没事"）。
	if (OpportunityCells.Num() > 0 && PathCells.IsValidIndex(WaypointIndex))
	{
		const FTCCellCoord EnteredCell = PathCells[WaypointIndex];
		if (OpportunityCells.Contains(EnteredCell))
		{
			// 离开威胁格：挂起移动，等待反应窗口结算
			bIsMoving = false;
			bAwaitingReaction = true;
			OnMoveAnimStateChanged.Broadcast(false);
			PendingReactionCell = EnteredCell;
			ReactionTimer = ReactionWindowSeconds;
			OnReactionWindow.Broadcast(true, EnteredCell);
			UE_LOG(LogTCCombat, Log, TEXT("[CombatMove] %s 在 %s 触发借机攻击断点"),
				*GetNameSafe(GetOwner()), *EnteredCell.ToString());
			return;
		}
	}

	if (WaypointIndex >= Waypoints.Num())
	{
		FinishPath(true);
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

	// ---- 归位插值（SmoothStep 缓入缓出，避免生硬的线性滑步） ----
	if (bSnapping)
	{
		SnapElapsed += DeltaTime;
		const float RawAlpha = FMath::Clamp(SnapElapsed / FMath::Max(SnapDuration, KINDA_SMALL_NUMBER), 0.f, 1.f);
		const float Alpha = FMath::SmoothStep(0.f, 1.f, RawAlpha);
		Owner->SetActorLocation(FMath::Lerp(SnapStart, SnapTarget, Alpha), false, nullptr, ETeleportType::None);

		if (RawAlpha >= 1.f)
		{
			bSnapping = false;
			SettleAt(SnapTarget);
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

		// 待机锚定：动画/碰撞抬升等造成的偏移在这里被缓慢抹平，避免越走越偏
		CorrectIdleDrift(DeltaTime);
		return;
	}

	const FVector Current = Owner->GetActorLocation();
	const FVector Target = Waypoints[WaypointIndex];
	const FVector ToTarget = Target - Current;
	const float Distance = static_cast<float>(ToTarget.Size());

	// 已抵达路点：精确吸附后推进（不留 2cm 残差）
	if (Distance <= ArrivalEpsilonCm)
	{
		SettleAt(Target);
		OnPathProgress.Broadcast(WaypointIndex, PathCells.IsValidIndex(WaypointIndex) ? PathCells[WaypointIndex] : FTCCellCoord::Invalid());
		AdvanceWaypoint();
		return;
	}

	const float StepDistance = FMath::Min(SpeedCmPerSec * DeltaTime, Distance);
	const FVector Direction = ToTarget / Distance;
	const bool bReachingWaypoint = (StepDistance >= Distance - KINDA_SMALL_NUMBER);

	Owner->SetActorLocation(bReachingWaypoint ? Target : Current + Direction * StepDistance, true, nullptr, ETeleportType::None);

	// 平滑转向：只转 Yaw，避免每段瞬移式甩头
	const FVector HorizontalDir(Direction.X, Direction.Y, 0.f);
	if (!HorizontalDir.IsNearlyZero())
	{
		const FRotator DesiredRot = HorizontalDir.Rotation();
		const FRotator Smoothed = FMath::RInterpConstantTo(Owner->GetActorRotation(), DesiredRot, DeltaTime, TurnRateDegPerSec);
		Owner->SetActorRotation(FRotator(0.f, Smoothed.Yaw, 0.f));

		if (ACharacter* Character = Cast<ACharacter>(Owner))
		{
			if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
			{
				// 供动画蓝图取速（角色实际位移由本组件驱动）
				Movement->Velocity = HorizontalDir.GetSafeNormal() * SpeedCmPerSec;
			}
		}
	}

	if (PathCells.IsValidIndex(WaypointIndex))
	{
		OnPathProgress.Broadcast(WaypointIndex, PathCells[WaypointIndex]);
	}

	if (bReachingWaypoint)
	{
		SettleAt(Target);
		AdvanceWaypoint();
	}
}

void UTCCombatMovementComponent::CorrectIdleDrift(float DeltaTime)
{
	UWorld* World = GetWorld();
	ACharacter* OwnerChar = Cast<ACharacter>(GetOwner());
	if (!World || !OwnerChar || IsBusy())
	{
		return;
	}

	const UTCTurnManagerSubsystem* TurnManager = World->GetSubsystem<UTCTurnManagerSubsystem>();
	const UTCGridSubsystem* Grid = World->GetSubsystem<UTCGridSubsystem>();
	if (!TurnManager || !TurnManager->IsInCombat() || !Grid)
	{
		return;
	}

	// 只有"活着且已注册"的战斗者才参与锚定（尸体与场景道具不动）
	const ITCCombatant* Combatant = Cast<ITCCombatant>(OwnerChar);
	if (!Combatant || !Combatant->IsCombatAlive() || !Combatant->GetEntityId().IsValid())
	{
		return;
	}

	const float HalfHeight = OwnerChar->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	const FTCCellCoord Cell = Grid->WorldToCell(OwnerChar->GetActorLocation() - FVector(0.f, 0.f, HalfHeight));
	if (!Cell.IsValid() || !Grid->GetCell(Cell))
	{
		return;
	}
	const FVector CellCenter = Grid->CellToWorld(Cell) + FVector(0.f, 0.f, HalfHeight);
	const float Drift = FVector::Dist2D(OwnerChar->GetActorLocation(), CellCenter);
	if (Drift <= AnchorToleranceCm)
	{
		return;
	}

	if (Drift > AnchorSnapCm)
	{
		OwnerChar->SetActorLocation(CellCenter, false, nullptr, ETeleportType::TeleportPhysics);
		UE_LOG(LogTCCombat, Warning, TEXT("[GridAnchor] %s 偏离格心 %.1fcm，已精确复位到 %s"),
			*Combatant->GetEntityId().ToString(), Drift, *Cell.ToString());
		return;
	}

	OwnerChar->SetActorLocation(
		FMath::VInterpTo(OwnerChar->GetActorLocation(), CellCenter, DeltaTime, 6.f),
		false, nullptr, ETeleportType::None);
}
