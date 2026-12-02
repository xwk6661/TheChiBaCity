// Copyright TheChiBaCity. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TCCoreTypes.h"
#include "TCInterfaces.h"
#include "TCQuestSubsystem.generated.h"

class UTCQuestDataAsset;

UCLASS()
class TCWORLD_API UTCQuestSubsystem : public UWorldSubsystem, public ITCSaveParticipant
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	virtual void Deinitialize() override;

	void RegisterQuest(UTCQuestDataAsset* Quest);

	/** 推进到指定阶段；阶段不存在时返回 false（不做静默跳变） */
	bool AdvanceStage(FName QuestId, FName StageId);

	FName GetCurrentStage(FName QuestId) const;

	/** 由事件自动推进（CompletionEventTag 命中且 RequiredFact 满足） */
	int32 ProcessWorldEvent(const FTCWorldEvent& Event);

	// ---- ITCSaveParticipant ----
	virtual FName GetSaveParticipantId() const override;
	virtual bool ExportSaveSection(TSharedPtr<FJsonObject>& OutSection) const override;
	virtual bool ImportSaveSection(const TSharedPtr<FJsonObject>& InSection) override;

private:
	void HandleWorldEvent(const FTCWorldEvent& Event);

	UPROPERTY()
	TMap<FName, TObjectPtr<UTCQuestDataAsset>> Quests;

	UPROPERTY()
	TMap<FName, FName> CurrentStages;
};
