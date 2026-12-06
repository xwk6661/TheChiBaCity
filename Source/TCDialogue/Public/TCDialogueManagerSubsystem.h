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

	/** 仅 Server：按资产路径加载并开始一段对话 */
	bool StartDialogueByPath(const FString& ScriptAssetPath, FName DialogueId, const FTCEntityId& SpeakerId, const FTCEntityId& InitiatorId);

	/** 仅 Server：决策者提交选项（白/红检定在此结算） */
	bool SelectChoice(int32 ChoiceIndex, const FTCEntityId& RequesterId);

	/** 仅 Server：推进无分支台词 */
	bool ContinueDialogue(const FTCEntityId& RequesterId);

	void EndDialogue();

	const FTCDialogueClientView& GetClientView() const { return ClientView; }

	bool IsDialogueActive() const { return ClientView.bIsActive; }

	/** 对话决策者（发起对话的小队角色）；选择 / 推进 / 结束 / 辅助只允许它的操控者执行 */
	bool IsDecisionOwner(const FTCEntityId& CharacterId) const { return DecisionOwner.IsValid() && DecisionOwner == CharacterId; }

	FTCEntityId GetDecisionOwner() const { return DecisionOwner; }

	/** 仅 Server：开关检定前辅助（Help / Guidance） */
	bool ToggleAssist(FName AssistId, const FTCEntityId& RequesterId);

	bool HasAssist(FName AssistId) const { return ActiveAssists.Contains(AssistId); }

	/** 供参与者桥按前缀注入变量 */
	bool ResolveVariable(FName VariableName, FSUDSValue& OutValue);

	/** 供参与者桥分发 [event Name Args...] */
	void HandleDialogueEvent(FName EventName, const TArray<FSUDSValue>& Arguments);

	/** 辅助：从 FName/String 构造颜色 */
	static FLinearColor ParseHexColor(FName HexName);

	FTCOnDialogueViewUpdated OnViewUpdated;

	// ---- ITCSaveParticipant ----
	virtual FName GetSaveParticipantId() const override;
	virtual bool ExportSaveSection(TSharedPtr<FJsonObject>& OutSection) const override;
	virtual bool ImportSaveSection(const TSharedPtr<FJsonObject>& InSection) override;

private:
	void RebuildView();

	void PushHistoryLine(const FText& Speaker, const FText& Line, bool bIsPassive, const FLinearColor& VoiceColor = FLinearColor::White);

	FName ReadChoiceMetadata(int32 ChoiceIndex, FName Key) const;

	FName ReadSpeakerMetadata(FName Key) const;

	bool ReadSpeakerBoolMetadata(FName Key) const;

	int32 ComputeSuccessChancePct(int32 TotalBonus, int32 DC, ETCAdvantageMode AdvMode) const;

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

	/** 当前轮待叠加的桌游辅助（Help / Guidance），结算一次检定后清空 */
	TSet<FName> ActiveAssists;

	/** 各白色检定曾使用过的辅助（用于第 4 条解锁通道） */
	TMap<FName, TSet<FName>> UsedAssistsByCheck;

	/**
	 * 读档恢复：存档保存于对话进行中时暂存的 SUDS 进度。
	 * 读档时通常没有打开的对话，故先暂存，等同一段对话由同一发起者再次开始时跳回当时节点。
	 */
	bool bHasPendingRestore = false;
	FName PendingRestoreDialogueId;
	FTCEntityId PendingRestoreOwner;
	TSharedPtr<struct FSUDSDialogueState> PendingRestoreState;
};
