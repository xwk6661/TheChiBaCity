// Copyright TheChiBaCity. All Rights Reserved.
// 代码驱动的沿格移动（禁用 Root Motion）：逐格插值 + 借机攻击断点挂起/续走。

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TCCoreTypes.h"
#include "TCCombatMovementComponent.generated.h"

DECLARE_MULTICAST_DELEGATE_TwoParams(FTCOnCombatPathProgress, int32 /*ReachedIndex*/, FTCCellCoord /*Cell*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FTCOnCombatPathFinished, bool /*bCompleted*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FTCOnReactionWindow, bool /*bOpened*/, FTCCellCoord /*ThreatCell*/);

UCLASS(ClassGroup = (TC), meta = (BlueprintSpawnableComponent))
class TCCOMBAT_API UTCCombatMovementComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTCCombatMovementComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** 沿格路径移动；OpportunityCells 为需要挂起反应窗口的格（离开威胁格） */
	void StartPathMove(const TArray<FTCCellCoord>& InPath, const TArray<FTCCellCoord>& InOpportunityCells, const TArray<FVector>& InWaypoints, float InSpeedCmPerSec);

	/** NavMesh -> Grid 的平滑归位（0.25~0.35s；无头模式可传 0 立即到位） */
	void StartSnapTo(const FVector& TargetWorldPos, float DurationSeconds);

	void StopMovement();

	bool IsMoving() const { return bIsMoving; }

	/** 反应窗口结算完成后继续剩余路径 */
	void ResumeAfterReactionWindow();

	/** 反应窗口挂起中 */
	bool IsAwaitingReaction() const { return bAwaitingReaction; }

	FTCOnCombatPathProgress OnPathProgress;
	FTCOnCombatPathFinished OnPathFinished;
	FTCOnReactionWindow OnReactionWindow;

	/** 借机攻击反应窗口时长（秒）；到期自动续走 */
	UPROPERTY(EditAnywhere, Category = "TC|Combat")
	float ReactionWindowSeconds = 0.35f;

private:
	void AdvanceWaypoint();

	UPROPERTY()
	TArray<FVector> Waypoints;

	UPROPERTY()
	TArray<FTCCellCoord> PathCells;

	UPROPERTY()
	TArray<FTCCellCoord> OpportunityCells;

	int32 WaypointIndex = 0;

	float SpeedCmPerSec = 300.f;

	bool bIsMoving = false;

	bool bAwaitingReaction = false;

	FTCCellCoord PendingReactionCell;

	float ReactionTimer = 0.f;

	// 归位插值
	bool bSnapping = false;
	FVector SnapStart = FVector::ZeroVector;
	FVector SnapTarget = FVector::ZeroVector;
	float SnapElapsed = 0.f;
	float SnapDuration = 0.f;
};
