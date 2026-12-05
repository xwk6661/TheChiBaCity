// Copyright TheChiBaCity. All Rights Reserved.

#include "TCCameraRigActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "GameFramework/SpringArmComponent.h"

ATCCameraRigActor::ATCCameraRigActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	bReplicates = false;

	PivotRoot = CreateDefaultSubobject<USceneComponent>(TEXT("PivotRoot"));
	SetRootComponent(PivotRoot);

	SpringArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("SpringArm"));
	SpringArm->SetupAttachment(PivotRoot);
	SpringArm->TargetArmLength = TargetArmLength;
	SpringArm->SetRelativeRotation(FRotator(DefaultPitchDeg, 0.f, 0.f));
	SpringArm->bDoCollisionTest = false;
	SpringArm->bUsePawnControlRotation = false;
	SpringArm->bInheritPitch = false;
	SpringArm->bInheritYaw = false;
	SpringArm->bInheritRoll = false;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("TopDownCamera"));
	Camera->SetupAttachment(SpringArm, USpringArmComponent::SocketName);
	Camera->bUsePawnControlRotation = false;
}

void ATCCameraRigActor::AddPanInput(float ForwardAxis, float RightAxis)
{
	PendingForward += ForwardAxis;
	PendingRight += RightAxis;
}

void ATCCameraRigActor::AdjustZoom(float DeltaWheel)
{
	if (FMath::IsNearlyZero(DeltaWheel))
	{
		return;
	}
	TargetArmLength = FMath::Clamp(TargetArmLength - DeltaWheel * 120.f, MinZoomCm, MaxZoomCm);
}

void ATCCameraRigActor::AddYawRotation(float DeltaYawDegrees)
{
	TargetYawDeg += DeltaYawDegrees;
}

void ATCCameraRigActor::FocusOnLocation(const FVector& WorldLocation, bool bInstant)
{
	TargetFocusLocation.X = FMath::Clamp(WorldLocation.X, PlayablePanBounds.Min.X, PlayablePanBounds.Max.X);
	TargetFocusLocation.Y = FMath::Clamp(WorldLocation.Y, PlayablePanBounds.Min.Y, PlayablePanBounds.Max.Y);
	TargetFocusLocation.Z = WorldLocation.Z;

	if (bInstant)
	{
		SetActorLocation(TargetFocusLocation);
	}
}

void ATCCameraRigActor::SetFollowTarget(AActor* Target, bool bInstant)
{
	FollowTarget = Target;
	bFollowEnabled = (Target != nullptr);
	if (Target && bInstant)
	{
		FocusOnLocation(Target->GetActorLocation(), true);
	}
}

void ATCCameraRigActor::ClearFollowTarget()
{
	bFollowEnabled = false;
	FollowTarget = nullptr;
}

void ATCCameraRigActor::AddShake(float AmplitudeCm, float DurationSeconds)
{
	if (AmplitudeCm <= 0.f || DurationSeconds <= 0.f)
	{
		return;
	}
	ShakeAmplitude = FMath::Max(ShakeAmplitude, AmplitudeCm);
	ShakeDuration = FMath::Max(ShakeDuration, DurationSeconds);
	ShakeRemaining = FMath::Max(ShakeRemaining, DurationSeconds);
}

void ATCCameraRigActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const bool bPanning = !FMath::IsNearlyZero(PendingForward) || !FMath::IsNearlyZero(PendingRight);

	// 跟随时：镜头贴着目标走；但只要玩家自己推了方向，立刻脱钩交还控制权
	if (bFollowEnabled && FollowTarget.IsValid())
	{
		if (bPanning)
		{
			ClearFollowTarget();
		}
		else
		{
			const FVector FollowLoc = FollowTarget->GetActorLocation();
			TargetFocusLocation.X = FMath::Clamp(FollowLoc.X, PlayablePanBounds.Min.X, PlayablePanBounds.Max.X);
			TargetFocusLocation.Y = FMath::Clamp(FollowLoc.Y, PlayablePanBounds.Min.Y, PlayablePanBounds.Max.Y);
			TargetFocusLocation.Z = FollowLoc.Z;
		}
	}

	if (bPanning)
	{
		const FRotator YawRot(0.f, TargetYawDeg, 0.f);
		const FVector Forward = FRotationMatrix(YawRot).GetUnitAxis(EAxis::X);
		const FVector Right = FRotationMatrix(YawRot).GetUnitAxis(EAxis::Y);
		FVector PanDelta = (Forward * PendingForward + Right * PendingRight);
		if (!PanDelta.IsNearlyZero())
		{
			PanDelta = PanDelta.GetSafeNormal() * PanSpeedCmPerSec * DeltaTime;
			TargetFocusLocation.X = FMath::Clamp(TargetFocusLocation.X + PanDelta.X, PlayablePanBounds.Min.X, PlayablePanBounds.Max.X);
			TargetFocusLocation.Y = FMath::Clamp(TargetFocusLocation.Y + PanDelta.Y, PlayablePanBounds.Min.Y, PlayablePanBounds.Max.Y);
		}
		PendingForward = 0.f;
		PendingRight = 0.f;
	}

	const FVector CurrentLoc = GetActorLocation();
	const FVector SmoothedLoc = FMath::VInterpTo(CurrentLoc, TargetFocusLocation, DeltaTime, 12.f);
	SetActorLocation(SmoothedLoc);

	if (SpringArm)
	{
		SpringArm->TargetArmLength = FMath::FInterpTo(SpringArm->TargetArmLength, TargetArmLength, DeltaTime, 12.f);
		const FRotator DesiredRot(DefaultPitchDeg, TargetYawDeg, 0.f);
		const FRotator SmoothedRot = FMath::RInterpTo(SpringArm->GetRelativeRotation(), DesiredRot, DeltaTime, 14.f);
		SpringArm->SetRelativeRotation(SmoothedRot);
	}

	// 命中震屏：衰减噪声，作用在相机本体的局部偏移上，不影响 Pivot 与跟随目标
	if (Camera)
	{
		if (ShakeRemaining > 0.f)
		{
			ShakeRemaining = FMath::Max(0.f, ShakeRemaining - DeltaTime);
			ShakeTime += DeltaTime;
			const float Falloff = ShakeRemaining / FMath::Max(ShakeDuration, KINDA_SMALL_NUMBER);
			const float Amp = ShakeAmplitude * Falloff * Falloff;
			Camera->SetRelativeLocation(FVector(
				FMath::Sin(ShakeTime * 92.f) * Amp,
				FMath::Sin(ShakeTime * 113.f + 1.3f) * Amp,
				FMath::Sin(ShakeTime * 71.f + 2.1f) * Amp * 0.55f));

			if (ShakeRemaining <= 0.f)
			{
				Camera->SetRelativeLocation(FVector::ZeroVector);
				ShakeAmplitude = 0.f;
				ShakeDuration = 0.f;
			}
		}
	}
}
