// Copyright TheChiBaCity. All Rights Reserved.
// 默认 GameMode：小队角色 + TC 玩家控制器；Standalone 即 1 人服务端（Listen Server 同构）。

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
};
