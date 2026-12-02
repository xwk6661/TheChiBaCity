// Copyright TheChiBaCity. All Rights Reserved.
// 探索期 NavMesh 连续移动 + 小队扇形槽位跟随（槽距 >= 165cm，避免进战扎堆同格）。

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TCExplorationMovementComponent.generated.h"

UCLASS(ClassGroup = (TC), meta = (BlueprintSpawnableComponent))
class TCINTERACTION_API UTCExplorationMovementComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTCExplorationMovementComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** 仅 Server：点地移动（NavMesh 同步寻路） */
	void RequestMoveToLocation(const FVector& InDestination);

	void StopMoving();

	/** 跟随领队（SlotIndex 决定扇形槽位） */
	void SetFollowTarget(AActor* Leader, int32 SlotIndex);

	void ClearFollowTarget();

	bool IsMoving() const { return bHasDestination; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Explore")
	float AcceptanceRadius = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Explore")
	float FollowDistanceCm = 220.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Explore")
	float RepathInterval = 0.5f;

private:
	void RecomputePath(const FVector& Target);

	void RecomputeFollowPath();

	TArray<FVector> PathPoints;

	int32 PathIndex = 0;

	bool bHasDestination = false;

	FVector Destination = FVector::ZeroVector;

	TWeakObjectPtr<AActor> FollowLeader;

	int32 FollowSlotIndex = INDEX_NONE;

	float RepathTimer = 0.f;
};
