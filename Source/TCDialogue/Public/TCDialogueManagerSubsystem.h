// Copyright TheChiBaCity. All Rights Reserved.
// 服务端 SUDS 桥：白/红检定拦截、观战视图、历史滚动、Fail-Forward。

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TCCoreTypes.h"
#include "TCInterfaces.h"
#include "TCDialogueTypes.h"
#include "TCDialogueManagerSubsystem.generated.h"

class USUDSDialogue;
class USUDSScript;
class UTCDialogueCheckTable;
class UTCDialogueParticipantBridge;
struct FSUDSValue;

DECLARE_MULTICAST_DELEGATE_OneParam(FTCOnDialogueViewUpdated, const FTCDialogueClientView& /*View*/);

UCLASS()
class TCDIALOGUE_API UTCDialogueManagerSubsystem : public UWorldSubsystem, public ITCSaveParticipant
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	virtual void Deinitialize() override;

	void RegisterCheckTable(UTCDialogueCheckTable* InTable);

	/** 仅 Server：开始一段对话 */
	bool StartDialogue(USUDSScript* Script, FName DialogueId, const FTCEntityId& SpeakerId, const FTCEntityId& InitiatorId);

	/** 仅 Server：决策者提交选项（白/红检定在此结算） */
	bool SelectChoice(int32 ChoiceIndex, const FTCEntityId& RequesterId);

	/** 仅 Server：推进无分支台词 */
	bool ContinueDialogue(const FTCEntityId& RequesterId);

	void EndDialogue();

	const FTCDialogueClientView& GetClientView() const { return ClientView; }

	bool IsDialogueActive() const { return ClientView.bIsActive; }

	/** 供参与者桥按前缀注入变量 */
	bool ResolveVariable(FName VariableName, FSUDSValue& OutValue);

	FTCOnDialogueViewUpdated OnViewUpdated;

	// ---- ITCSaveParticipant ----
	virtual FName GetSaveParticipantId() const override;
	virtual bool ExportSaveSection(TSharedPtr<FJsonObject>& OutSection) const override;
	virtual bool ImportSaveSection(const TSharedPtr<FJsonObject>& InSection) override;

private:
	void RebuildView();

	void PushHistoryLine(const FText& Speaker, const FText& Line, bool bIsPassive);

	FName ReadChoiceMetadata(const struct FSUDSScriptEdge& Edge, FName Key) const;

	int32 ComputeSuccessChancePct(int32 TotalBonus, int32 DC) const;

	bool IsWhiteCheckLocked(const FTCDialogueCheckDef& Def, const FTCEntityId& RequesterId, FText& OutReason) const;

	UPROPERTY()
	TObjectPtr<USUDSDialogue> Dialogue;

	UPROPERTY()
	TObjectPtr<UTCDialogueParticipantBridge> ParticipantBridge;

	UPROPERTY()
	TObjectPtr<UTCDialogueCheckTable> CheckTable;

	FTCDialogueClientView ClientView;

	FTCEntityId DecisionOwner;

	FName CurrentDialogueId;
};
