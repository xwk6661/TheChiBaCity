// Copyright TheChiBaCity. All Rights Reserved.

#include "TCTacticalVisionService.h"
#include "TCGridTypes.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"

void UTCTacticalVisionService::Initialize(UWorld* InWorld)
{
	CachedWorld = InWorld;
}

bool UTCTacticalVisionService::TraceCombatLOS(const FVector& From, const FVector& To) const
{
	UWorld* World = CachedWorld.Get();
	if (!World)
	{
		return true;
	}

	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TCCombatLOS), false);
	Params.bReturnPhysicalMaterial = false;

	const bool bBlocked = World->LineTraceSingleByChannel(Hit, From, To, ECC_TC_CombatLOS, Params);
	return !bBlocked;
}

FTCVisionResult UTCTacticalVisionService::QueryVisionAndCover(const FVector& Origin, const FVector& Target) const
{
	FTCVisionResult Result;
	Result.DistanceCm = static_cast<float>(FVector::Dist(Origin, Target));
	Result.bHighGroundBonus = (Origin.Z - Target.Z) >= TCGridConstants::HighGroundThresholdCm;

	const FVector Right = FVector::CrossProduct(FVector::UpVector, (Target - Origin).GetSafeNormal()).GetSafeNormal();
	const float SampleHeights[2] = { TCGridSamples::ChestHeightCm, TCGridSamples::HeadHeightCm };
	const float LateralOffsets[3] = { -TCGridSamples::ProbeLateralOffsetCm, 0.f, TCGridSamples::ProbeLateralOffsetCm };

	int32 BlockedCount = 0;
	int32 TotalSamples = 0;

	for (const float Height : SampleHeights)
	{
		const FVector TargetSample = Target + FVector(0.f, 0.f, Height);
		for (const float Lateral : LateralOffsets)
		{
			const FVector OriginSample = Origin + FVector(0.f, 0.f, Height) + Right * Lateral;
			++TotalSamples;
			if (!TraceCombatLOS(OriginSample, TargetSample))
			{
				++BlockedCount;
			}
		}
	}

	Result.bHasLineOfSight = BlockedCount < TotalSamples;

	if (BlockedCount == 0)
	{
		Result.Cover = ETCCoverLevel::None;
	}
	else if (BlockedCount <= 2)
	{
		Result.Cover = ETCCoverLevel::Half;
	}
	else if (BlockedCount <= 4)
	{
		Result.Cover = ETCCoverLevel::ThreeQuarters;
	}
	else
	{
		Result.Cover = ETCCoverLevel::Total;
	}

	return Result;
}

FTCStealthVisionResult UTCTacticalVisionService::QueryStealthDetection(const FVector& ObserverPos, const FVector& ObserverForward, const FVector& TargetPos) const
{
	FTCStealthVisionResult Result;

	const FVector ToTarget = TargetPos - ObserverPos;
	Result.DistanceCm = static_cast<float>(ToTarget.Size());

	if (Result.DistanceCm > TCGridSamples::StealthMaxDistanceCm)
	{
		return Result;
	}

	const FVector ToTarget2D = FVector(ToTarget.X, ToTarget.Y, 0.f).GetSafeNormal();
	const FVector Forward2D = FVector(ObserverForward.X, ObserverForward.Y, 0.f).GetSafeNormal();

	if (ToTarget2D.IsNearlyZero() || Forward2D.IsNearlyZero())
	{
		return Result;
	}

	const float CosAngle = FVector::DotProduct(Forward2D, ToTarget2D);
	const float AngleDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(CosAngle, -1.f, 1.f)));
	Result.bInsideCone = AngleDeg <= TCGridSamples::StealthConeHalfAngleDeg;

	const FVector ObserverEye = ObserverPos + FVector(0.f, 0.f, TCGridSamples::HeadHeightCm);
	const FVector TargetChest = TargetPos + FVector(0.f, 0.f, TCGridSamples::ChestHeightCm);
	Result.bOccluded = !TraceCombatLOS(ObserverEye, TargetChest);

	Result.bDetected = Result.bInsideCone && !Result.bOccluded;
	return Result;
}
