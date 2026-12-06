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

	virtual void Tick(float DeltaSeconds) override;

	/** 警戒阶梯（由 WorldLedger 权威持有，此处仅做表现缓存） */
	UPROPERTY(BlueprintReadOnly, Category = "TC|NPC")
	FGameplayTag AlertTag;

protected:
	/** 探索期：该半径内的己方角色会让守卫转身面向他（仅表现，不改遭遇规则） */
	UPROPERTY(EditAnywhere, Category = "TC|NPC")
	float WarnRadiusCm = 1400.f;

	/** 首次进入该半径时喝止一句 */
	UPROPERTY(EditAnywhere, Category = "TC|NPC")
	float WarnVoiceRadiusCm = 900.f;

	/** 潜行姿态的角色只有进入该半径才会引起守卫转身（否则潜行毫无意义） */
	UPROPERTY(EditAnywhere, Category = "TC|NPC")
	float CloseAwarenessCm = 300.f;

	bool bHasWarnedIntruder = false;
};
