// Copyright TheChiBaCity. All Rights Reserved.
// 独立俯视角 CRPG 摄像机底座（参考 BG3/DOS2：完全解耦角色朝向，支持 WASD 平移、滚轮缩放、中键/Q/R 旋转与镜头回中）。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TCCameraRigActor.generated.h"

class USceneComponent;
class USpringArmComponent;
class UCameraComponent;

UCLASS()
class TCINTERACTION_API ATCCameraRigActor : public AActor
{
	GENERATED_BODY()

public:
	ATCCameraRigActor();

	virtual void Tick(float DeltaTime) override;

	/** WASD/边缘平移输入（沿相机水平朝向） */
	void AddPanInput(float ForwardAxis, float RightAxis);

	/** 滚轮缩放视距 */
	void AdjustZoom(float DeltaWheel);

	/** 绕 Z 轴水平旋转镜头（绝不影响角色朝向） */
	void AddYawRotation(float DeltaYawDegrees);

	/** 平滑或立即聚焦到指定目标位置 */
	void FocusOnLocation(const FVector& WorldLocation, bool bInstant = false);

	/** 跟随目标（角色移动时镜头自然跟进）；玩家一旦手动平移即自动脱钩 */
	void SetFollowTarget(AActor* Target, bool bInstant = false);

	void ClearFollowTarget();

	bool IsFollowing() const { return bFollowEnabled && FollowTarget.IsValid(); }

	/** 命中冲击的镜头轻震（纯表现，不影响任何逻辑） */
	void AddShake(float AmplitudeCm, float DurationSeconds);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TC|Camera")
	TObjectPtr<USceneComponent> PivotRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TC|Camera")
	TObjectPtr<USpringArmComponent> SpringArm;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TC|Camera")
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Camera")
	float PanSpeedCmPerSec = 1450.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Camera")
	float MinZoomCm = 600.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Camera")
	float MaxZoomCm = 2400.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Camera")
	float DefaultPitchDeg = -55.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Camera")
	FBox2D PlayablePanBounds = FBox2D(FVector2D(-1700.f, -1500.f), FVector2D(1900.f, 1500.f));

private:
	FVector TargetFocusLocation = FVector::ZeroVector;
	float TargetArmLength = 1350.f;
	float TargetYawDeg = 0.f;
	float PendingForward = 0.f;
	float PendingRight = 0.f;

	/** 跟随目标（弱引用：目标被销毁时自动失效，不会拖住 GC） */
	TWeakObjectPtr<AActor> FollowTarget;
	bool bFollowEnabled = false;

	float ShakeAmplitude = 0.f;
	float ShakeDuration = 0.f;
	float ShakeRemaining = 0.f;
	float ShakeTime = 0.f;
};
