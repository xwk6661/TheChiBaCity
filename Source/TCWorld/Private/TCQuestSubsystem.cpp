// Copyright TheChiBaCity. All Rights Reserved.

#include "TCQuestSubsystem.h"
#include "TCQuestDataAsset.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCServiceRegistry.h"
#include "TCLog.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"

bool UTCQuestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}

	const UWorld* World = Cast<UWorld>(Outer);
	return World != nullptr
		&& (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UTCQuestSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	if (UWorld* World = GetWorld())
	{
		if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
		{
			Ledger->OnWorldEventEmitted.AddUObject(this, &UTCQuestSubsystem::HandleWorldEvent);
		}
	}

	UE_LOG(LogTCWorld, Log, TEXT("[Quest] 初始化完成"));
}

void UTCQuestSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
		{
			Ledger->OnWorldEventEmitted.RemoveAll(this);
		}
	}

	Super::Deinitialize();
}

void UTCQuestSubsystem::RegisterQuest(UTCQuestDataAsset* Quest)
{
	if (!Quest || Quest->QuestId.IsNone())
	{
		return;
	}

	Quests.Add(Quest->QuestId, Quest);

	if (!CurrentStages.Contains(Quest->QuestId))
	{
		CurrentStages.Add(Quest->QuestId, Quest->GetFirstStageId());
	}
}

bool UTCQuestSubsystem::AdvanceStage(FName QuestId, FName StageId)
{
	const TObjectPtr<UTCQuestDataAsset>* QuestPtr = Quests.Find(QuestId);
	if (!QuestPtr || !*QuestPtr)
	{
		// 未注册任务数据资产时允许直接记录阶段（无头/最小世界兜底）
		CurrentStages.Add(QuestId, StageId);
		if (ITCWorldLedgerService* Ledger = TCGetWorldLedgerService(this))
		{
			Ledger->AdvanceQuestStage(QuestId, StageId);
		}
		return true;
	}

	if (StageId != NAME_None && (*QuestPtr)->FindStage(StageId) == nullptr)
	{
		UE_LOG(LogTCWorld, Error, TEXT("[Quest] %s 不存在阶段 %s，拒绝推进"),
			*QuestId.ToString(), *StageId.ToString());
		return false;
	}

	CurrentStages.Add(QuestId, StageId);

	if (ITCWorldLedgerService* Ledger = TCGetWorldLedgerService(this))
	{
		Ledger->AdvanceQuestStage(QuestId, StageId);
	}

	UE_LOG(LogTCWorld, Log, TEXT("[Quest] %s -> %s"), *QuestId.ToString(), *StageId.ToString());
	return true;
}

FName UTCQuestSubsystem::GetCurrentStage(FName QuestId) const
{
	const FName* Found = CurrentStages.Find(QuestId);
	return Found ? *Found : NAME_None;
}

void UTCQuestSubsystem::HandleWorldEvent(const FTCWorldEvent& Event)
{
	ProcessWorldEvent(Event);
}

int32 UTCQuestSubsystem::ProcessWorldEvent(const FTCWorldEvent& Event)
{
	int32 Advanced = 0;
	ITCWorldLedgerService* Ledger = TCGetWorldLedgerService(this);

	for (const TPair<FName, TObjectPtr<UTCQuestDataAsset>>& Pair : Quests)
	{
		UTCQuestDataAsset* Quest = Pair.Value;
		if (!Quest)
		{
			continue;
		}

		const FName CurrentStageId = GetCurrentStage(Pair.Key);
		const FTCQuestStage* Stage = Quest->FindStage(CurrentStageId);
		if (!Stage || !Stage->CompletionEventTag.IsValid())
		{
			continue;
		}

		if (!Event.EventTag.MatchesTag(Stage->CompletionEventTag))
		{
			continue;
		}

		if (!Stage->RequiredFact.IsNone())
		{
			const int32 FactValue = Ledger ? Ledger->GetFact(Stage->RequiredFact) : 0;
			if (FactValue <= 0)
			{
				continue;
			}
		}

		if (AdvanceStage(Pair.Key, Stage->NextStageId))
		{
			++Advanced;
		}
	}

	return Advanced;
}

FName UTCQuestSubsystem::GetSaveParticipantId() const
{
	return FName(TEXT("TCQuest"));
}

bool UTCQuestSubsystem::ExportSaveSection(TSharedPtr<FJsonObject>& OutSection) const
{
	TSharedPtr<FJsonObject> Section = MakeShared<FJsonObject>();
	TSharedPtr<FJsonObject> StagesJson = MakeShared<FJsonObject>();
	for (const TPair<FName, FName>& Pair : CurrentStages)
	{
		StagesJson->SetStringField(Pair.Key.ToString(), Pair.Value.ToString());
	}
	Section->SetObjectField(TEXT("CurrentStages"), StagesJson);
	OutSection = Section;
	return true;
}

bool UTCQuestSubsystem::ImportSaveSection(const TSharedPtr<FJsonObject>& InSection)
{
	if (!InSection.IsValid())
	{
		return false;
	}

	TMap<FName, FName> NewStages;
	const TSharedPtr<FJsonObject>* StagesJson = nullptr;
	if (InSection->TryGetObjectField(TEXT("CurrentStages"), StagesJson) && StagesJson && StagesJson->IsValid())
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*StagesJson)->Values)
		{
			FString Stage;
			if (Pair.Value.IsValid() && Pair.Value->TryGetString(Stage))
			{
				NewStages.Add(FName(*Pair.Key), FName(*Stage));
			}
		}
	}

	CurrentStages = MoveTemp(NewStages);
	return true;
}
