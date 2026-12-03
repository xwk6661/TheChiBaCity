// Copyright TheChiBaCity. All Rights Reserved.
// Utility 战术 AI：找最近敌对目标、寻路贴近、提交提案（M5 再扩展追高地/找掩体/避借机）。

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TCCoreTypes.h"
#include "TCCombatAIComponent.generated.h"

UCLASS(ClassGroup = (TC), meta = (BlueprintSpawnableComponent))
class TCCOMBAT_API UTCCombatAIComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTCCombatAIComponent();

	/** 由 TurnManager 在 AI 回合开始时调用 */
	void BeginAITurn(const FTCEntityId& EntityId);

private:
	void ExecuteTurn();

	void FinishTurnWithBeat(const FTCEntityId& TargetEntityId, FName AttackAbilityId);

	FTCEntityId CurrentEntityId;

	FTimerHandle TurnTimer;
	FTimerHandle PostActionTimer;
};
