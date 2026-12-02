// Copyright TheChiBaCity. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "TCCharacterBase.h"
#include "TCNPCCharacter.generated.h"

UCLASS()
class TCINTERACTION_API ATCNPCCharacter : public ATCCharacterBase
{
	GENERATED_BODY()

public:
	ATCNPCCharacter();

	virtual void BeginPlay() override;

	/** 警戒阶梯（由 WorldLedger 权威持有，此处仅做表现缓存） */
	UPROPERTY(BlueprintReadOnly, Category = "TC|NPC")
	FGameplayTag AlertTag;
};
