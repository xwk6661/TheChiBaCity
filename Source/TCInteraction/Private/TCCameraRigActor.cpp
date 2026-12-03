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

void ATCCameraRigActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!FMath::IsNearlyZero(PendingForward) || !FMath::IsNearlyZero(PendingRight))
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
}
