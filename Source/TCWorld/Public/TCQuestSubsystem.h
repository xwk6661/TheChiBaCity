// Copyright TheChiBaCity. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TCCoreTypes.h"
#include "TCInterfaces.h"
#include "TCQuestSubsystem.generated.h"

class UTCQuestDataAsset;

/** 任务状态快照（日志 / HUD 只读） */
USTRUCT(BlueprintType)
struct TCWORLD_API FTCQuestState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	FName QuestId;

	UPROPERTY(BlueprintReadOnly)
	FText Title;

	UPROPERTY(BlueprintReadOnly)
	bool bIsMainQuest = false;

	UPROPERTY(BlueprintReadOnly)
	FName StageId;

	/** 当前阶段的描述；任务已到终点时为终点阶段描述 */
	UPROPERTY(BlueprintReadOnly)
	FText Description;

	/** 已走到终点阶段 */
	UPROPERTY(BlueprintReadOnly)
	bool bCompleted = false;
};

/**
 * 任务阶段机：任务数据（UTCQuestDataAsset）+ 每个任务的当前阶段（入档）。
 * 推进方式两种并存——事件驱动（CompletionEventTag 命中且 RequiredFact 满足）与事实驱动（CompletionFact 成立，
 * 每次世界事件 / 读档后自动对账）。没有任何任务数据资产时注册垂直切片的内置任务。
 */
UCLASS()
class TCWORLD_API UTCQuestSubsystem : public UWorldSubsystem, public ITCSaveParticipant
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	virtual void Deinitialize() override;

	/** 主线任务 Id（垂直切片内置） */
	static FName GetMainQuestId() { return FName(TEXT("Q_VS_DockGate")); }

	void RegisterQuest(UTCQuestDataAsset* Quest);

	/** 注册垂直切片内置任务（主线 + 支线）；Initialize 在没有任何任务资产时自动调用 */
	void RegisterBuiltinQuests();

	/**
	 * 推进到指定阶段；阶段不存在时返回 false（不做静默跳变）。
	 * CompletedStageRewardXP / CompletedStageId 描述刚完成的阶段，随 QuestAdvanced 事件发给成长系统。
	 */
	bool AdvanceStage(FName QuestId, FName StageId, int32 CompletedStageRewardXP = 0, FName CompletedStageId = NAME_None);

	FName GetCurrentStage(FName QuestId) const;

	/** 由事件自动推进（CompletionEventTag 命中且 RequiredFact 满足） */
	int32 ProcessWorldEvent(const FTCWorldEvent& Event);

	/**
	 * 按账本事实对账：当前阶段的 CompletionFact 已成立就推进，幂等。
	 * 每次世界事件、读档完成、打开日志时调用——账本事实本身不发事件，靠它保证任务进度不落后于事实。
	 */
	int32 ReconcileWithLedger();

	/** 只读快照（按注册顺序，主线在前）。不修改状态，调用前需要最新进度时先 ReconcileWithLedger */
	void GetQuestStates(TArray<FTCQuestState>& OutStates) const;

	/** 任务已走到终点阶段 */
	bool IsQuestCompleted(FName QuestId) const;

	// ---- ITCSaveParticipant ----
	virtual FName GetSaveParticipantId() const override;
	virtual bool ExportSaveSection(TSharedPtr<FJsonObject>& OutSection) const override;
	virtual bool ImportSaveSection(const TSharedPtr<FJsonObject>& InSection) override;

private:
	void HandleWorldEvent(const FTCWorldEvent& Event);

	UPROPERTY()
	TMap<FName, TObjectPtr<UTCQuestDataAsset>> Quests;

	/** 注册顺序（主线优先），保证日志里的展示顺序稳定 */
	UPROPERTY()
	TArray<FName> QuestOrder;

	UPROPERTY()
	TMap<FName, FName> CurrentStages;

	/** 对账过程中推进阶段会再发 QuestAdvanced 事件，用它防止重入 */
	bool bReconciling = false;
};
