// Copyright TheChiBaCity. All Rights Reserved.
// 代码驱动的沿格移动（禁用 Root Motion）：逐格插值 + 借机攻击断点挂起/续走。
// 铁律：每一段都必须"走到点"，路径结束必须精确落在格心并恢复 MOVE_Walking。

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TCCoreTypes.h"
#include "TCCombatMovementComponent.generated.h"

DECLARE_MULTICAST_DELEGATE_TwoParams(FTCOnCombatPathProgress, int32 /*ReachedIndex*/, FTCCellCoord /*Cell*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FTCOnCombatPathFinished, bool /*bCompleted*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FTCOnReactionWindow, bool /*bOpened*/, FTCCellCoord /*ThreatCell*/);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTCOnCombatMoveAnimState, bool, bMoving);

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

	/** 立即结束归位并精确落到目标点（供移动/攻击抢先时调用） */
	void FinishSnapImmediately();

	void StopMovement();

	bool IsMoving() const { return bIsMoving; }

	/** 归位插值进行中 */
	bool IsSnapping() const { return bSnapping; }

	/** 正在走格或归位（外部判断"角色是否处于自动移动中"） */
	bool IsBusy() const { return bIsMoving || bSnapping || bAwaitingReaction; }

	/** 反应窗口结算完成后继续剩余路径 */
	void ResumeAfterReactionWindow();

	/** 反应窗口挂起中 */
	bool IsAwaitingReaction() const { return bAwaitingReaction; }

	FTCOnCombatPathProgress OnPathProgress;
	FTCOnCombatPathFinished OnPathFinished;
	FTCOnReactionWindow OnReactionWindow;

	/**
	 * 战斗沿格移动的动画状态（true=正在走格 / false=停走或借机挂起）。
	 * 角色侧用它播放/停止行走蒙太奇：本组件用 SetActorLocation 驱动位移，
	 * CharacterMovement 被 DisableMovement 后会失去 Walking 状态，ABP 自带的 locomotion 不会播。
	 */
	UPROPERTY(BlueprintAssignable, Category = "TC|Combat")
	FTCOnCombatMoveAnimState OnMoveAnimStateChanged;

	/** 借机攻击反应窗口时长（秒）；到期自动续走 */
	UPROPERTY(EditAnywhere, Category = "TC|Combat")
	float ReactionWindowSeconds = 0.35f;

	/** 沿格移动速度（cm/s） */
	UPROPERTY(EditAnywhere, Category = "TC|Combat")
	float MoveSpeedCmPerSec = 320.f;

	/** 转向角速度（度/秒），避免瞬移式甩头 */
	UPROPERTY(EditAnywhere, Category = "TC|Combat")
	float TurnRateDegPerSec = 540.f;

	/** 判定"已抵达路点"的距离阈值（cm） */
	UPROPERTY(EditAnywhere, Category = "TC|Combat")
	float ArrivalEpsilonCm = 0.5f;

private:
	void AdvanceWaypoint();

	void FinishPath(bool bCompleted);

	/** 精确落位并恢复行走模式（消除浮点残差与重力抬升误差） */
	void SettleAt(const FVector& ExactLocation);

	/**
	 * 战斗中的"格心锚定"：待机时若因动画/外力偏离所在格中心，缓慢拉回；
	 * 偏移过大（> AnchorSnapCm）直接精确落位。防止"人物实体与格子错位"越积越多。
	 */
	void CorrectIdleDrift(float DeltaTime);

	/** 允许的静止偏移（cm）：超过即开始拉回 */
	UPROPERTY(EditAnywhere, Category = "TC|Combat")
	float AnchorToleranceCm = 6.f;

	/** 偏移超过该值（cm）直接吸附回格心，不再插值 */
	UPROPERTY(EditAnywhere, Category = "TC|Combat")
	float AnchorSnapCm = 45.f;

	UPROPERTY()
	TArray<FVector> Waypoints;

	UPROPERTY()
	TArray<FTCCellCoord> PathCells;

	UPROPERTY()
	TArray<FTCCellCoord> OpportunityCells;

	int32 WaypointIndex = 0;

	float SpeedCmPerSec = 320.f;

	bool bIsMoving = false;

	bool bAwaitingReaction = false;

	FTCCellCoord PendingReactionCell;

	float ReactionTimer = 0.f;

	/** 路径终点（精确格心 + 胶囊半高），FinishPath 时用于最终落位 */
	FVector FinalDestination = FVector::ZeroVector;

	// 归位插值
	bool bSnapping = false;
	FVector SnapStart = FVector::ZeroVector;
	FVector SnapTarget = FVector::ZeroVector;
	float SnapElapsed = 0.f;
	float SnapDuration = 0.f;
};
