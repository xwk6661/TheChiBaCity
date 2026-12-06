// Copyright TheChiBaCity. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TCQuestDataAsset.generated.h"

/** 单个任务阶段（多路径汇流的最小单元） */
USTRUCT(BlueprintType)
struct TCWORLD_API FTCQuestStage
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Quest")
	FName StageId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Quest")
	FText Description;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Quest")
	FGameplayTag CompletionEventTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Quest")
	FName RequiredFact;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Quest")
	FName NextStageId;

	/**
	 * 事实完成条件：账本中该事实 > 0 即视为本阶段完成并推进到 NextStageId。
	 * 与 CompletionEventTag 可二选一或并用；账本事实本身不发事件，所以任务子系统在每次世界事件
	 * 与读档后按它自动对账，不依赖事件时序。没有任何完成条件的阶段即终点阶段。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Quest")
	FName CompletionFact;

	/** 多路径解法分支标识（社交/潜行/法术/强攻） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Quest")
	FName ResolutionBranch;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Quest")
	int32 RewardXP = 0;
};

UCLASS(BlueprintType)
class TCWORLD_API UTCQuestDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Quest")
	FName QuestId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Quest")
	FText Title;

	/** 主线任务：日志里排在最前并带"主线"前缀 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Quest")
	bool bIsMainQuest = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Quest")
	TArray<FTCQuestStage> Stages;

	const FTCQuestStage* FindStage(FName StageId) const;

	FName GetFirstStageId() const;

	/** 终点阶段（没有任何完成条件的最后一个阶段）；Stages 为空时返回 nullptr */
	const FTCQuestStage* GetFinalStage() const;
};
