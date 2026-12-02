// Copyright TheChiBaCity. All Rights Reserved.
// 小队角色：ASC 挂在 Character 上并设 Mixed，支持 Co-op 动态切换控制权。

#pragma once

#include "CoreMinimal.h"
#include "TCCharacterBase.h"
#include "TCPartyCharacter.generated.h"

UCLASS()
class TCINTERACTION_API ATCPartyCharacter : public ATCCharacterBase
{
	GENERATED_BODY()

public:
	ATCPartyCharacter();

	virtual void BeginPlay() override;

	/** 编队面板调整队友归属时调用（仅 Server） */
	UFUNCTION(BlueprintCallable, Category = "TC|Party")
	void AssignToPlayer(int32 NewPlayerIndex, APlayerController* NewOwnerController);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Party")
	int32 DefaultPlayerIndex = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Party")
	bool bIsPartyLeader = false;
};
