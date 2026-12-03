// Copyright TheChiBaCity. All Rights Reserved.
// M2 玩家 Pawn 身份与潜行验收：静态小队角色接管、EntityId 有效、注册表可查、Crouch 生效。
// 背景：2026-12-03 实机 -game 出现"玩家 Pawn 的 EntityId 为空导致攻击/对话/遭遇全废"，
//      而当时 7 套回归全 PASS —— 本套件即为堵住该盲区而加。

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TCRegressionSuite.h"
#include "TCPlayerPawnSuite.generated.h"

UCLASS()
class TCAUTOMATION_API UTCPlayerPawnSuite : public UObject, public ITCRegressionSuite
{
	GENERATED_BODY()

public:
	virtual FString GetSuiteName() const override { return TEXT("VS_PlayerPawnIdentityAndStealth"); }
	virtual bool RunSuite(UWorld* World, FString& OutDetails) override;

private:
	/** 兜底身份形如 Party_P0（接管失败时的合成 ID），出现即视为回归失败 */
	static bool IsSyntheticPartyId(const FString& IdString);
};
