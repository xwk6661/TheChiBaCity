// Copyright TheChiBaCity. All Rights Reserved.
// 回合制 GAS 承载：Mixed/Minimal 分级 + 回合状态外挂生命周期索引（docs/02 §4.2 / docs/03 §1.2）。

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "TCCoreTypes.h"
#include "TCAbilitySystemComponent.generated.h"

/** 回合状态登记条目：Spec 描述语义，Handle 指向真实 Infinite GE */
USTRUCT()
struct TCRPG_API FTCRegisteredTurnEffect
{
	GENERATED_BODY()

	UPROPERTY()
	FTCTurnEffectSpec Spec;

	UPROPERTY()
	FActiveGameplayEffectHandle Handle;
};

UCLASS()
class TCRPG_API UTCAbilitySystemComponent : public UAbilitySystemComponent
{
	GENERATED_BODY()

public:
	UTCAbilitySystemComponent();

	/** 玩家/小队角色：Mixed（支持动态切换控制权时完整同步） */
	void ConfigureForPartyMember();

	/** AI 敌人：Minimal */
	void ConfigureForAI();

	void RegisterTurnEffect(const FTCTurnEffectSpec& Spec, const FActiveGameplayEffectHandle& Handle);

	/** 在指定相位结算；到期条目由服务端移除 Infinite GE 并自动复制到客户端 */
	int32 TickTurnEffects(ETCTurnTickPhase Phase, const FTCEntityId& ActiveEntityId);

	/** 专注被打断：移除全部 bIsConcentration 的 Active GE */
	int32 RemoveAllConcentrationEffects();

	int32 GetActiveTurnEffectCount() const { return TurnEffects.Num(); }

	const TArray<FTCRegisteredTurnEffect>& GetTurnEffects() const { return TurnEffects; }

	/** 回合开始刷新行动/附赠/反应/移动预算 */
	void RefreshTurnResources(bool bIsSurprised);

	// ---- 技能熟练（由 DataTable/DataAsset 在生成时灌入）----
	UPROPERTY(BlueprintReadWrite, Category = "TC|Skills")
	TMap<FGameplayTag, int32> SkillRanks;

	UPROPERTY(BlueprintReadWrite, Category = "TC|Skills")
	TSet<FGameplayTag> SkillProficiencies;

	void SetSkillRank(FGameplayTag SkillTag, int32 Rank);

	int32 GetSkillRank(FGameplayTag SkillTag) const;

	bool IsProficient(FGameplayTag SkillTag) const;

	// ---- 回合制能力调度 ----
	/** 授予默认战斗能力（攻击）；M3 起由 DataTable 职业表驱动 */
	void GrantDefaultCombatAbilities();

	void SetPendingCombatTarget(const FTCEntityId& TargetId);

	FTCEntityId GetPendingCombatTarget() const { return PendingCombatTarget; }

	void ClearPendingCombatTarget() { PendingCombatTarget = FTCEntityId(); PendingCombatAbilityId = NAME_None; }

	void SetPendingCombatAbilityId(FName AbilityId) { PendingCombatAbilityId = AbilityId; }
	FName GetPendingCombatAbilityId() const { return PendingCombatAbilityId; }

private:
	FTCEntityId PendingCombatTarget;
	FName PendingCombatAbilityId;

	UPROPERTY()
	TArray<FTCRegisteredTurnEffect> TurnEffects;
};
