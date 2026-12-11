// Copyright TheChiBaCity. All Rights Reserved.

#include "TCQuestSubsystem.h"
#include "TCQuestDataAsset.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCServiceRegistry.h"
#include "TCLog.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"

namespace
{
	/** 单次对账每个任务最多推进的阶段数：阶段表被误配成环时不至于无限循环 */
	constexpr int32 MaxReconcileStepsPerQuest = 16;
}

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

	// 关卡里还没有任务数据资产：先注册垂直切片的内置任务，任务系统才有可推进的阶段
	if (QuestOrder.Num() == 0)
	{
		RegisterBuiltinQuests();
	}

	if (UWorld* World = GetWorld())
	{
		if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
		{
			Ledger->OnWorldEventEmitted.AddUObject(this, &UTCQuestSubsystem::HandleWorldEvent);
		}
	}

	UE_LOG(LogTCWorld, Log, TEXT("[Quest] 初始化完成，已注册 %d 个任务"), QuestOrder.Num());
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

void UTCQuestSubsystem::RegisterBuiltinQuests()
{
	if (Quests.Contains(GetMainQuestId()))
	{
		return;
	}

	// ---- 主线：突破赤巴港码头门禁（三条解路汇流到"铁门开启"这一个事实）----
	if (UTCQuestDataAsset* MainQuest = NewObject<UTCQuestDataAsset>(this))
	{
		MainQuest->QuestId = GetMainQuestId();
		MainQuest->Title = FText::FromString(TEXT("突破赤巴港码头门禁"));
		MainQuest->bIsMainQuest = true;

		FTCQuestStage& BreakThrough = MainQuest->Stages.AddDefaulted_GetRef();
		BreakThrough.StageId = FName(TEXT("BreakThrough"));
		BreakThrough.Description = FText::FromString(
			TEXT("通过码头警岗有三条路：搜寻账房凭证说服守卫放行、扒窃 / 搜刮取得铁门钥匙，或正面击败守卫。"));
		BreakThrough.CompletionFact = FName(TEXT("DockGate_Open"));
		BreakThrough.NextStageId = FName(TEXT("LeaveDock"));
		BreakThrough.RewardXP = 150;

		FTCQuestStage& LeaveDock = MainQuest->Stages.AddDefaulted_GetRef();
		LeaveDock.StageId = FName(TEXT("LeaveDock"));
		LeaveDock.Description = FText::FromString(TEXT("铁门已开启，穿过东北角闸口即可离开码头。"));
		LeaveDock.CompletionFact = FName(TEXT("VS_DockGate_Cleared"));
		LeaveDock.NextStageId = FName(TEXT("Done"));
		LeaveDock.RewardXP = 200;

		FTCQuestStage& Done = MainQuest->Stages.AddDefaulted_GetRef();
		Done.StageId = FName(TEXT("Done"));
		Done.Description = FText::FromString(TEXT("小队已穿过铁门后的闸口离开码头，税关封锁被突破。"));

		RegisterQuest(MainQuest);
	}

	// ---- 支线：调查补给箱中的夜间账本（解锁守卫的白色游说检定）----
	if (UTCQuestDataAsset* LedgerQuest = NewObject<UTCQuestDataAsset>(this))
	{
		LedgerQuest->QuestId = FName(TEXT("Q_VS_NightLedger"));
		LedgerQuest->Title = FText::FromString(TEXT("调查补给箱中的夜间账本"));

		FTCQuestStage& FindClue = LedgerQuest->Stages.AddDefaulted_GetRef();
		FindClue.StageId = FName(TEXT("FindClue"));
		FindClue.Description = FText::FromString(TEXT("守卫队长视线不时飘向西南侧的补给箱，那里或许藏着通行线索。"));
		FindClue.CompletionFact = FName(TEXT("Clue_DockLedger"));
		FindClue.NextStageId = FName(TEXT("Obtained"));
		FindClue.RewardXP = 75;

		FTCQuestStage& Obtained = LedgerQuest->Stages.AddDefaulted_GetRef();
		Obtained.StageId = FName(TEXT("Obtained"));
		Obtained.Description = FText::FromString(TEXT("已取得「夜班账房凭证」，与码头守卫的白色游说检定已解锁。"));
		Obtained.RewardXP = 50;

		RegisterQuest(LedgerQuest);
	}
}

void UTCQuestSubsystem::RegisterQuest(UTCQuestDataAsset* Quest)
{
	if (!Quest || Quest->QuestId.IsNone())
	{
		return;
	}

	const bool bIsNew = !Quests.Contains(Quest->QuestId);
	Quests.Add(Quest->QuestId, Quest);
	if (bIsNew)
	{
		// 主线永远排在最前
		if (Quest->bIsMainQuest)
		{
			QuestOrder.Insert(Quest->QuestId, 0);
		}
		else
		{
			QuestOrder.Add(Quest->QuestId);
		}
	}

	if (!CurrentStages.Contains(Quest->QuestId))
	{
		CurrentStages.Add(Quest->QuestId, Quest->GetFirstStageId());
	}
}

bool UTCQuestSubsystem::AdvanceStage(FName QuestId, FName StageId, int32 CompletedStageRewardXP, FName CompletedStageId)
{
	const TObjectPtr<UTCQuestDataAsset>* QuestPtr = Quests.Find(QuestId);
	if (!QuestPtr || !*QuestPtr)
	{
		// 未注册任务数据资产时允许直接记录阶段（无头/最小世界兜底）
		CurrentStages.Add(QuestId, StageId);
		if (ITCWorldLedgerService* Ledger = TCGetWorldLedgerService(this))
		{
			Ledger->AdvanceQuestStage(QuestId, StageId, CompletedStageRewardXP, CompletedStageId);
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
		Ledger->AdvanceQuestStage(QuestId, StageId, CompletedStageRewardXP, CompletedStageId);
	}

	UE_LOG(LogTCWorld, Log, TEXT("[Quest] %s -> %s"), *QuestId.ToString(), *StageId.ToString());
	return true;
}

FName UTCQuestSubsystem::GetCurrentStage(FName QuestId) const
{
	const FName* Found = CurrentStages.Find(QuestId);
	return Found ? *Found : NAME_None;
}

int32 UTCQuestSubsystem::ReconcileWithLedger()
{
	if (bReconciling)
	{
		return 0;
	}

	// 推进阶段会再发 QuestAdvanced 事件并重入本函数，用守卫把一次对账限制在当前调用栈里
	TGuardValue<bool> ReconcileGuard(bReconciling, true);

	ITCWorldLedgerService* Ledger = TCGetWorldLedgerService(this);
	if (!Ledger)
	{
		return 0;
	}

	int32 Advanced = 0;
	for (const FName& QuestId : QuestOrder)
	{
		// 逐级推进：读回一份很靠后的存档时，事实可能一次满足好几个阶段
		for (int32 Step = 0; Step < MaxReconcileStepsPerQuest; ++Step)
		{
			const UTCQuestDataAsset* Quest = Quests.FindRef(QuestId);
			const FName CurrentStageId = GetCurrentStage(QuestId);
			if (!Quest || CurrentStageId.IsNone())
			{
				break;
			}

			const FTCQuestStage* Stage = Quest->FindStage(CurrentStageId);
			if (!Stage || Stage->CompletionFact.IsNone() || Ledger->GetFact(Stage->CompletionFact) <= 0)
			{
				break;
			}

			if (!AdvanceStage(QuestId, Stage->NextStageId, Stage->RewardXP, Stage->StageId))
			{
				break;
			}
			++Advanced;
		}
	}

	if (Advanced > 0)
	{
		UE_LOG(LogTCWorld, Log, TEXT("[Quest] 按账本事实对账，推进 %d 个阶段"), Advanced);
	}
	return Advanced;
}

void UTCQuestSubsystem::GetQuestStates(TArray<FTCQuestState>& OutStates) const
{
	OutStates.Reset();
	for (const FName& QuestId : QuestOrder)
	{
		const UTCQuestDataAsset* Quest = Quests.FindRef(QuestId);
		if (!Quest)
		{
			continue;
		}

		FTCQuestState State;
		State.QuestId = QuestId;
		State.Title = Quest->Title;
		State.bIsMainQuest = Quest->bIsMainQuest;

		const FTCQuestStage* FinalStage = Quest->GetFinalStage();
		const FTCQuestStage* Stage = Quest->FindStage(GetCurrentStage(QuestId));
		if (!Stage)
		{
			// 阶段为空或已不存在（数据被改过 / 事件驱动走到了 NextStage=None）：按已收尾处理，展示终点阶段
			Stage = FinalStage;
			State.bCompleted = true;
		}
		else if (FinalStage && Stage->StageId == FinalStage->StageId)
		{
			State.bCompleted = true;
		}

		if (Stage)
		{
			State.StageId = Stage->StageId;
			State.Description = Stage->Description;
		}
		OutStates.Add(State);
	}
}

bool UTCQuestSubsystem::IsQuestCompleted(FName QuestId) const
{
	TArray<FTCQuestState> States;
	GetQuestStates(States);
	return States.ContainsByPredicate([&QuestId](const FTCQuestState& State)
	{
		return State.QuestId == QuestId && State.bCompleted;
	});
}

void UTCQuestSubsystem::HandleWorldEvent(const FTCWorldEvent& Event)
{
	// 账本事实本身不发事件：每逢世界事件（含读档完成的 SaveLoaded）先按事实对账，再走事件驱动推进
	ReconcileWithLedger();
	ProcessWorldEvent(Event);
}

int32 UTCQuestSubsystem::ProcessWorldEvent(const FTCWorldEvent& Event)
{
	int32 Advanced = 0;
	ITCWorldLedgerService* Ledger = TCGetWorldLedgerService(this);

	for (const FName& QuestId : QuestOrder)
	{
		const UTCQuestDataAsset* Quest = Quests.FindRef(QuestId);
		if (!Quest)
		{
			continue;
		}

		const FName CurrentStageId = GetCurrentStage(QuestId);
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

		if (AdvanceStage(QuestId, Stage->NextStageId, Stage->RewardXP, Stage->StageId))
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
	if (InSection->TryGetObjectField(TEXT("CurrentStages"), StagesJson) && StagesJson && (*StagesJson).IsValid())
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

	// 存档里缺任务（后来新增的任务）或阶段已不存在（数据改过）：回到该任务的第一阶段，不能当成"已完成"
	for (const FName& QuestId : QuestOrder)
	{
		const UTCQuestDataAsset* Quest = Quests.FindRef(QuestId);
		if (!Quest)
		{
			continue;
		}

		const FName* SavedStage = CurrentStages.Find(QuestId);
		if (!SavedStage || (!SavedStage->IsNone() && Quest->FindStage(*SavedStage) == nullptr))
		{
			CurrentStages.Add(QuestId, Quest->GetFirstStageId());
		}
	}
	return true;
}
