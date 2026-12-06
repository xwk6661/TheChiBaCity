// Copyright TheChiBaCity. All Rights Reserved.
// 近战攻击能力：ServerOnly + 回合制无需预测回滚；伤害结算走 AttributeSet 唯一权威。

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "TCCoreTypes.h"
#include "TCGameplayAbility_Attack.generated.h"

UCLASS()
class TCRPG_API UTCGameplayAbility_Attack : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UTCGameplayAbility_Attack();

	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

	/** 武器伤害（M2 默认 1d8+3 挥砍，M3 由 UTCItemDataAsset 驱动） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TC|Attack")
	FTCDiceExpr DamageDice;

	/** 近战/远程触及格数（1 格 = 150cm = 5ft） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TC|Attack")
	int32 RangeCells = 1;

	/** 最近一次攻击是否命中（供调用方/日志读取） */
	UPROPERTY(BlueprintReadOnly, Category = "TC|Attack")
	bool bLastAttackHit = false;

	/**
	 * 攻击骰种子（确定性口径 docs/03 §5）：存档种子 + 攻击者 GUID + 动作上下文 + 目标 GUID。
	 * 公开为静态函数供回归直接校验"同轮两名攻击者对同一目标不会取到同一骰面"。
	 */
	static int64 ComputeAttackSeed(int64 SaveSeed, const FTCEntityId& AttackerId, const FTCEntityId& TargetId, FName AttackContext);
};
