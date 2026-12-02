// Copyright TheChiBaCity. All Rights Reserved.
// SUDS 参与者桥：按前缀懒注入世界状态（Fact./Skill./Passive./Bg./Persona./Alert./Item./Quest.）。
// 只读注入，不写世界真相；世界真相唯一源是 TCWorldLedgerSubsystem。

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "SUDSParticipant.h"
#include "TCDialogueParticipantBridge.generated.h"

class UTCDialogueManagerSubsystem;
class USUDSDialogue;

UCLASS()
class TCDIALOGUE_API UTCDialogueParticipantBridge : public UObject, public ISUDSParticipant
{
	GENERATED_BODY()

public:
	void Initialize(UTCDialogueManagerSubsystem* InManager);

	virtual void OnDialogueVariableRequested_Implementation(USUDSDialogue* Dialogue, FName VariableName) override;

	virtual void OnDialogueSpeakerLine_Implementation(USUDSDialogue* Dialogue) override;

	virtual void OnDialogueEvent_Implementation(USUDSDialogue* Dialogue, FName EventName, const TArray<FSUDSValue>& Arguments) override;

	virtual int GetDialogueParticipantPriority_Implementation() const override;

private:
	TWeakObjectPtr<UTCDialogueManagerSubsystem> Manager;
};
