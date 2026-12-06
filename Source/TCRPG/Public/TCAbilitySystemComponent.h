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

	/**
	 * 专注被打断/主动结束：移除本 ASC 上全部 bIsConcentration 的 Active GE，
	 * 并以本实体为来源，清掉挂在其他 ASC 上的专注效果（如祝福术登记在每个队友 ASC 上）。
	 */
	int32 RemoveAllConcentrationEffects();

	/** 移除由指定来源施加在本 ASC 上的专注效果 */
	int32 RemoveConcentrationEffectsFrom(const FTCEntityId& InSourceId);

	/** 清空本 ASC 登记的全部回合状态（专注 + 非专注），用于战斗结束/读档回滚 */
	int32 RemoveAllTurnEffects();

	int32 GetActiveTurnEffectCount() const { return TurnEffects.Num(); }

	/** 本 ASC 所属实体（注册表登记时回填），用于跨 ASC 按来源清理专注 */
	void SetOwnerEntityId(const FTCEntityId& InEntityId) { OwnerEntityId = InEntityId; }
	const FTCEntityId& GetOwnerEntityId() const { return OwnerEntityId; }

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

	void ClearPendingCombatTarget()
	{
		PendingCombatTarget = FTCEntityId();
		PendingCombatAbilityId = NAME_None;
		PendingActionContext = NAME_None;
	}

	void SetPendingCombatAbilityId(FName AbilityId) { PendingCombatAbilityId = AbilityId; }
	FName GetPendingCombatAbilityId() const { return PendingCombatAbilityId; }

	/**
	 * 回合机在激活能力前下发的确定性动作上下文（形如 `R3:S2:Attack`）。
	 * 能力结算优先用它派生骰子种子，替代墙钟时间，从而保证「同存档 + 同回合 + 同动作序号」
	 * 的掷骰结果可复现（docs/03 §5 反 S/L 口径）；为空时才回退到时间派生（仅调试/战外路径）。
	 */
	void SetPendingActionContext(FName InContext) { PendingActionContext = InContext; }
	FName GetPendingActionContext() const { return PendingActionContext; }

private:
	/** 移除单条登记的回合状态：句柄 + 授予标签双保险，并广播 StatusChanged(0) */
	void RemoveRegisteredTurnEffect(int32 Index);

	FTCEntityId PendingCombatTarget;
	FName PendingCombatAbilityId;
	FName PendingActionContext;

	UPROPERTY()
	FTCEntityId OwnerEntityId;

	UPROPERTY()
	TArray<FTCRegisteredTurnEffect> TurnEffects;
};
