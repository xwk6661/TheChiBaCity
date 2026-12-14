// Copyright TheChiBaCity. All Rights Reserved.
// 服务端权威回合机：先攻 / 回合 / NavMesh<->Grid 切换 / 行动提案校验（docs/03 §3.2）。

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Engine/TimerHandle.h"
#include "TCCoreTypes.h"
#include "TCInterfaces.h"
#include "TCTurnManagerSubsystem.generated.h"

/** 先攻条目 */
USTRUCT(BlueprintType)
struct TCCOMBAT_API FTCInitiativeEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) FTCEntityId EntityId;
	UPROPERTY(BlueprintReadOnly) int32 Initiative = 0;
	UPROPERTY(BlueprintReadOnly) bool bSurprised = false;
	UPROPERTY(BlueprintReadOnly) int32 PlayerIndex = -1;
	UPROPERTY(BlueprintReadOnly) bool bAlive = true;
};

DECLARE_MULTICAST_DELEGATE_TwoParams(FTCOnCombatPhaseChanged, ETCCombatPhase /*Old*/, ETCCombatPhase /*New*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FTCOnTurnStarted, FTCEntityId /*EntityId*/, int32 /*Round*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FTCOnTurnEnded, FTCEntityId /*EntityId*/);

/** 战斗操作反馈（拒绝原因 / 结算提示），驱动 HUD 浮动提示 */
DECLARE_MULTICAST_DELEGATE_ThreeParams(FTCOnCombatFeedback, FText /*Message*/, FLinearColor /*Color*/, bool /*bIsError*/);

/** 命中冲击（已排队到"命中帧"）：供 TCInteraction 做镜头反馈，避免 TCCombat 反向依赖上层 */
DECLARE_MULTICAST_DELEGATE_ThreeParams(FTCOnCombatImpact, FVector /*WorldLocation*/, bool /*bCritical*/, bool /*bIsHeal*/);

/** 借机攻击决策提示（玩家可控反应者存在时才广播） */
DECLARE_MULTICAST_DELEGATE_ThreeParams(FTCOnReactionPrompt, bool /*bOpened*/, FText /*MoverName*/, int32 /*ReactorCount*/);

/**
 * 战斗动作被受理（仅 Server）：供表现层选播对应的动作动画。
 * 与 WorldEvent.CombatAction 的区别：这个事件带 ActorId，且不依赖账本初始化，
 * 表现层（TCInteraction）可以直接订阅；移动（Move）不广播，交给移动状态机。
 */
DECLARE_MULTICAST_DELEGATE_TwoParams(FTCOnCombatActionPerformed, FTCEntityId /*ActorId*/, FName /*AbilityId*/);

UCLASS()
class TCCOMBAT_API UTCTurnManagerSubsystem : public UWorldSubsystem, public ITCCombatFeedbackSink
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	virtual void Deinitialize() override;

	// ---- ITCCombatFeedbackSink ----
	virtual void PushCombatFeedback(const FText& Message, bool bIsError) override;

	/** 仅 Server：触发一场遭遇（吸格 -> 投先攻 -> 进入回合） */
	bool StartEncounter(FName EncounterId, const FTCEntityId& InitiatorId, bool bIsAmbushSurprise);

	void EndCombat();

	bool IsInCombat() const { return Phase == ETCCombatPhase::Combat; }

	ETCCombatPhase GetPhase() const { return Phase; }

	const TArray<FTCInitiativeEntry>& GetInitiativeOrder() const { return InitiativeOrder; }

	FTCEntityId GetActiveEntityId() const;

	int32 GetActivePlayerIndex() const;

	int32 GetRoundNumber() const { return RoundNumber; }

	/** 本回合动作序号（只读，供回归校验"被拒提案不推进序号"） */
	int32 GetTurnActionSequence() const { return TurnActionSequence; }

	/** 客户端行动提案入口：校验归属 + 预算 + 路径 */
	bool SubmitProposal(const FTCCombatActionProposal& Proposal, int32 CallerPlayerIndex);

	bool RequestEndTurn(int32 CallerPlayerIndex);

	/** 打断当前自动移动：停在最近格心，未走完的移动力退回（战斗中右键） */
	bool CancelActiveMove(int32 CallerPlayerIndex);

	bool IsMoveInProgress() const { return bActiveMoveInProgress; }

	/**
	 * 借机攻击决策：bUseReaction=true 用反应点数截击，false 放过。
	 * 窗口到期（移动组件的 ReactionWindowSeconds）自动按"放过"结算。
	 */
	bool ResolveReactionPrompt(int32 CallerPlayerIndex, bool bUseReaction);

	bool IsReactionPromptActive() const { return bReactionPromptActive; }

	/** 战斗内"换装交互"配额：每回合 1 次，超出拒绝（战外不限制） */
	bool TryConsumeEquipInteraction(const FTCEntityId& EntityId);

	/** 强制结束当前回合（AI 超时/无合法行动兜底） */
	void ForceEndActiveTurn();

	/** 中止当前战斗并回到探索态（读档前调用；不判胜负、不发奖励） */
	void AbortCombat();

	bool IsEntityInCombat(const FTCEntityId& EntityId) const;

	/** 当前行动者是否可由该玩家操控（单人 Standalone 允许 P0 代控全队） */
	bool CanPlayerAct(int32 PlayerIndex) const;

	/** 广播一条战斗操作反馈（拒绝原因/结算提示） */
	void EmitFeedback(const FText& Message, bool bIsError = false);

	/** 纯只读战术悬停预测（供客户端/UI 预览命中率、掩体、移动路径与借机警告） */
	FTCCombatHoverPreview PreviewCombatTarget(
		const FTCEntityId& ActorId,
		FName AbilityId,
		const FTCEntityId& TargetEntityId,
		const FTCCellCoord& TargetCell) const;

	/** 更新世界内悬停路径/AoE/目标高亮并通知 UI */
	void SetHoverPreview(const FTCCombatHoverPreview& InPreview);
	void ClearHoverPreview();
	const FTCCombatHoverPreview& GetCurrentHoverPreview() const { return ActiveHoverPreview; }

	/** 主动取消专注（可随时在 HUD 解除专注法术） */
	bool CancelConcentration(const FTCEntityId& EntityId);

	/** 战斗/探索通用使用消耗品（例如治疗药水） */
	bool UseConsumableItem(const FTCEntityId& ActorId, FName ItemId);

	/**
	 * AI 专用：对相邻、且已两次死亡豁免失败的倒地小队成员补刀。
	 * 消耗主行动，不进行命中判定；只允许近战单位执行，避免远程 AI 隔墙处决。
	 */
	bool TryFinishDownedTarget(const FTCEntityId& ActorId, const FTCEntityId& TargetId);

	/**
	 * 解析某单位消耗品应扣减的容器：小队成员共用 Player_Inventory，
	 * 敌方/中立单位各自使用自己的容器 Container_<EntityId>（阵亡后可搜刮）。
	 * 消耗品结算与 AI 判断必须共用同一口径，否则敌人会误扣玩家共享背包里的物资。
	 */
	FName ResolveItemContainer(const FTCEntityId& EntityId) const;

	FTCOnCombatPhaseChanged OnCombatPhaseChanged;
	FTCOnTurnStarted OnTurnStarted;
	FTCOnTurnEnded OnTurnEnded;
	FTCOnCombatFeedback OnCombatFeedback;
	/** 命中帧冲击事件（表现层已排队，非结算时刻） */
	FTCOnCombatImpact OnCombatImpact;
	/** 借机攻击决策提示开关 */
	FTCOnReactionPrompt OnReactionPrompt;
	/** 动作被受理（表现层播放动画用；Move 不广播） */
	FTCOnCombatActionPerformed OnCombatActionPerformed;
	FSimpleMulticastDelegate OnHoverPreviewChanged;

private:
	void SetPhase(ETCCombatPhase NewPhase);

	void GatherAndSnap(const FTCEntityId& InitiatorId, bool bIsAmbushSurprise);

	void RollInitiative(const FTCEntityId& InitiatorId, bool bIsAmbushSurprise);

	void BeginTurnAtIndex(int32 Index);

	/** 推进到下一个可行动单位（带重入锁）；跳过受惊/阵亡单位时内部走 AdvanceTurnLocked */
	void AdvanceTurn();

	/** AdvanceTurn 的无锁实现：仅供已持锁的调用链（BeginTurnAtIndex 跳人）使用 */
	void AdvanceTurnLocked();

	/**
	 * 同步参战单位的存活标记（由 WorldEvent.EntityDied 驱动）。
	 * 阵亡者让出占格；若阵亡的正是当前行动者且没有移动在途，下一帧自动结束其回合。
	 */
	void SyncCombatantAlive(const FTCEntityId& EntityId);

	/** 参战单位阵亡后的下一帧收尾：战斗是否结束 / 当前行动者是否需要让出回合（见 SyncCombatantAlive） */
	void OnCombatantDeathDeferred();

	/** 广播/记录一次死亡豁免结果（HUD 提示 + 单位头顶浮动文字） */
	void ReportDeathSave(const FTCEntityId& EntityId, ETCDeathSaveResult Result);

	/** 广播/记录一次终结一击（与死亡豁免分开，避免把处决误报成掷骰结果） */
	void ReportFinishingBlow(const FTCEntityId& AttackerId, const FTCEntityId& TargetId, ETCDeathSaveResult Result);

	/** 世界事件的战斗逻辑侧处理（与纯表现层的 HandleWorldEventFeedback 分离，无头下也执行） */
	void HandleWorldEventCombat(const FTCWorldEvent& Event);

	int32 FindEntryIndex(const FTCEntityId& EntityId) const;

	void TickTurnEffects(ETCTurnTickPhase TickPhase, const FTCEntityId& EntityId);

	void ProcessStartOfTurnStatusEffects(const FTCEntityId& EntityId);

	bool AreAllHostilesDefeated() const;

	bool AreAllPartyDefeated() const;

	void RefreshCombatGridVisuals() const;

	void DrawActionTracer(const FVector& FromWorld, const FVector& ToWorld, const FColor& Color) const;

	bool TryHandleMoveProposal(const FTCCombatActionProposal& Proposal, const FTCInitiativeEntry& Entry);

	bool TryHandleAttackProposal(const FTCCombatActionProposal& Proposal, const FTCInitiativeEntry& Entry);

	bool TryHandleSpellOrUtilityProposal(const FTCCombatActionProposal& Proposal, const FTCInitiativeEntry& Entry);

	TArray<FTCCellCoord> FindThreateningCellsForPath(const FTCEntityId& MoverId, const AActor* MoverActor, const TArray<FTCCellCoord>& Path) const;

	void HandleReactionWindow(bool bOpened, FTCCellCoord Cell, FTCEntityId MoverId);

	/** 收集当前能对 MoverId 发动借机攻击的单位（阵营敌对 / 存活 / 有反应点 / 未被控 / 在威胁距离内） */
	TArray<FTCEntityId> CollectReactionReactors(const FTCEntityId& MoverId, const AActor* MoverActor) const;

	/** 执行借机攻击（每个反应者消耗自己的反应点），返回实际出手数 */
	int32 PerformOpportunityAttacks(const FTCEntityId& MoverId, const TArray<FTCEntityId>& Reactors);

	/** 反应窗口结束后续走；若移动者已阵亡则清除占格并停住 */
	void ResumeMoverAfterReaction(const FTCEntityId& MoverId);

	/**
	 * 为当前动作生成确定性上下文 `R<轮>:S<序号>:<AbilityId>` 并推进序号。
	 * 掷骰种子一律由它派生（而非墙钟），保证同存档同回合同序号动作骰面一致（docs/03 §5）。
	 */
	FName MakeTurnActionContext(FName AbilityId);

	/** 表现层：把命中/未命中/治疗等世界事件转成占位特效（纯客户端表现，不影响结算） */
	void HandleWorldEventFeedback(const FTCWorldEvent& Event);

	/** 战况日志：广播一条"谁用什么动作对谁"（UI 侧折算成具体战斗记录） */
	void LogCombatAction(const FTCInitiativeEntry& Entry, FName AbilityId, const FTCEntityId& TargetId);

	UPROPERTY()
	TArray<FTCInitiativeEntry> InitiativeOrder;

	int32 ActiveIndex = INDEX_NONE;

	int32 RoundNumber = 0;

	/** 推进回合的重入锁（同帧重复 AdvanceTurn 会重复扣减状态轮数） */
	bool bAdvancingTurn = false;

	/** 当前行动者阵亡后的"下一帧推进"定时器；任何一次正常推进都应取消它，避免双重推进 */
	FTimerHandle DeadActiveTurnTimer;

	/** 被状态禁止行动时的"展示后自动跳过"定时器 */
	FTimerHandle BlockedTurnTimer;

	/** 本回合内的动作序号（每次 BeginTurn 归零），参与确定性种子派生 */
	int32 TurnActionSequence = 0;

	/** 战外消耗品使用序号：同样避免用墙钟派生骰面 */
	int32 ExplorationActionSequence = 0;

	ETCCombatPhase Phase = ETCCombatPhase::Exploration;

	FName CurrentEncounterId;

	/** 已参战实体（用于 IsEntityInCombat 与增援） */
	UPROPERTY()
	TArray<FTCEntityId> CombatantIds;

	/** 当前鼠标悬停战术预览缓存（仅本地表现层使用） */
	FTCCombatHoverPreview ActiveHoverPreview;
	TArray<FTCCellCoord> ActiveHoverPath;
	TArray<FTCCellCoord> ActiveHoverAoECells;

	// ---- 自动移动（可打断） ----
	FTCEntityId ActiveMoveEntity;
	FTCCellCoord ActiveMoveFromCell;
	FTCCellCoord ActiveMoveToCell;
	bool bActiveMoveInProgress = false;

	// ---- 借机攻击决策 ----
	bool bReactionPromptActive = false;
	FTCEntityId ReactionMoverId;
	TArray<FTCEntityId> ReactionReactors;

	/** 本回合已使用的"换装交互"次数（按实体 Id 计数，回合开始清零） */
	TMap<FName, int32> EquipInteractionsThisTurn;
};
