// Copyright TheChiBaCity. All Rights Reserved.

#include "TCDialogueManagerSubsystem.h"
#include "TCDialogueParticipantBridge.h"
#include "TCDialogueCheckTable.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCServiceRegistry.h"
#include "TCGameplayTags.h"
#include "TCLog.h"
#include "SUDSDialogue.h"
#include "SUDSScript.h"
#include "SUDSScriptEdge.h"
#include "SUDSValue.h"
#include "Dom/JsonObject.h"
#include "JsonObjectConverter.h"
#include "Engine/World.h"

namespace
{
	constexpr int32 MaxHistoryLines = 100;
}

bool UTCDialogueManagerSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}

	const UWorld* World = Cast<UWorld>(Outer);
	return World != nullptr
		&& (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UTCDialogueManagerSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	ParticipantBridge = NewObject<UTCDialogueParticipantBridge>(this, TEXT("TCDialogueParticipantBridge"));
	if (ParticipantBridge)
	{
		ParticipantBridge->Initialize(this);
	}

	if (UTCServiceRegistry* Registry = GetWorld() ? GetWorld()->GetSubsystem<UTCServiceRegistry>() : nullptr)
	{
		Registry->RegisterService(TCServiceKeys::DialogueManager, this);
	}

	UE_LOG(LogTCDialogue, Log, TEXT("[Dialogue] 初始化完成（SUDS 桥就绪）"));
}

void UTCDialogueManagerSubsystem::Deinitialize()
{
	if (UTCServiceRegistry* Registry = GetWorld() ? GetWorld()->GetSubsystem<UTCServiceRegistry>() : nullptr)
	{
		Registry->UnregisterService(TCServiceKeys::DialogueManager, this);
	}

	Dialogue = nullptr;
	ParticipantBridge = nullptr;
	Super::Deinitialize();
}

void UTCDialogueManagerSubsystem::RegisterCheckTable(UTCDialogueCheckTable* InTable)
{
	CheckTable = InTable;
}

bool UTCDialogueManagerSubsystem::StartDialogue(USUDSScript* Script, FName DialogueId, const FTCEntityId& SpeakerId, const FTCEntityId& InitiatorId)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Client)
	{
		return false;
	}

	if (!Script)
	{
		UE_LOG(LogTCDialogue, Error, TEXT("[Dialogue] 启动失败：脚本为空（%s）"), *DialogueId.ToString());
		return false;
	}

	Dialogue = NewObject<USUDSDialogue>(this);
	if (!Dialogue)
	{
		return false;
	}

	Dialogue->Initialise(Script);
	if (ParticipantBridge)
	{
		Dialogue->AddParticipant(ParticipantBridge);
	}

	CurrentDialogueId = DialogueId;
	DecisionOwner = InitiatorId;
	ClientView.History.Reset();
	ClientView.bHasLastRoll = false;

	Dialogue->Start();

	UE_LOG(LogTCDialogue, Log, TEXT("[Dialogue] 开始对话 %s（发起者 %s，说话者 %s）"),
		*DialogueId.ToString(), *InitiatorId.ToString(), *SpeakerId.ToString());

	RebuildView();
	return true;
}

FName UTCDialogueManagerSubsystem::ReadChoiceMetadata(const FSUDSScriptEdge& Edge, FName Key) const
{
	const TMap<FName, FSUDSExpression>& Metadata = Edge.GetUserMetadata();
	const FSUDSExpression* Expression = Metadata.Find(Key);
	if (!Expression)
	{
		return NAME_None;
	}

	if (Expression->IsTextLiteral())
	{
		return FName(*Expression->GetTextLiteralValue().ToString());
	}

	return NAME_None;
}

int32 UTCDialogueManagerSubsystem::ComputeSuccessChancePct(int32 TotalBonus, int32 DC) const
{
	// 5e d20：需要骰面 >= DC - Bonus
	const int32 Needed = DC - TotalBonus;
	const int32 SuccessFaces = FMath::Clamp(21 - Needed, 0, 20);
	return FMath::Clamp(FMath::RoundToInt(SuccessFaces / 20.f * 100.f), 5, 95);
}

bool UTCDialogueManagerSubsystem::IsWhiteCheckLocked(const FTCDialogueCheckDef& Def, const FTCEntityId& RequesterId, FText& OutReason) const
{
	if (Def.CheckType != ETCCheckType::White)
	{
		return false;
	}

	UWorld* World = GetWorld();
	UTCWorldLedgerSubsystem* Ledger = World ? World->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr;
	if (!Ledger)
	{
		return false;
	}

	const FTCCheckLedgerEntry* Entry = Ledger->FindCheckEntry(Def.CheckId);
	if (!Entry || !Entry->AttemptCount)
	{
		return false;
	}

	if (Entry->bUnlocked)
	{
		return false;
	}

	// 解锁通道 1：线索/证物
	if (!Def.UnlockFact.IsNone() && Ledger->GetFact(Def.UnlockFact) > 0)
	{
		return false;
	}

	// 解锁通道 2：关联技能加值提升
	if (ITCRuleQueryService* Rules = TCGetRuleQueryService(this))
	{
		TArray<FTCModifierBreakdown> Breakdown;
		const int32 CurrentMod = Rules->GetSkillModifier(RequesterId, Def.SkillTag, Breakdown);
		if (CurrentMod > Entry->LastAttemptSkillRank)
		{
			return false;
		}
	}

	OutReason = FText::Format(
		NSLOCTEXT("TC", "WhiteCheckLocked", "需要新的线索或更高的{0}加值（DC {1}）"),
		Def.SkillTag.IsValid() ? FText::FromName(Def.SkillTag.GetTagName()) : FText::GetEmpty(),
		FText::AsNumber(Def.DC));

	return true;
}

void UTCDialogueManagerSubsystem::RebuildView()
{
	if (!Dialogue)
	{
		return;
	}

	const TArray<FTCDialogueLine> SavedHistory = ClientView.History;

	FTCDialogueClientView NewView;
	NewView.DialogueId = CurrentDialogueId;
	NewView.DecisionOwner = DecisionOwner;
	NewView.SpeakerName = Dialogue->GetSpeakerDisplayName();
	NewView.LineText = Dialogue->GetText();
	NewView.bIsActive = !Dialogue->IsEnded();
	NewView.History = SavedHistory;

	ITCRuleQueryService* Rules = TCGetRuleQueryService(this);
	const TArray<FSUDSScriptEdge>& Choices = Dialogue->GetChoices();

	for (int32 Index = 0; Index < Choices.Num(); ++Index)
	{
		const FSUDSScriptEdge& Edge = Choices[Index];

		FTCDialogueChoiceVM ChoiceVM;
		ChoiceVM.ChoiceIndex = Index;
		ChoiceVM.DisplayText = Dialogue->GetChoiceText(Index);

		const FName CheckId = ReadChoiceMetadata(Edge, FName(TEXT("CheckId")));
		if (!CheckId.IsNone() && CheckTable)
		{
			if (const FTCDialogueCheckDef* Def = CheckTable->FindCheck(CheckId))
			{
				ChoiceVM.bIsSkillCheck = true;
				ChoiceVM.bIsRedCheck = Def->CheckType == ETCCheckType::Red;
				ChoiceVM.SkillId = Def->SkillTag.GetTagName();
				ChoiceVM.DC = Def->DC;

				TArray<FTCModifierBreakdown> Breakdown;
				int32 TotalBonus = 0;
				if (Rules)
				{
					TotalBonus = Rules->GetSkillModifier(DecisionOwner, Def->SkillTag, Breakdown);
				}
				ChoiceVM.Breakdown = Breakdown;
				ChoiceVM.SuccessChancePct = static_cast<float>(ComputeSuccessChancePct(TotalBonus, Def->DC));

				FText LockReason;
				if (IsWhiteCheckLocked(*Def, DecisionOwner, LockReason))
				{
					ChoiceVM.bIsLocked = true;
					ChoiceVM.LockReason = LockReason;
				}
			}
		}

		NewView.Choices.Add(ChoiceVM);
	}

	ClientView = NewView;

	// 当前台词入历史（同一条不重复入栈）
	if (!NewView.LineText.IsEmpty())
	{
		const bool bDuplicate = ClientView.History.Num() > 0
			&& ClientView.History.Last().LineText.EqualTo(NewView.LineText)
			&& ClientView.History.Last().SpeakerName.EqualTo(NewView.SpeakerName);

		if (!bDuplicate)
		{
			PushHistoryLine(NewView.SpeakerName, NewView.LineText, false);
		}
	}

	OnViewUpdated.Broadcast(ClientView);
}

void UTCDialogueManagerSubsystem::PushHistoryLine(const FText& Speaker, const FText& Line, bool bIsPassive)
{
	FTCDialogueLine HistoryLine;
	HistoryLine.SpeakerName = Speaker;
	HistoryLine.LineText = Line;
	HistoryLine.bIsPassive = bIsPassive;

	ClientView.History.Add(HistoryLine);
	if (ClientView.History.Num() > MaxHistoryLines)
	{
		ClientView.History.RemoveAt(0, ClientView.History.Num() - MaxHistoryLines);
	}
}

bool UTCDialogueManagerSubsystem::SelectChoice(int32 ChoiceIndex, const FTCEntityId& RequesterId)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Client || !Dialogue)
	{
		return false;
	}

	if (!(RequesterId == DecisionOwner))
	{
		UE_LOG(LogTCDialogue, Warning, TEXT("[Dialogue] 拒绝越权选择：%s 非决策者 %s"),
			*RequesterId.ToString(), *DecisionOwner.ToString());
		return false;
	}

	const TArray<FSUDSScriptEdge>& Choices = Dialogue->GetChoices();
	if (!Choices.IsValidIndex(ChoiceIndex))
	{
		return false;
	}

	const FName CheckId = ReadChoiceMetadata(Choices[ChoiceIndex], FName(TEXT("CheckId")));
	if (!CheckId.IsNone() && CheckTable)
	{
		if (const FTCDialogueCheckDef* Def = CheckTable->FindCheck(CheckId))
		{
			FText LockReason;
			if (IsWhiteCheckLocked(*Def, RequesterId, LockReason))
			{
				UE_LOG(LogTCDialogue, Log, TEXT("[Dialogue] 选项 %d 仍处于锁态：%s"), ChoiceIndex, *LockReason.ToString());
				return false;
			}

			ITCRuleQueryService* Rules = TCGetRuleQueryService(this);
			if (!Rules)
			{
				UE_LOG(LogTCDialogue, Error, TEXT("[Dialogue] 规则查询服务缺失，无法结算检定"));
				return false;
			}

			FTCRollRequest Request;
			Request.RollerId = RequesterId;
			Request.CheckOrSkillTag = Def->SkillTag;
			Request.DC = Def->DC;
			Request.ContextSeedKey = FName(*FString::Printf(TEXT("Dialogue:%s:%d"), *CurrentDialogueId.ToString(), ChoiceIndex));

			const FTCRollResult Result = Rules->ExecuteDeterministicRoll(Request);

			ClientView.LastRoll = Result;
			ClientView.bHasLastRoll = true;

			if (Dialogue)
			{
				Dialogue->SetVariable(FName(TEXT("LastCheckSuccess")), FSUDSValue(Result.bSuccess));
				Dialogue->SetVariableInt(FName(TEXT("LastCheckTotal")), Result.FinalTotal);
			}

			if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
			{
				Ledger->RecordDialogueCheckAttempt(Def->CheckId, RequesterId, Result.FinalTotal - Result.ChosenDie, Result.bSuccess, Result.bSuccess);

				FTCWorldEvent Event;
				Event.EventTag = Result.bSuccess ? TCTags::WorldEvent::CheckPassed : TCTags::WorldEvent::CheckFailed;
				Event.PayloadName = Def->CheckId;
				Event.PayloadInt = Result.FinalTotal;
				Ledger->EmitWorldEvent(Event);
			}

			// 红色检定失败 -> 分支代价（可自动开战）
			if (!Result.bSuccess && Def->CheckType == ETCCheckType::Red && !Def->FailureEncounterId.IsNone())
			{
				if (ITCCombatTriggerService* CombatTrigger = TCGetCombatTriggerService(this))
				{
					CombatTrigger->TriggerEncounter(Def->FailureEncounterId, RequesterId, true);
				}
			}
		}
	}

	const bool bContinues = Dialogue->Choose(ChoiceIndex);
	if (!bContinues || Dialogue->IsEnded())
	{
		EndDialogue();
		return true;
	}

	RebuildView();
	return true;
}

bool UTCDialogueManagerSubsystem::ContinueDialogue(const FTCEntityId& RequesterId)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Client || !Dialogue)
	{
		return false;
	}

	if (!(RequesterId == DecisionOwner))
	{
		return false;
	}

	const bool bContinues = Dialogue->Continue();
	if (!bContinues || Dialogue->IsEnded())
	{
		EndDialogue();
		return true;
	}

	RebuildView();
	return true;
}

void UTCDialogueManagerSubsystem::EndDialogue()
{
	if (Dialogue)
	{
		UE_LOG(LogTCDialogue, Log, TEXT("[Dialogue] 结束对话 %s"), *CurrentDialogueId.ToString());
	}

	Dialogue = nullptr;
	ClientView.bIsActive = false;
	ClientView.Choices.Reset();
	OnViewUpdated.Broadcast(ClientView);
}

bool UTCDialogueManagerSubsystem::ResolveVariable(FName VariableName, FSUDSValue& OutValue)
{
	const FString Name = VariableName.ToString();

	UWorld* World = GetWorld();
	UTCWorldLedgerSubsystem* Ledger = World ? World->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr;
	ITCRuleQueryService* Rules = TCGetRuleQueryService(this);

	// Fact.<Key>
	if (Name.StartsWith(TEXT("Fact.")) && Ledger)
	{
		const FName FactKey(*Name.RightChop(5));
		OutValue = FSUDSValue(Ledger->GetFact(FactKey));
		return true;
	}

	// Skill.<Skill>
	if (Name.StartsWith(TEXT("Skill.")) && Rules)
	{
		const FName SkillName(*Name.RightChop(6));
		const FGameplayTag SkillTag = FGameplayTag::RequestGameplayTag(FName(*FString::Printf(TEXT("Skill.%s"), *SkillName.ToString())), false);
		if (SkillTag.IsValid())
		{
			TArray<FTCModifierBreakdown> Breakdown;
			OutValue = FSUDSValue(Rules->GetSkillModifier(DecisionOwner, SkillTag, Breakdown));
			return true;
		}
	}

	// Passive.<Skill>_<DC>
	if (Name.StartsWith(TEXT("Passive.")) && Rules)
	{
		FString Remainder = Name.RightChop(8);
		FString SkillPart;
		FString DcPart;
		if (Remainder.Split(TEXT("_"), &SkillPart, &DcPart))
		{
			const FGameplayTag SkillTag = FGameplayTag::RequestGameplayTag(FName(*FString::Printf(TEXT("Skill.%s"), *SkillPart)), false);
			if (SkillTag.IsValid())
			{
				const int32 PassiveScore = Rules->GetPassiveSkillScore(DecisionOwner, SkillTag);
				const int32 DC = FCString::Atoi(*DcPart);
				OutValue = FSUDSValue(PassiveScore >= DC);
				return true;
			}
		}
	}

	// Alert.<EntityId>
	if (Name.StartsWith(TEXT("Alert.")) && Ledger)
	{
		const FTCEntityId Entity(FName(*Name.RightChop(6)));
		OutValue = FSUDSValue(static_cast<int32>(Ledger->GetNPCAlertLevel(Entity)));
		return true;
	}

	// Item.<Container>.<Item>
	if (Name.StartsWith(TEXT("Item.")) && Ledger)
	{
		FString Remainder = Name.RightChop(5);
		FString ContainerPart;
		FString ItemPart;
		if (Remainder.Split(TEXT("."), &ContainerPart, &ItemPart))
		{
			OutValue = FSUDSValue(Ledger->GetItemCount(FName(*ContainerPart), FName(*ItemPart)));
			return true;
		}
	}

	return false;
}

FName UTCDialogueManagerSubsystem::GetSaveParticipantId() const
{
	return FName(TEXT("TCDialogue"));
}

bool UTCDialogueManagerSubsystem::ExportSaveSection(TSharedPtr<FJsonObject>& OutSection) const
{
	TSharedPtr<FJsonObject> Section = MakeShared<FJsonObject>();
	Section->SetStringField(TEXT("DialogueId"), CurrentDialogueId.ToString());
	Section->SetStringField(TEXT("DecisionOwner"), DecisionOwner.ToString());
	Section->SetBoolField(TEXT("bIsActive"), ClientView.bIsActive);

	if (Dialogue)
	{
		const FSUDSDialogueState State = Dialogue->GetSavedState();
		TSharedRef<FJsonObject> StateJson = MakeShared<FJsonObject>();
		if (FJsonObjectConverter::UStructToJsonObject(FSUDSDialogueState::StaticStruct(), &State, StateJson))
		{
			Section->SetObjectField(TEXT("SudsState"), StateJson);
		}
	}

	OutSection = Section;
	return true;
}

bool UTCDialogueManagerSubsystem::ImportSaveSection(const TSharedPtr<FJsonObject>& InSection)
{
	if (!InSection.IsValid())
	{
		return false;
	}

	FString DialogueId;
	FString DecisionOwnerString;
	InSection->TryGetStringField(TEXT("DialogueId"), DialogueId);
	InSection->TryGetStringField(TEXT("DecisionOwner"), DecisionOwnerString);

	CurrentDialogueId = FName(*DialogueId);
	DecisionOwner = FTCEntityId(FName(*DecisionOwnerString));

	const TSharedPtr<FJsonObject>* StateJson = nullptr;
	if (Dialogue && InSection->TryGetObjectField(TEXT("SudsState"), StateJson) && StateJson && StateJson->IsValid())
	{
		FSUDSDialogueState State;
		if (FJsonObjectConverter::JsonObjectToUStruct((*StateJson).ToSharedRef(), FSUDSDialogueState::StaticStruct(), &State))
		{
			Dialogue->RestoreSavedState(State);
			RebuildView();
		}
	}

	return true;
}
