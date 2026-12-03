// Copyright TheChiBaCity. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "TCGameMode.generated.h"

UCLASS()
class THECHIBACITY_API ATCGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ATCGameMode();

	virtual void BeginPlay() override;

	virtual APawn* SpawnDefaultPawnFor_Implementation(AController* NewPlayer, AActor* StartSpot) override;

private:
	void SetupPartyFollow();
};
