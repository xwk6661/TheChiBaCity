// Copyright TheChiBaCity. All Rights Reserved.
// 对话层视图与检定定义（DE 滚动 UI + 白/红检定的数据契约）。

#pragma once

#include "CoreMinimal.h"
#include "TCCoreTypes.h"
#include "TCDialogueTypes.generated.h"

/** 单个检定的静态定义（由 .sud 的 #% CheckId 元数据引用） */
USTRUCT(BlueprintType)
struct TCDIALOGUE_API FTCDialogueCheckDef
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Dialogue")
	FName CheckId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Dialogue")
	ETCCheckType CheckType = ETCCheckType::White;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Dialogue")
	FGameplayTag SkillTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Dialogue")
	int32 DC = 10;

	/** 白色检定的解锁线索事实 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Dialogue")
	FName UnlockFact;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Dialogue")
	bool bAllowAssist = true;

	/** 红色检定失败后触发的遭遇（留空则不自动开战） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Dialogue")
	FName FailureEncounterId;
};

/** 一条历史台词（滚动记录） */
USTRUCT(BlueprintType)
struct TCDIALOGUE_API FTCDialogueLine
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "TC|Dialogue")
	FText SpeakerName;

	UPROPERTY(BlueprintReadOnly, Category = "TC|Dialogue")
	FText LineText;

	UPROPERTY(BlueprintReadOnly, Category = "TC|Dialogue")
	bool bIsPassive = false;

	UPROPERTY(BlueprintReadOnly, Category = "TC|Dialogue")
	FLinearColor VoiceColor = FLinearColor::White;
};

/** 复制给发起者与观战客户端的完整视图（保留 100 条历史） */
USTRUCT(BlueprintType)
struct TCDIALOGUE_API FTCDialogueClientView
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "TC|Dialogue")
	FName DialogueId;

	UPROPERTY(BlueprintReadOnly, Category = "TC|Dialogue")
	FTCEntityId DecisionOwner;

	UPROPERTY(BlueprintReadOnly, Category = "TC|Dialogue")
	FText SpeakerName;

	UPROPERTY(BlueprintReadOnly, Category = "TC|Dialogue")
	FText LineText;

	UPROPERTY(BlueprintReadOnly, Category = "TC|Dialogue")
	bool bIsActive = false;

	UPROPERTY(BlueprintReadOnly, Category = "TC|Dialogue")
	TArray<FTCDialogueChoiceVM> Choices;

	UPROPERTY(BlueprintReadOnly, Category = "TC|Dialogue")
	TArray<FTCDialogueLine> History;

	/** 最近一次检定的掷骰横幅数据 */
	UPROPERTY(BlueprintReadOnly, Category = "TC|Dialogue")
	FTCRollResult LastRoll;

	UPROPERTY(BlueprintReadOnly, Category = "TC|Dialogue")
	bool bHasLastRoll = false;

	UPROPERTY(BlueprintReadOnly, Category = "TC|Dialogue")
	bool bHelpActive = false;

	UPROPERTY(BlueprintReadOnly, Category = "TC|Dialogue")
	bool bGuidanceActive = false;
};
