// Copyright TheChiBaCity. All Rights Reserved.
// L0 冻结契约：6 大跨模块服务接口（见 docs/02 §3）。
// 铁律：所有改变游戏状态的实现默认仅在服务端权威上下文执行（HasAuthority() == true）。

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "TCCoreTypes.h"
#include "TCInterfaces.generated.h"

class FJsonObject;

/** 只读规则查询服务（由 TCRPG::UTCRuleQuerySubsystem 实现，直读角色 ASC） */
UINTERFACE(MinimalAPI)
class UTCRuleQueryService : public UInterface
{
	GENERATED_BODY()
};

class TCCORE_API ITCRuleQueryService
{
	GENERATED_BODY()

public:
	virtual int32 GetAbilityModifier(const FTCEntityId& EntityId, FGameplayTag AbilityTag) const = 0;

	virtual int32 GetSkillModifier(const FTCEntityId& EntityId, FGameplayTag SkillTag, TArray<FTCModifierBreakdown>& OutBreakdown) const = 0;

	virtual int32 GetPassiveSkillScore(const FTCEntityId& EntityId, FGameplayTag SkillTag) const = 0;

	virtual int32 GetEffectiveArmorClass(const FTCEntityId& EntityId, ETCCoverLevel Cover, TArray<FTCModifierBreakdown>& OutBreakdown) const = 0;

	virtual bool HasGameplayTag(const FTCEntityId& EntityId, FGameplayTag Tag) const = 0;

	virtual FTCRollResult ExecuteDeterministicRoll(const FTCRollRequest& Request) = 0;
};

/** 网格查询服务（由 TCGrid::UTCGridSubsystem 实现） */
UINTERFACE(MinimalAPI)
class UTCGridQueryService : public UInterface
{
	GENERATED_BODY()
};

class TCCORE_API ITCGridQueryService
{
	GENERATED_BODY()

public:
	virtual FTCCellCoord WorldToCell(const FVector& WorldPos) const = 0;

	virtual FVector CellToWorld(const FTCCellCoord& Cell) const = 0;

	virtual void RefreshDynamicObstacles(const FBox& Bounds) = 0;

	virtual TMap<FTCEntityId, FTCGridSnapResult> AllocateCombatSnapCells(const TArray<FTCSnapCandidate>& OrderedCandidates) = 0;

	virtual void ReleaseCombatOccupancyForEncounter(const TArray<FTCEntityId>& Entities) = 0;

	virtual TArray<FTCReachableCellInfo> QueryReachableCells(const FTCCellCoord& Origin, int32 MoveBudgetUnits, const FTCGridPathFilter& Filter) const = 0;

	virtual FTCGridPathResult FindPath(const FTCCellCoord& From, const FTCCellCoord& To, int32 MaxBudget, const FTCGridPathFilter& Filter) const = 0;

	virtual FTCVisionResult QueryVisionAndCover(const FVector& Origin, const FVector& Target) const = 0;

	virtual FTCStealthVisionResult QueryStealthDetection(const FVector& ObserverPos, const FVector& ObserverForward, const FVector& TargetPos) const = 0;

	virtual TArray<FTCCellCoord> QueryAoECells(const FTCCellCoord& Origin, const FTCCellCoord& Target, ETCAoEShape Shape, int32 RadiusCells) const = 0;
};

/** 世界账本服务（由 TCWorld::UTCWorldLedgerSubsystem 实现 — 非属性类持久化账本） */
UINTERFACE(MinimalAPI)
class UTCWorldLedgerService : public UInterface
{
	GENERATED_BODY()
};

class TCCORE_API ITCWorldLedgerService
{
	GENERATED_BODY()

public:
	virtual void SetFact(FName FactKey, int32 Value) = 0;

	virtual int32 GetFact(FName FactKey) const = 0;

	virtual void SetNPCAlertLevel(const FTCEntityId& EntityId, ETCAlertLevel NewLevel) = 0;

	virtual ETCAlertLevel GetNPCAlertLevel(const FTCEntityId& EntityId) const = 0;

	virtual void AddPersonaTag(const FTCEntityId& EntityId, FGameplayTag PersonaTag) = 0;

	virtual void RecordDialogueCheckAttempt(FName CheckId, const FTCEntityId& EntityId, int32 SkillRank, bool bPassed, bool bUnlocked) = 0;

	virtual bool MoveItem(FName FromContainer, FName ToContainer, FName ItemId, int32 Count) = 0;

	virtual bool ConvertDeadNPCToCorpse(const FTCEntityId& EntityId) = 0;

	/** 推进任务阶段；CompletedStageRewardXP / CompletedStageId 描述"刚完成的阶段"，供成长系统发奖。 */
	virtual void AdvanceQuestStage(FName QuestId, FName StageId, int32 CompletedStageRewardXP = 0, FName CompletedStageId = NAME_None) = 0;

	virtual void EmitWorldEvent(const FTCWorldEvent& Event) = 0;
};

/** 战斗触发服务（由 TCCombat::UTCEncounterSubsystem 实现，解耦 TCDialogue 与 TCCombat） */
UINTERFACE(MinimalAPI)
class UTCCombatTriggerService : public UInterface
{
	GENERATED_BODY()
};

class TCCORE_API ITCCombatTriggerService
{
	GENERATED_BODY()

public:
	virtual void TriggerEncounter(FName EncounterId, const FTCEntityId& InitiatorId, bool bIsAmbushSurprise) = 0;

	virtual bool IsEntityInCombat(const FTCEntityId& EntityId) const = 0;
};

/** 存档分片参与者（由 TCRPG / TCWorld / TCDialogue 各自实现） */
UINTERFACE(MinimalAPI)
class UTCSaveParticipant : public UInterface
{
	GENERATED_BODY()
};

class TCCORE_API ITCSaveParticipant
{
	GENERATED_BODY()

public:
	virtual FName GetSaveParticipantId() const = 0;

	virtual bool ExportSaveSection(TSharedPtr<FJsonObject>& OutSection) const = 0;

	virtual bool ImportSaveSection(const TSharedPtr<FJsonObject>& InSection) = 0;
};

/** 场景可交互物（门、箱子、油桶、NPC、尸体） */
UINTERFACE(MinimalAPI)
class UTCInteractable : public UInterface
{
	GENERATED_BODY()
};

class TCCORE_API ITCInteractable
{
	GENERATED_BODY()

public:
	virtual TArray<FTCAffordanceOption> GetAffordanceOptions(const FTCEntityId& InteractorId) const = 0;

	/** 仅 Server 校验合法性并执行（含交互距离与行动经济校验） */
	virtual bool Server_ExecuteAffordance(const FTCEntityId& InteractorId, FName VerbId) = 0;

	/**
	 * 由法术 / 环境效果触发的动词（如烈火瓶引燃范围内的油桶）。
	 * 与 Server_ExecuteAffordance 的区别：不做交互距离与行动经济校验——触发者已为法术付出代价，
	 * 且效果来自世界而非角色亲手交互。默认不支持，返回 false。
	 */
	virtual bool ApplyEnvironmentalEffect(FName VerbId, const FTCEntityId& InstigatorId) { return false; }
};

/** 战斗参与者抽象（TCCombat 不反向依赖 TCInteraction，只依赖本接口 + IAbilitySystemInterface） */
UINTERFACE(MinimalAPI)
class UTCCombatant : public UInterface
{
	GENERATED_BODY()
};

class TCCORE_API ITCCombatant
{
	GENERATED_BODY()

public:
	virtual FTCEntityId GetEntityId() const = 0;

	virtual int32 GetInitiativeBonus() const = 0;

	virtual bool IsCombatAlive() const = 0;

	/** 倒地濒死（HP 归零但未阵亡）：不可行动、可被治疗救起，回合开始需掷死亡豁免 */
	virtual bool IsDowned() const { return false; }

	/** 倒地单位回合开始时结算一次死亡豁免（默认无操作，供 AI/中立实现忽略） */
	virtual ETCDeathSaveResult RollDeathSave() { return ETCDeathSaveResult::None; }

	virtual int32 GetDeathSaveFailures() const { return 0; }

	virtual bool IsDeathSaveStable() const { return false; }

	/**
	 * 对倒地单位补上致命一击（AI 在目标已两次豁免失败时使用）。
	 * 返回 Failure / Dead；非倒地或无权结算返回 None。
	 */
	virtual ETCDeathSaveResult ApplyFinishingBlow(int32 FailureCount) { return ETCDeathSaveResult::None; }

	virtual FGameplayTag GetFactionTag() const = 0;

	/** -1 表示 AI/中立 */
	virtual int32 GetAssignedPlayerIndex() const = 0;
};

/**
 * 战斗操作反馈出口（由 TCCombat 的回合机实现并注册到服务表）。
 * L1（TCRPG 攻击结算）需要把"未命中/超出触及/被掩体挡住"等结果推给 HUD，
 * 但 TCRPG 不允许反向依赖 TCCombat，故经本接口解耦。
 */
UINTERFACE(MinimalAPI)
class UTCCombatFeedbackSink : public UInterface
{
	GENERATED_BODY()
};

class TCCORE_API ITCCombatFeedbackSink
{
	GENERATED_BODY()

public:
	virtual void PushCombatFeedback(const FText& Message, bool bIsError) = 0;
};
