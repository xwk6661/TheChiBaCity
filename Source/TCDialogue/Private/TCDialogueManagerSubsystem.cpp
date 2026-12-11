// Copyright TheChiBaCity. All Rights Reserved.

#include "TCDialogueManagerSubsystem.h"
#include "TCDialogueParticipantBridge.h"
#include "TCDialogueCheckTable.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCSaveSubsystem.h"
#include "TCServiceRegistry.h"
#include "TCGameplayTags.h"
#include "TCDeterministicRandom.h"
#include "TCLog.h"
#include "Engine/GameInstance.h"
#include "SUDSDialogue.h"
#include "SUDSScript.h"
#include "SUDSScriptEdge.h"
#include "SUDSValue.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace
{
	constexpr int32 MaxHistoryLines = 100;
	static const FName AssistHelp(TEXT("Help"));
	static const FName AssistGuidance(TEXT("Guidance"));

	FName NormalizeSkillTag(FName Skill)
	{
		if (Skill.IsNone())
		{
			return NAME_None;
		}

		const FString Raw = Skill.ToString();
		const FString Local = Raw.StartsWith(TEXT("Skill.")) ? Raw.RightChop(6) : Raw;
		return FName(*FString::Printf(TEXT("Skill.%s"), *Local));
	}

	struct FSkillVoiceProfile
	{
		const TCHAR* Name;
		const TCHAR* SkillName;
		FLinearColor Color;
	};

	const TMap<FName, FSkillVoiceProfile>& GetSkillVoiceProfiles()
	{
		static const TMap<FName, FSkillVoiceProfile> Profiles = {
			{ FName(TEXT("Skill.Athletics")), { TEXT("肌肉记忆"), TEXT("运动"), FLinearColor(0.85f, 0.35f, 0.30f, 1.f) } },
			{ FName(TEXT("Skill.Acrobatics")), { TEXT("平衡感"), TEXT("体操"), FLinearColor(0.45f, 0.80f, 0.55f, 1.f) } },
			{ FName(TEXT("Skill.SleightOfHand")), { TEXT("指尖"), TEXT("巧手"), FLinearColor(0.40f, 0.75f, 0.65f, 1.f) } },
			{ FName(TEXT("Skill.Stealth")), { TEXT("阴影"), TEXT("隐匿"), FLinearColor(0.35f, 0.45f, 0.60f, 1.f) } },
			{ FName(TEXT("Skill.Arcana")), { TEXT("符文低语"), TEXT("奥秘"), FLinearColor(0.60f, 0.45f, 0.90f, 1.f) } },
			{ FName(TEXT("Skill.History")), { TEXT("旧日回声"), TEXT("历史"), FLinearColor(0.70f, 0.60f, 0.40f, 1.f) } },
			{ FName(TEXT("Skill.Investigation")), { TEXT("细节癖"), TEXT("调查"), FLinearColor(0.55f, 0.65f, 0.85f, 1.f) } },
			{ FName(TEXT("Skill.Nature")), { TEXT("野性直觉"), TEXT("自然"), FLinearColor(0.40f, 0.70f, 0.40f, 1.f) } },
			{ FName(TEXT("Skill.Religion")), { TEXT("祷词"), TEXT("宗教"), FLinearColor(0.85f, 0.80f, 0.55f, 1.f) } },
			{ FName(TEXT("Skill.AnimalHandling")), { TEXT("兽语"), TEXT("驯兽"), FLinearColor(0.65f, 0.55f, 0.35f, 1.f) } },
			{ FName(TEXT("Skill.Insight")), { TEXT("读心"), TEXT("洞悉"), FLinearColor(0.50f, 0.70f, 0.95f, 1.f) } },
			{ FName(TEXT("Skill.Medicine")), { TEXT("脉搏"), TEXT("医药"), FLinearColor(0.85f, 0.90f, 0.90f, 1.f) } },
			{ FName(TEXT("Skill.Perception")), { TEXT("余光"), TEXT("察觉"), FLinearColor(0.90f, 0.75f, 0.35f, 1.f) } },
			{ FName(TEXT("Skill.Survival")), { TEXT("野外"), TEXT("生存"), FLinearColor(0.55f, 0.60f, 0.35f, 1.f) } },
			{ FName(TEXT("Skill.Deception")), { TEXT("面具"), TEXT("欺瞒"), FLinearColor(0.70f, 0.45f, 0.75f, 1.f) } },
			{ FName(TEXT("Skill.Intimidation")), { TEXT("压迫感"), TEXT("威吓"), FLinearColor(0.80f, 0.30f, 0.35f, 1.f) } },
			{ FName(TEXT("Skill.Performance")), { TEXT("舞台"), TEXT("表演"), FLinearColor(0.90f, 0.55f, 0.75f, 1.f) } },
			{ FName(TEXT("Skill.Persuasion")), { TEXT("分寸"), TEXT("游说"), FLinearColor(0.95f, 0.80f, 0.45f, 1.f) } }
		};
		return Profiles;
	}

	const TArray<FName>& GetSkillVoiceOrder()
	{
		static const TArray<FName> SkillOrder = {
			FName(TEXT("Skill.Athletics")), FName(TEXT("Skill.Acrobatics")), FName(TEXT("Skill.SleightOfHand")),
			FName(TEXT("Skill.Stealth")), FName(TEXT("Skill.Arcana")), FName(TEXT("Skill.History")),
			FName(TEXT("Skill.Investigation")), FName(TEXT("Skill.Nature")), FName(TEXT("Skill.Religion")),
			FName(TEXT("Skill.AnimalHandling")), FName(TEXT("Skill.Insight")), FName(TEXT("Skill.Medicine")),
			FName(TEXT("Skill.Perception")), FName(TEXT("Skill.Survival")), FName(TEXT("Skill.Deception")),
			FName(TEXT("Skill.Intimidation")), FName(TEXT("Skill.Performance")), FName(TEXT("Skill.Persuasion"))
		};
		return SkillOrder;
	}

	bool ResolveSkillVoice(FName SkillTag, FString& OutVoiceName, FLinearColor& OutColor)
	{
		if (const FSkillVoiceProfile* Found = GetSkillVoiceProfiles().Find(NormalizeSkillTag(SkillTag)))
		{
			OutVoiceName = Found->Name;
			OutColor = Found->Color;
			return true;
		}

		return false;
	}

	void BuildMindVoices(
		ITCRuleQueryService* Rules,
		const FTCEntityId& Owner,
		FName ActiveSkillTag,
		TArray<FTCDialogueVoiceVM>& OutVoices)
	{
		OutVoices.Reset();
		if (!Rules)
		{
			return;
		}

		for (const FName& SkillTagName : GetSkillVoiceOrder())
		{
			const FSkillVoiceProfile* Profile = GetSkillVoiceProfiles().Find(SkillTagName);
			const FGameplayTag SkillTag = FGameplayTag::RequestGameplayTag(SkillTagName, false);
			if (!Profile || !SkillTag.IsValid())
			{
				continue;
			}

			FTCDialogueVoiceVM Voice;
			Voice.SkillTag = SkillTagName;
			Voice.VoiceName = Profile->Name;
			Voice.SkillName = Profile->SkillName;
			Voice.PersonalityColor = Profile->Color;
			TArray<FTCModifierBreakdown> Breakdown;
			Voice.Modifier = Rules->GetSkillModifier(Owner, SkillTag, Breakdown);
			Voice.PassiveScore = Rules->GetPassiveSkillScore(Owner, SkillTag);
			Voice.bActive = (SkillTagName == ActiveSkillTag);
			OutVoices.Add(Voice);
		}

		OutVoices.Sort([](const FTCDialogueVoiceVM& A, const FTCDialogueVoiceVM& B)
		{
			if (A.PassiveScore != B.PassiveScore)
			{
				return A.PassiveScore > B.PassiveScore;
			}
			return A.SkillTag.LexicalLess(B.SkillTag);
		});
	}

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

	// FSUDSValue 是 union + TOptional 的非反射结构：FJsonObjectConverter 导不出任何字段，
	// 读回时整段 SudsState 解析失败、对话进度从未被恢复过。这里按类型显式展开。
	TSharedRef<FJsonValue> SudsValueToJson(const FSUDSValue& Value)
	{
		TSharedRef<FJsonObject> ValueJson = MakeShared<FJsonObject>();
		switch (Value.GetType())
		{
		case ESUDSValueType::Int:
			ValueJson->SetStringField(TEXT("Type"), TEXT("Int"));
			ValueJson->SetNumberField(TEXT("Value"), Value.GetIntValue());
			break;
		case ESUDSValueType::Float:
			ValueJson->SetStringField(TEXT("Type"), TEXT("Float"));
			ValueJson->SetNumberField(TEXT("Value"), Value.GetFloatValue());
			break;
		case ESUDSValueType::Boolean:
			ValueJson->SetStringField(TEXT("Type"), TEXT("Boolean"));
			ValueJson->SetBoolField(TEXT("Value"), Value.GetBooleanValue());
			break;
		case ESUDSValueType::Gender:
			ValueJson->SetStringField(TEXT("Type"), TEXT("Gender"));
			ValueJson->SetNumberField(TEXT("Value"), static_cast<int32>(Value.GetGenderValue()));
			break;
		case ESUDSValueType::Text:
			ValueJson->SetStringField(TEXT("Type"), TEXT("Text"));
			ValueJson->SetStringField(TEXT("Value"), Value.GetTextValue().ToString());
			break;
		case ESUDSValueType::Name:
			ValueJson->SetStringField(TEXT("Type"), TEXT("Name"));
			ValueJson->SetStringField(TEXT("Value"), Value.GetNameValue().ToString());
			break;
		case ESUDSValueType::Variable:
			ValueJson->SetStringField(TEXT("Type"), TEXT("Variable"));
			ValueJson->SetStringField(TEXT("Value"), Value.GetVariableNameValue().ToString());
			break;
		default:
			ValueJson->SetStringField(TEXT("Type"), TEXT("Empty"));
			break;
		}
		return MakeShared<FJsonValueObject>(ValueJson);
	}

	void JsonToSudsValue(const TSharedPtr<FJsonObject>& ValueJson, FSUDSValue& OutValue)
	{
		OutValue = FSUDSValue();
		if (!ValueJson.IsValid())
		{
			return;
		}

		FString Type;
		ValueJson->TryGetStringField(TEXT("Type"), Type);
		double NumberValue = 0.0;
		bool bBoolValue = false;
		FString TextValue;
		if (Type == TEXT("Int"))
		{
			ValueJson->TryGetNumberField(TEXT("Value"), NumberValue);
			OutValue = FSUDSValue(static_cast<int32>(NumberValue));
		}
		else if (Type == TEXT("Float"))
		{
			ValueJson->TryGetNumberField(TEXT("Value"), NumberValue);
			OutValue = FSUDSValue(static_cast<float>(NumberValue));
		}
		else if (Type == TEXT("Boolean"))
		{
			ValueJson->TryGetBoolField(TEXT("Value"), bBoolValue);
			OutValue = FSUDSValue(bBoolValue);
		}
		else if (Type == TEXT("Gender"))
		{
			ValueJson->TryGetNumberField(TEXT("Value"), NumberValue);
			OutValue = FSUDSValue(static_cast<ETextGender>(static_cast<int32>(NumberValue)));
		}
		else if (Type == TEXT("Text"))
		{
			ValueJson->TryGetStringField(TEXT("Value"), TextValue);
			OutValue = FSUDSValue(FText::FromString(TextValue));
		}
		else if (Type == TEXT("Name"))
		{
			ValueJson->TryGetStringField(TEXT("Value"), TextValue);
			OutValue = FSUDSValue(FName(*TextValue), false);
		}
		else if (Type == TEXT("Variable"))
		{
			ValueJson->TryGetStringField(TEXT("Value"), TextValue);
			OutValue = FSUDSValue(FName(*TextValue), true);
		}
	}

	TSharedRef<FJsonObject> SudsStateToJson(const FSUDSDialogueState& State)
	{
		TSharedRef<FJsonObject> StateJson = MakeShared<FJsonObject>();
		StateJson->SetStringField(TEXT("TextNodeID"), State.GetTextNodeID());

		TSharedRef<FJsonObject> VariablesJson = MakeShared<FJsonObject>();
		for (const TPair<FName, FSUDSValue>& Pair : State.GetVariables())
		{
			VariablesJson->SetField(Pair.Key.ToString(), SudsValueToJson(Pair.Value));
		}
		StateJson->SetObjectField(TEXT("Variables"), VariablesJson);

		TArray<TSharedPtr<FJsonValue>> ChoicesJson;
		for (const FString& Choice : State.GetChoicesTaken())
		{
			ChoicesJson.Add(MakeShared<FJsonValueString>(Choice));
		}
		StateJson->SetArrayField(TEXT("ChoicesTaken"), ChoicesJson);

		TArray<TSharedPtr<FJsonValue>> ReturnStackJson;
		for (const FString& GosubId : State.GetReturnStack())
		{
			ReturnStackJson.Add(MakeShared<FJsonValueString>(GosubId));
		}
		StateJson->SetArrayField(TEXT("ReturnStack"), ReturnStackJson);

		return StateJson;
	}

	TSharedPtr<FSUDSDialogueState> JsonToSudsState(const TSharedPtr<FJsonObject>& StateJson)
	{
		if (!StateJson.IsValid())
		{
			return nullptr;
		}

		FString NodeId;
		StateJson->TryGetStringField(TEXT("TextNodeID"), NodeId);

		TMap<FName, FSUDSValue> Variables;
		const TSharedPtr<FJsonObject>* VariablesJson = nullptr;
		if (StateJson->TryGetObjectField(TEXT("Variables"), VariablesJson) && VariablesJson && (*VariablesJson).IsValid())
		{
			for (TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*VariablesJson)->Values)
			{
				const TSharedPtr<FJsonObject>* ValueJson = nullptr;
				FSUDSValue Parsed;
				// 旧档里变量被导出成空字符串：按"未设置"处理，至少节点与已选项还能恢复
				if (Pair.Value.IsValid() && Pair.Value->TryGetObject(ValueJson) && ValueJson)
				{
					JsonToSudsValue(*ValueJson, Parsed);
				}
				Variables.Add(FName(*Pair.Key), Parsed);
			}
		}

		auto ReadStringArray = [&StateJson](const FString& FieldName, TArray<FString>& OutValues)
		{
			const TArray<TSharedPtr<FJsonValue>>* ArrayJson = nullptr;
			if (!StateJson->TryGetArrayField(FieldName, ArrayJson) || !ArrayJson)
			{
				return;
			}
			for (const TSharedPtr<FJsonValue>& Item : *ArrayJson)
			{
				FString Text;
				if (Item.IsValid() && Item->TryGetString(Text))
				{
					OutValues.Add(Text);
				}
			}
		};

		TArray<FString> ChoicesTaken;
		ReadStringArray(TEXT("ChoicesTaken"), ChoicesTaken);
		TArray<FString> ReturnStack;
		ReadStringArray(TEXT("ReturnStack"), ReturnStack);

		TSet<FString> ChoiceSet;
		for (const FString& Choice : ChoicesTaken)
		{
			ChoiceSet.Add(Choice);
		}

		return MakeShared<FSUDSDialogueState>(NodeId, Variables, ChoiceSet, ReturnStack);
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
	ClientView.LastRollSkillTag = NAME_None;
	ClientView.LastRollVoiceName.Reset();
	ClientView.LastRollVoiceColor = FLinearColor::White;
	ClientView.LastRollCheckType = ETCCheckType::White;
	ActiveAssists.Reset();

	Dialogue->Start();

	// 读档恢复：存档保存于本段对话进行中时，跳回保存时的节点（而不是从头开始）
	if (bHasPendingRestore && Dialogue && PendingRestoreState.IsValid()
		&& PendingRestoreDialogueId == DialogueId && PendingRestoreOwner.Id == InitiatorId.Id)
	{
		Dialogue->RestoreSavedState(*PendingRestoreState);
		bHasPendingRestore = false;
		PendingRestoreState.Reset();
		UE_LOG(LogTCDialogue, Log, TEXT("[Dialogue] 已恢复到存档时的对话节点：%s"), *DialogueId.ToString());
	}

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
	NewView.LastRollSkillTag = ClientView.LastRollSkillTag;
	NewView.LastRollVoiceName = ClientView.LastRollVoiceName;
	NewView.LastRollVoiceColor = ClientView.LastRollVoiceColor;
	NewView.LastRollCheckType = ClientView.LastRollCheckType;
	NewView.bHelpActive = ActiveAssists.Contains(AssistHelp);
	NewView.bGuidanceActive = ActiveAssists.Contains(AssistGuidance);

	const bool bIsPassiveLine = ReadSpeakerBoolMetadata(FName(TEXT("IsPassive")));
	ITCRuleQueryService* Rules = TCGetRuleQueryService(this);
	const FName PassiveSkillTag = NormalizeSkillTag(ReadSpeakerMetadata(FName(TEXT("Skill"))));
	const FName ActiveVoiceSkill = bIsPassiveLine
		? PassiveSkillTag
		: NormalizeSkillTag(ClientView.LastRollSkillTag);
	BuildMindVoices(Rules, DecisionOwner, ActiveVoiceSkill, NewView.MindVoices);
	FString VoiceName;
	FLinearColor VoiceColor = FLinearColor::White;
	ResolveSkillVoice(PassiveSkillTag, VoiceName, VoiceColor);
	const FName ExplicitVoiceName = ReadSpeakerMetadata(FName(TEXT("VoiceName")));
	if (!ExplicitVoiceName.IsNone())
	{
		VoiceName = ExplicitVoiceName.ToString();
	}
	const FName VoiceColorHex = ReadSpeakerMetadata(FName(TEXT("VoiceColor")));
	if (!VoiceColorHex.IsNone())
	{
		VoiceColor = ParseHexColor(VoiceColorHex);
	}
	const int32 PassiveDC = FCString::Atoi(*ReadSpeakerMetadata(FName(TEXT("PassiveDC"))).ToString());
	int32 PassiveScore = 0;
	if (bIsPassiveLine && Rules && !PassiveSkillTag.IsNone())
	{
		PassiveScore = Rules->GetPassiveSkillScore(DecisionOwner, FGameplayTag::RequestGameplayTag(PassiveSkillTag, false));
	}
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
				ResolveSkillVoice(ChoiceVM.SkillId, ChoiceVM.VoiceName, ChoiceVM.PersonalityColor);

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
			FTCDialogueLine NewLine;
			NewLine.SpeakerName = NewView.SpeakerName;
			NewLine.LineText = NewView.LineText;
			NewLine.bIsPassive = bIsPassiveLine;
			NewLine.VoiceColor = VoiceColor;
			NewLine.VoiceName = bIsPassiveLine ? VoiceName : FString();
			NewLine.SkillTag = bIsPassiveLine ? PassiveSkillTag : NAME_None;
			NewLine.PassiveDC = bIsPassiveLine ? PassiveDC : 0;
			NewLine.PassiveScore = bIsPassiveLine ? PassiveScore : 0;
			PushHistoryLine(NewLine);
		}
	}

	OnViewUpdated.Broadcast(ClientView);
}

void UTCDialogueManagerSubsystem::PushHistoryLine(const FTCDialogueLine& Line)
{
	ClientView.History.Add(Line);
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

	// 对话内"顺手牵羊"：复用角色自身的扒窃实现（巧手对抗被动察觉、失败升级警戒、再失败入战），
	// 这样对话与动作走同一套规则，不会出现"对话里能偷、菜单里偷不到"的两套逻辑。
	if (EventName == FName(TEXT("TC_Pickpocket")) && Arguments.Num() >= 1)
	{
		const FName TargetId = ExtractNameFromSUDSValue(Arguments[0]);
		AActor* TargetActor = nullptr;
		AActor* InteractorActor = nullptr;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (const ITCCombatant* Combatant = Cast<ITCCombatant>(*It))
			{
				if (Combatant->GetEntityId().Id == TargetId)
				{
					TargetActor = *It;
				}
				else if (Combatant->GetEntityId() == DecisionOwner)
				{
					InteractorActor = *It;
				}
			}
		}

		if (!TargetActor || !InteractorActor)
		{
			return;
		}

		// 与菜单交互同口径的接触距离（260cm），防止隔着半张地图"远程扒窃"
		if (FVector::Dist2D(TargetActor->GetActorLocation(), InteractorActor->GetActorLocation()) > 260.f)
		{
			if (ITCCombatFeedbackSink* Sink = TCGetCombatFeedbackSink(this))
			{
				Sink->PushCombatFeedback(NSLOCTEXT("TC", "PickpocketTooFar", "距离太远，够不到他的口袋"), true);
			}
			return;
		}

		ITCInteractable* Interactable = Cast<ITCInteractable>(TargetActor);
		UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>();
		if (!Interactable || !Ledger)
		{
			return;
		}

		const int32 KeyBefore = Ledger->GetItemCount(FName(TEXT("Player_Inventory")), FName(TEXT("Key_DockGate")));
		Interactable->Server_ExecuteAffordance(DecisionOwner, FName(TEXT("Pickpocket")));
		const int32 KeyAfter = Ledger->GetItemCount(FName(TEXT("Player_Inventory")), FName(TEXT("Key_DockGate")));

		if (ITCCombatFeedbackSink* Sink = TCGetCombatFeedbackSink(this))
		{
			Sink->PushCombatFeedback(KeyAfter > KeyBefore
				? NSLOCTEXT("TC", "PickpocketOk", "顺手摸走了他腰间的钥匙——他还在絮叨")
				: NSLOCTEXT("TC", "PickpocketBad", "他一把按住你的手腕：「手往哪儿放？」"),
				KeyAfter <= KeyBefore);
		}
		return;
	}

	if (EventName == FName(TEXT("TC_TriggerEncounter")) && Arguments.Num() >= 1)
	{
		const FName EncounterId = ExtractNameFromSUDSValue(Arguments[0]);
		if (ITCCombatTriggerService* CombatTrigger = TCGetCombatTriggerService(this))
		{
			UE_LOG(LogTCDialogue, Log, TEXT("[DialogueEvent] TriggerEncounter %s"), *EncounterId.ToString());
			// 由对话引发的遭遇不构成偷袭：双方都清楚要动手，任何一方都不受惊
			CombatTrigger->TriggerEncounter(EncounterId, DecisionOwner, false);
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

			// Guidance 附加 1d4 独立确定性子骰（确定性口径：同样派生自存档种子，换档换骰）
			if (Def->bAllowAssist && ActiveAssists.Contains(AssistGuidance))
			{
				int64 SaveSeed = 0;
				if (const UWorld* SeedWorld = GetWorld())
				{
					if (const UGameInstance* GameInstance = SeedWorld->GetGameInstance())
					{
						if (const UTCSaveSubsystem* SaveSubsystem = GameInstance->GetSubsystem<UTCSaveSubsystem>())
						{
							SaveSeed = SaveSubsystem->GetSaveSeed();
						}
					}
				}
				const int64 BaseSeed = FTCDeterministicRandom::MakeSeed(SaveSeed, RequesterId.DeterministicGuid, Request.ContextSeedKey);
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
			ClientView.LastRollSkillTag = Def->SkillTag.GetTagName();
			ClientView.LastRollCheckType = Def->CheckType;
			ResolveSkillVoice(ClientView.LastRollSkillTag,
				ClientView.LastRollVoiceName, ClientView.LastRollVoiceColor);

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
						// 红检定失败：守卫当面翻脸动手，不属于偷袭，任何一方都不受惊
					CombatTrigger->TriggerEncounter(Def->FailureEncounterId, RequesterId, false);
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
				UE_LOG(LogTCDialogue, Verbose, TEXT("[Dialogue] %s 被动 %d >= DC %d -> %s（决策者 %s）"),
					*VariableName.ToString(), PassiveScore, DC,
					PassiveScore >= DC ? TEXT("通过") : TEXT("未通过"),
					*DecisionOwner.ToString());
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
		Section->SetObjectField(TEXT("SudsState"), SudsStateToJson(State));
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
	bool bWasActive = false;
	InSection->TryGetStringField(TEXT("DialogueId"), DialogueId);
	InSection->TryGetStringField(TEXT("DecisionOwner"), DecisionOwnerString);
	InSection->TryGetBoolField(TEXT("bIsActive"), bWasActive);

	const FName SavedDialogueId = FName(*DialogueId);
	const FTCEntityId SavedOwner = FTCEntityId(FName(*DecisionOwnerString));

	// 解析保存时的 SUDS 进度（只有保存于对话进行中才存在）
	TSharedPtr<FSUDSDialogueState> SavedState;
	const TSharedPtr<FJsonObject>* StateJson = nullptr;
	if (InSection->TryGetObjectField(TEXT("SudsState"), StateJson) && StateJson && (*StateJson).IsValid())
	{
		SavedState = JsonToSudsState(*StateJson);
	}

	// 存档里没有进行中的对话，而当前正开着一段（读的是对话开始前的档）：关闭它，避免对话与回滚后的账本对不上
	if (!bWasActive || !SavedState.IsValid() || SavedDialogueId.IsNone())
	{
		bHasPendingRestore = false;
		PendingRestoreState.Reset();
		if (Dialogue)
		{
			EndDialogue();
		}
		return true;
	}

	if (Dialogue && CurrentDialogueId == SavedDialogueId)
	{
		// 同一段对话仍开着（同局读档）：直接恢复到保存时的节点
		DecisionOwner = SavedOwner;
		Dialogue->RestoreSavedState(*SavedState);
		RebuildView();
		return true;
	}

	// 读档时通常没有打开的对话：暂存进度，等同一段对话由同一发起者再次开始时跳回当时节点。
	// 旧实现在这里要求 Dialogue 非空，而读档时它恒为空，SudsState 从未被恢复过。
	bHasPendingRestore = true;
	PendingRestoreDialogueId = SavedDialogueId;
	PendingRestoreOwner = SavedOwner;
	PendingRestoreState = SavedState;
	UE_LOG(LogTCDialogue, Log, TEXT("[Dialogue] 读档暂存对话进度：%s（再次开始时恢复）"), *SavedDialogueId.ToString());
	return true;
}
