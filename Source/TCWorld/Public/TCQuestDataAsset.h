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

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Quest")
	TArray<FTCQuestStage> Stages;

	const FTCQuestStage* FindStage(FName StageId) const;

	FName GetFirstStageId() const;
};
