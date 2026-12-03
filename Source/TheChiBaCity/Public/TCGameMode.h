// Copyright TheChiBaCity. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "TCGameMode.generated.h"

class ATCPartyCharacter;

UCLASS()
class THECHIBACITY_API ATCGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ATCGameMode();

	virtual void BeginPlay() override;

	virtual APawn* SpawnDefaultPawnFor_Implementation(AController* NewPlayer, AActor* StartSpot) override;

	/** RestartPlayer 的兜底路径同样走静态接管，避免生成空 EntityId 占位角色 */
	virtual APawn* SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform) override;

private:
	void SetupPartyFollow();

	/** 按玩家序号查找关卡内可接管的静态小队角色（未被人操控且 EntityId 有效） */
	ATCPartyCharacter* FindTakeoverCandidate(int32 PlayerIndex) const;
};
