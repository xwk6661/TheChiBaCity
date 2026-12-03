// Copyright TheChiBaCity. All Rights Reserved.

#include "TCDialogueParticipantBridge.h"
#include "TCDialogueManagerSubsystem.h"
#include "SUDSDialogue.h"
#include "SUDSValue.h"
#include "TCLog.h"

void UTCDialogueParticipantBridge::Initialize(UTCDialogueManagerSubsystem* InManager)
{
	Manager = InManager;
}

void UTCDialogueParticipantBridge::OnDialogueVariableRequested_Implementation(USUDSDialogue* Dialogue, FName VariableName)
{
	UTCDialogueManagerSubsystem* ManagerPtr = Manager.Get();
	if (!Dialogue || !ManagerPtr)
	{
		return;
	}

	FSUDSValue Value;
	if (ManagerPtr->ResolveVariable(VariableName, Value))
	{
		Dialogue->SetVariable(VariableName, Value);
	}
	else
	{
		UE_LOG(LogTCDialogue, Verbose, TEXT("[Dialogue] 变量 %s 无注入来源，走 SUDS 默认值"), *VariableName.ToString());
	}
}

void UTCDialogueParticipantBridge::OnDialogueSpeakerLine_Implementation(USUDSDialogue* Dialogue)
{
	// 台词切换时由 Manager 在 RebuildView 中统一刷新视图；此处保留钩子供 M4 插话优先级使用。
}

void UTCDialogueParticipantBridge::OnDialogueEvent_Implementation(USUDSDialogue* Dialogue, FName EventName, const TArray<FSUDSValue>& Arguments)
{
	UE_LOG(LogTCDialogue, Log, TEXT("[Dialogue] 事件 %s（参数 %d 个）"), *EventName.ToString(), Arguments.Num());
	if (UTCDialogueManagerSubsystem* ManagerPtr = Manager.Get())
	{
		ManagerPtr->HandleDialogueEvent(EventName, Arguments);
	}
}

int UTCDialogueParticipantBridge::GetDialogueParticipantPriority_Implementation() const
{
	return 10;
}
