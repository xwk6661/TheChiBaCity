// Copyright TheChiBaCity. All Rights Reserved.

#include "TCDialogueManagerSubsystem.h"
#include "TCDialogueParticipantBridge.h"
#include "TCDialogueCheckTable.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCServiceRegistry.h"
#include "TCGameplayTags.h"
#include "TCDeterministicRandom.h"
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
	static const FName AssistHelp(TEXT("Help"));
	static const FName AssistGuidance(TEXT("Guidance"));

	FName ExtractNameFromSUDSValue(const FSUDSValue& Value)
	{
		switch (Value.GetType())
		{
		case ESUDSValueType::Name:
			return Value.GetNameValue();
		case ESUDSValueType::Text:
			return FName(*Value.GetTextValue().ToString());
		case ESUDSValueType::Int:
			return FName(*FString::FromInt(Value.GetIntValue()));
		default:
			return NAME_None;
		}
	}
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

	// 自动加载检定表资产；若尚未烘焙资产则构造默认垂直切片检定表兜底
	if (!CheckTable)
	{
		CheckTable = LoadObject<UTCDialogueCheckTable>(nullptr, TEXT("/Game/Dialogue/DT_Checks_VS.DT_Checks_VS"));
	}
	if (!CheckTable)
	{
		UTCDialogueCheckTable* FallbackTable = NewObject<UTCDialogueCheckTable>(this, TEXT("FallbackVSCheckTable"));

		FTCDialogueCheckDef Persuade;
		Persuade.CheckId = FName(TEXT("Persuade_DockGate"));
		Persuade.CheckType = ETCCheckType::White;
		Persuade.SkillTag = TCTags::Skill::Persuasion;
		Persuade.DC = 12;
		Persuade.UnlockFact = FName(TEXT("Clue_DockLedger"));
		Persuade.bAllowAssist = true;
		FallbackTable->Checks.Add(Persuade.CheckId, Persuade);

		FTCDialogueCheckDef Intimidate;
		Intimidate.CheckId = FName(TEXT("Intimidate_DockGate"));
		Intimidate.CheckType = ETCCheckType::Red;
		Intimidate.SkillTag = TCTags::Skill::Intimidation;
		Intimidate.DC = 14;
		Intimidate.bAllowAssist = true;
		Intimidate.FailureEncounterId = FName(TEXT("Enc_VS_DockGate"));
		FallbackTable->Checks.Add(Intimidate.CheckId, Intimidate);

		CheckTable = FallbackTable;
	}

	if (UTCServiceRegistry* Registry = GetWorld() ? GetWorld()->GetSubsystem<UTCServiceRegistry>() : nullptr)
	{
		Registry->RegisterService(TCServiceKeys::DialogueManager, this);
	}

	UE_LOG(LogTCDialogue, Log, TEXT("[Dialogue] 初始化完成（SUDS 桥就绪，检定表条目 %d）"),
		CheckTable ? CheckTable->Checks.Num() : 0);
}

void UTCDialogueManagerSubsystem::Deinitialize()
{
	if (UTCServiceRegistry* Registry = GetWorld() ? GetWorld()->GetSubsystem<UTCServiceRegistry>() : nullptr)
	{
		Registry->UnregisterService(TCServiceKeys::DialogueManager, this);
	}

	Dialogue = nullptr;
	ParticipantBridge = nullptr;
	ActiveAssists.Reset();
	UsedAssistsByCheck.Reset();
	Super::Deinitialize();
}

void UTCDialogueManagerSubsystem::RegisterCheckTable(UTCDialogueCheckTable* InTable)
{
	CheckTable = InTable;
}

bool UTCDialogueManagerSubsystem::StartDialogueByPath(const FString& ScriptAssetPath, FName DialogueId, const FTCEntityId& SpeakerId, const FTCEntityId& InitiatorId)
{
	USUDSScript* Script = !ScriptAssetPath.IsEmpty() ? LoadObject<USUDSScript>(nullptr, *ScriptAssetPath) : nullptr;
	return StartDialogue(Script, DialogueId, SpeakerId, InitiatorId);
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
	ActiveAssists.Reset();

	Dialogue->Start();

	UE_LOG(LogTCDialogue, Log, TEXT("[Dialogue] 开始对话 %s（发起者 %s，说话者 %s）"),
		*DialogueId.ToString(), *InitiatorId.ToString(), *SpeakerId.ToString());

	RebuildView();
	return true;
}

FName UTCDialogueManagerSubsystem::ReadChoiceMetadata(int32 ChoiceIndex, FName Key) const
{
	if (!Dialogue)
	{
		return NAME_None;
	}

	return ExtractNameFromSUDSValue(Dialogue->GetChoiceUserMetadata(ChoiceIndex, Key));
}

FName UTCDialogueManagerSubsystem::ReadSpeakerMetadata(FName Key) const
{
	if (!Dialogue)
	{
		return NAME_None;
	}

	return ExtractNameFromSUDSValue(Dialogue->GetSpeakerLineUserMetadata(Key));
}

bool UTCDialogueManagerSubsystem::ReadSpeakerBoolMetadata(FName Key) const
{
	if (!Dialogue)
	{
		return false;
	}

	const FSUDSValue Value = Dialogue->GetSpeakerLineUserMetadata(Key);
	return Value.GetType() == ESUDSValueType::Boolean && Value.GetBooleanValue();
}

FLinearColor UTCDialogueManagerSubsystem::ParseHexColor(FName HexName)
{
	if (HexName.IsNone())
	{
		return FLinearColor::White;
	}

	FString Hex = HexName.ToString();
	if (!Hex.StartsWith(TEXT("#")))
	{
		Hex = TEXT("#") + Hex;
	}
	return FLinearColor::FromSRGBColor(FColor::FromHex(Hex));
}

int32 UTCDialogueManagerSubsystem::ComputeSuccessChancePct(int32 TotalBonus, int32 DC, ETCAdvantageMode AdvMode) const
{
	// 5e d20：需要骰面 >= DC - Bonus（自然 20 恒成功、自然 1 恒失败）
	const int32 Needed = DC - TotalBonus;
	const int32 SuccessFaces = FMath::Clamp(21 - Needed, 1, 19);
	const float SingleProb = static_cast<float>(SuccessFaces) / 20.f;

	float FinalProb = SingleProb;
	if (AdvMode == ETCAdvantageMode::Advantage)
	{
		FinalProb = 1.f - FMath::Square(1.f - SingleProb);
	}
	else if (AdvMode == ETCAdvantageMode::Disadvantage)
	{
		FinalProb = FMath::Square(SingleProb);
	}

	return FMath::Clamp(FMath::RoundToInt(FinalProb * 100.f), 5, 95);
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
	if (!Entry || Entry->AttemptCount == 0)
	{
		return false;
	}

	// 解锁通道 1：显式/已通过标记
	if (Entry->bUnlocked || Entry->bPassed)
	{
		return false;
	}

	// 解锁通道 2：获得指定线索/证物（UnlockFact）
	if (!Def.UnlockFact.IsNone() && Ledger->GetFact(Def.UnlockFact) > 0)
	{
		return false;
	}

	// 解锁通道 3：关联技能加值提升（含升级或穿戴提供正修正的装备）
	if (ITCRuleQueryService* Rules = TCGetRuleQueryService(this))
	{
		TArray<FTCModifierBreakdown> Breakdown;
		const int32 CurrentMod = Rules->GetSkillModifier(RequesterId, Def.SkillTag, Breakdown);
		if (CurrentMod > Entry->LastAttemptSkillRank)
		{
			return false;
		}
	}

	// 解锁通道 4：引入了此前未在该检定上使用过的新辅助（Help / Guidance）
	if (Def.bAllowAssist && ActiveAssists.Num() > 0)
	{
		const TSet<FName>* PreviouslyUsed = UsedAssistsByCheck.Find(Def.CheckId);
		for (const FName AssistId : ActiveAssists)
		{
			if (!PreviouslyUsed || !PreviouslyUsed->Contains(AssistId))
			{
				return false;
			}
		}
	}

	OutReason = FText::Format(
		NSLOCTEXT("TC", "WhiteCheckLocked", "锁定：需线索({0})、更高{1}加值或队友辅助（DC {2}）"),
		Def.UnlockFact.IsNone() ? NSLOCTEXT("TC", "NoFact", "新线索") : FText::FromName(Def.UnlockFact),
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
	NewView.LastRoll = ClientView.LastRoll;
	NewView.bHasLastRoll = ClientView.bHasLastRoll;
	NewView.bHelpActive = ActiveAssists.Contains(AssistHelp);
	NewView.bGuidanceActive = ActiveAssists.Contains(AssistGuidance);

	const bool bIsPassiveLine = ReadSpeakerBoolMetadata(FName(TEXT("IsPassive")));
	const FLinearColor VoiceColor = ParseHexColor(ReadSpeakerMetadata(FName(TEXT("VoiceColor"))));

	ITCRuleQueryService* Rules = TCGetRuleQueryService(this);
	const TArray<FSUDSScriptEdge>& Choices = Dialogue->GetChoices();

	UE_LOG(LogTCDialogue, Log, TEXT("[Dialogue] 视图重建：选项 %d 个（台词「%s」）"),
		Choices.Num(), *NewView.LineText.ToString().Left(24));

	for (int32 Index = 0; Index < Choices.Num(); ++Index)
	{
		FTCDialogueChoiceVM ChoiceVM;
		ChoiceVM.ChoiceIndex = Index;
		ChoiceVM.DisplayText = Dialogue->GetChoiceText(Index);
		ChoiceVM.bIsImplicitContinue = ChoiceVM.DisplayText.IsEmpty();
		UE_LOG(LogTCDialogue, Log, TEXT("[Dialogue]   选项 %d：「%s」%s"), Index, *ChoiceVM.DisplayText.ToString(),
			ChoiceVM.bIsImplicitContinue ? TEXT("（隐式继续）") : TEXT(""));

		const FName CheckId = ReadChoiceMetadata(Index, FName(TEXT("CheckId")));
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

				ETCAdvantageMode PreviewAdv = ETCAdvantageMode::Normal;
				if (Def->bAllowAssist)
				{
					if (ActiveAssists.Contains(AssistHelp))
					{
						PreviewAdv = ETCAdvantageMode::Advantage;
						FTCModifierBreakdown HelpEntry(NSLOCTEXT("TC", "AssistHelp", "队友协助 Help"), 0);
						HelpEntry.bGrantsAdvantage = true;
						Breakdown.Add(HelpEntry);
					}
					if (ActiveAssists.Contains(AssistGuidance))
					{
						TotalBonus += 2; // 期望展示 +1d4 (~2.5)
						Breakdown.Add(FTCModifierBreakdown(NSLOCTEXT("TC", "AssistGuidance", "神导术 Guidance (+1d4)"), 2));
					}
				}

				ChoiceVM.Breakdown = Breakdown;
				ChoiceVM.SuccessChancePct = static_cast<float>(ComputeSuccessChancePct(TotalBonus, Def->DC, PreviewAdv));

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
			PushHistoryLine(NewView.SpeakerName, NewView.LineText, bIsPassiveLine, VoiceColor);
		}
	}

	OnViewUpdated.Broadcast(ClientView);
}

void UTCDialogueManagerSubsystem::PushHistoryLine(const FText& Speaker, const FText& Line, bool bIsPassive, const FLinearColor& VoiceColor)
{
	FTCDialogueLine HistoryLine;
	HistoryLine.SpeakerName = Speaker;
	HistoryLine.LineText = Line;
	HistoryLine.bIsPassive = bIsPassive;
	HistoryLine.VoiceColor = VoiceColor;

	ClientView.History.Add(HistoryLine);
	if (ClientView.History.Num() > MaxHistoryLines)
	{
		ClientView.History.RemoveAt(0, ClientView.History.Num() - MaxHistoryLines);
	}
}

bool UTCDialogueManagerSubsystem::ToggleAssist(FName AssistId, const FTCEntityId& RequesterId)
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

	if (AssistId != AssistHelp && AssistId != AssistGuidance)
	{
		return false;
	}

	if (ActiveAssists.Contains(AssistId))
	{
		ActiveAssists.Remove(AssistId);
	}
	else
	{
		ActiveAssists.Add(AssistId);
	}

	RebuildView();
	return true;
}

void UTCDialogueManagerSubsystem::HandleDialogueEvent(FName EventName, const TArray<FSUDSValue>& Arguments)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Client)
	{
		return;
	}

	if (EventName == FName(TEXT("TC_SetFact")) && Arguments.Num() >= 2)
	{
		const FName FactKey = ExtractNameFromSUDSValue(Arguments[0]);
		const int32 FactValue = Arguments[1].GetType() == ESUDSValueType::Int
			? Arguments[1].GetIntValue()
			: (Arguments[1].GetType() == ESUDSValueType::Boolean ? (Arguments[1].GetBooleanValue() ? 1 : 0) : 1);

		if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
		{
			Ledger->SetFact(FactKey, FactValue);
			UE_LOG(LogTCDialogue, Log, TEXT("[DialogueEvent] SetFact %s = %d"), *FactKey.ToString(), FactValue);
		}
		return;
	}

	if (EventName == FName(TEXT("TC_UnlockCheck")) && Arguments.Num() >= 1)
	{
		const FName CheckId = ExtractNameFromSUDSValue(Arguments[0]);
		if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
		{
			Ledger->RecordDialogueCheckAttempt(CheckId, DecisionOwner, 0, false, true);
			UE_LOG(LogTCDialogue, Log, TEXT("[DialogueEvent] UnlockCheck %s"), *CheckId.ToString());
		}
		return;
	}

	if (EventName == FName(TEXT("TC_TriggerEncounter")) && Arguments.Num() >= 1)
	{
		const FName EncounterId = ExtractNameFromSUDSValue(Arguments[0]);
		if (ITCCombatTriggerService* CombatTrigger = TCGetCombatTriggerService(this))
		{
			UE_LOG(LogTCDialogue, Log, TEXT("[DialogueEvent] TriggerEncounter %s"), *EncounterId.ToString());
			CombatTrigger->TriggerEncounter(EncounterId, DecisionOwner, true);
		}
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

	const FName CheckId = ReadChoiceMetadata(ChoiceIndex, FName(TEXT("CheckId")));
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
			Request.ContextSeedKey = FName(*FString::Printf(TEXT("Dialogue:%s:%s"), *CurrentDialogueId.ToString(), *CheckId.ToString()));

			if (Def->bAllowAssist)
			{
				if (ActiveAssists.Contains(AssistHelp))
				{
					Request.BaseAdvMode = ETCAdvantageMode::Advantage;
					Request.AssistIds.Add(AssistHelp);
				}
				if (ActiveAssists.Contains(AssistGuidance))
				{
					Request.AssistIds.Add(AssistGuidance);
				}
			}

			FTCRollResult Result = Rules->ExecuteDeterministicRoll(Request);

			// Guidance 附加 1d4 独立确定性子骰
			if (Def->bAllowAssist && ActiveAssists.Contains(AssistGuidance))
			{
				const int64 BaseSeed = FTCDeterministicRandom::MakeSeed(0, RequesterId.DeterministicGuid, Request.ContextSeedKey);
				const int64 GuidanceSeed = FTCDeterministicRandom::DeriveSubSeed(BaseSeed, AssistGuidance);
				const int32 GuidanceDie = FTCDeterministicRandom::RollDie(4, GuidanceSeed);
				Result.BonusDieTotal += GuidanceDie;
				Result.FinalTotal += GuidanceDie;
				Result.bSuccess = Result.bCritSuccess || (!Result.bCritFail && Result.FinalTotal >= Result.DC);
				Result.Breakdown.Add(FTCModifierBreakdown(
					FText::Format(NSLOCTEXT("TC", "GuidanceRoll", "Guidance 1d4 (+{0})"), FText::AsNumber(GuidanceDie)),
					GuidanceDie));
			}

			// 记录本次使用过的辅助，供白色检定防重复刷辅助锁态判定
			TSet<FName>& UsedSet = UsedAssistsByCheck.FindOrAdd(Def->CheckId);
			for (const FName AssistId : Request.AssistIds)
			{
				UsedSet.Add(AssistId);
			}
			ActiveAssists.Reset();

			ClientView.LastRoll = Result;
			ClientView.bHasLastRoll = true;

			if (Dialogue)
			{
				Dialogue->SetVariable(FName(TEXT("LastCheckSuccess")), FSUDSValue(Result.bSuccess));
				Dialogue->SetVariableInt(FName(TEXT("LastCheckTotal")), Result.FinalTotal);
			}

			if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
			{
				const int32 SkillRankSnapshot = Result.TotalBonus;
				Ledger->RecordDialogueCheckAttempt(Def->CheckId, RequesterId, SkillRankSnapshot, Result.bSuccess, Result.bSuccess);

				FTCWorldEvent Event;
				Event.EventTag = Result.bSuccess ? TCTags::WorldEvent::CheckPassed : TCTags::WorldEvent::CheckFailed;
				Event.PayloadName = Def->CheckId;
				Event.PayloadInt = Result.FinalTotal;
				Ledger->EmitWorldEvent(Event);
			}

			// 红色检定失败兜底（若剧本未用 [event TC_TriggerEncounter] 显式触发，此处仍可兜底开战）
			if (!Result.bSuccess && Def->CheckType == ETCCheckType::Red && !Def->FailureEncounterId.IsNone())
			{
				if (ITCCombatTriggerService* CombatTrigger = TCGetCombatTriggerService(this))
				{
					if (!CombatTrigger->IsEntityInCombat(RequesterId))
					{
						CombatTrigger->TriggerEncounter(Def->FailureEncounterId, RequesterId, true);
					}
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
	ActiveAssists.Reset();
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
