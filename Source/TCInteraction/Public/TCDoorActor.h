// Copyright TheChiBaCity. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "TCInteractableActor.h"
#include "TCDoorActor.generated.h"

UCLASS()
class TCINTERACTION_API ATCDoorActor : public ATCInteractableActor
{
	GENERATED_BODY()

public:
	ATCDoorActor();

	virtual bool Server_ExecuteAffordance(const FTCEntityId& InteractorId, FName VerbId) override;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintPure, Category = "TC|Door")
	bool IsOpen() const { return bIsOpen; }

	void ResetDoorState(bool bInLocked, bool bInOpen);

protected:
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_SetOpen(bool bOpen);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Door")
	float OpenAngleDegrees = 90.f;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "TC|Door")
	bool bIsOpen = false;

	FRotator ClosedRotation = FRotator::ZeroRotator;
};
