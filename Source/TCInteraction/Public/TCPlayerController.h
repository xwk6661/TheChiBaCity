// Copyright TheChiBaCity. All Rights Reserved.
// 玩家控制器：EnhancedInput 单通道 + Server RPC 意图入口 + 实时战斗悬停预测（所有权威校验在 Server 侧）。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "TCCoreTypes.h"
#include "TCPlayerController.generated.h"

class UInputAction;
class UInputMappingContext;
class ATCCharacterBase;
class ATCCameraRigActor;
struct FInputActionValue;

DECLARE_MULTICAST_DELEGATE_ThreeParams(FTCOnVerbMenuRequested, FTCEntityId /*TargetId*/, FText /*DisplayTitle*/, TArray<FTCAffordanceOption> /*Options*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FTCOnLootContainerRequested, FName /*ContainerId*/, FText /*DisplayTitle*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FTCOnChoiceHotkeyPressed, int32 /*ChoiceIdx*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FTCOnCombatHotbarHotkeyPressed, int32 /*SlotIdx*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FTCOnToggleModalRequested, FName /*ModalName*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FTCOnAttackTargetingChanged, bool /*bEnabled*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FTCOnSelectedCombatAbilityChanged, FName /*AbilityId*/);

UCLASS()
class TCINTERACTION_API ATCPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ATCPlayerController();

	virtual void BeginPlay() override;

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void SetupInputComponent() override;

	virtual void OnPossess(APawn* InPawn) override;

	virtual void PlayerTick(float DeltaTime) override;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "TC|Player")
	int32 PlayerIndex = 0;

	FTCOnVerbMenuRequested OnVerbMenuRequested;
	FTCOnLootContainerRequested OnLootContainerRequested;
	FTCOnChoiceHotkeyPressed OnChoiceHotkeyPressed;
	FTCOnCombatHotbarHotkeyPressed OnCombatHotbarHotkeyPressed;
	FTCOnToggleModalRequested OnToggleModalRequested;
	FSimpleMulticastDelegate OnEscapePressed;
	FTCOnAttackTargetingChanged OnAttackTargetingChanged;
	FTCOnSelectedCombatAbilityChanged OnSelectedCombatAbilityChanged;
	FSimpleMulticastDelegate OnPlayerHUDDirty;

	/** HUD 调用：切换/聚焦指定小队角色 */
	void FocusOrSwitchPartyEntity(const FTCEntityId& TargetEntityId);

	/** HUD 调用：进入/退出攻击瞄准模式（兼容旧入口） */
	void ToggleAttackTargetingMode();

	/** HUD 调用：选择/触发战斗热键动作（Self 类直接释放，目标类进瞄准模式） */
	void SelectCombatAction(FName AbilityId);

	/** HUD 调用：执行多动词菜单选中的动词（Loot 时打开搜刮弹窗） */
	void ExecuteVerbFromUI(const FTCEntityId& TargetId, FName VerbId);

	/** HUD 调用：当前是否阻塞世界点击（模态窗口开启时） */
	void SetWorldInputBlockedByUI(bool bBlocked) { bWorldInputBlockedByUI = bBlocked; }

	/** HUD 调用：镜头立刻回中到当前操控角色 */
	void FocusCameraOnControlled();

	FName GetSelectedCombatAbilityId() const { return SelectedCombatAbilityId; }

	// ---- Server RPC：客户端只表达意图 ----
	UFUNCTION(Server, Reliable)
	void Server_RequestExploreMove(const FVector& Destination);

	UFUNCTION(Server, Reliable)
	void Server_StopExploreMove();

	UFUNCTION(Server, Reliable)
	void Server_SelectDialogueChoice(int32 ChoiceIndex);

	UFUNCTION(Server, Reliable)
	void Server_ContinueDialogue();

	/** 主动离开当前对话（Esc / 对话控制台"离开"按钮） */
	UFUNCTION(Server, Reliable)
	void Server_EndDialogue();

	UFUNCTION(Server, Reliable)
	void Server_ToggleDialogueAssist(FName AssistId);

	UFUNCTION(Server, Reliable)
	void Server_SubmitCombatProposal(const FTCCombatActionProposal& Proposal);

	UFUNCTION(Server, Reliable)
	void Server_AttackOrApproachTarget(const FTCEntityId& TargetEntityId, FName AbilityId = NAME_None);

	UFUNCTION(Server, Reliable)
	void Server_SwitchPartyMember(const FTCEntityId& TargetEntityId);

	UFUNCTION(Server, Reliable)
	void Server_ExecuteAffordance(const FTCEntityId& TargetId, FName VerbId);

	UFUNCTION(Server, Reliable)
	void Server_EndTurn();

	UFUNCTION(Server, Reliable)
	void Server_SetCrouch(bool bCrouch);

	UFUNCTION(Server, Reliable)
	void Server_EquipItem(const FTCEntityId& CharacterId, ETCEquipSlot Slot, FName ItemId);

	UFUNCTION(Server, Reliable)
	void Server_UnequipSlot(const FTCEntityId& CharacterId, ETCEquipSlot Slot);

	UFUNCTION(Server, Reliable)
	void Server_UseConsumableItem(const FTCEntityId& CharacterId, FName ItemId);

	UFUNCTION(Server, Reliable)
	void Server_TakeItemFromContainer(FName ContainerId, FName ItemId, int32 Count);

	UFUNCTION(Server, Reliable)
	void Server_LootAllFromContainer(FName ContainerId);

	UFUNCTION(Server, Reliable)
	void Server_DropItem(FName ItemId, int32 Count);

	UFUNCTION(Server, Reliable)
	void Server_CancelConcentration(const FTCEntityId& CharacterId);

	UFUNCTION(Server, Reliable)
	void Server_QuickSave();

	UFUNCTION(Server, Reliable)
	void Server_QuickLoad();

	/** 单机调试入口：非战斗触发遭遇 / 战斗中攻击最近敌人 */
	UFUNCTION(Server, Reliable)
	void Server_DebugAction();

	/** Server -> Client：下发对话视图（发起者 + 观战队友） */
	UFUNCTION(Client, Reliable)
	void Client_UpdateDialogueView(const FTCDialogueClientView& View);

protected:
	void HandleDialogueViewUpdated(const FTCDialogueClientView& View);

	void EnsureInputAssets();

	bool ResolveControlledCharacter(ATCCharacterBase*& OutCharacter) const;

	void SetSelectedCombatAbility(FName NewAbilityId);

	void HandleClick();

	void HandleRightClick();

	void HandleInteract();

	void HandleCrouch();

	void HandleEndTurn();

	void HandleFocusCamera();

	void HandleSwitchPartyMember();

	void HandleToggleInventory();
	void HandleToggleCharacterSheet();
	void HandleToggleJournal();
	void HandleEscape();

	void HandleMiddleMousePressed();
	void HandleMiddleMouseReleased();
	void HandleMouseOrbitDelta(const FInputActionValue& Value);

	/** 黑屏定位：打印 Pawn / ViewPoint / 相机组件状态 */
	void LogCameraDiagnostics();

	void HandleMoveForward(const FInputActionValue& Value);
	void HandleMoveBackward(const FInputActionValue& Value);
	void HandleMoveLeft(const FInputActionValue& Value);
	void HandleMoveRight(const FInputActionValue& Value);

	void HandleCameraZoom(const FInputActionValue& Value);
	void HandleRotateCameraLeft();
	void HandleRotateCameraRight();

	void HandleHotkeyIndex(int32 Index);

	void EnsureCameraRig();
	void TickPendingInteraction(float DeltaTime);
	void UpdateCombatHoverPreview();
	void TickStealthDetection();
	bool TryOpenOrExecuteInteraction(AActor* HitActor, ATCCharacterBase* ControlledChar);

	void ApplyCameraPanInput(float ForwardAxis, float RightAxis);

private:
	UPROPERTY() TObjectPtr<ATCCameraRigActor> CameraRig;
	UPROPERTY() TObjectPtr<UInputMappingContext> DefaultContext;

	UPROPERTY() TObjectPtr<UInputAction> ClickAction;
	UPROPERTY() TObjectPtr<UInputAction> RightClickAction;
	UPROPERTY() TObjectPtr<UInputAction> InteractAction;
	UPROPERTY() TObjectPtr<UInputAction> CrouchAction;
	UPROPERTY() TObjectPtr<UInputAction> EndTurnAction;
	UPROPERTY() TObjectPtr<UInputAction> FocusCameraAction;
	UPROPERTY() TObjectPtr<UInputAction> SwitchPartyAction;
	UPROPERTY() TObjectPtr<UInputAction> ToggleInventoryAction;
	UPROPERTY() TObjectPtr<UInputAction> ToggleCharacterAction;
	UPROPERTY() TObjectPtr<UInputAction> ToggleJournalAction;
	UPROPERTY() TObjectPtr<UInputAction> EscapeAction;
	UPROPERTY() TObjectPtr<UInputAction> ForwardAction;
	UPROPERTY() TObjectPtr<UInputAction> BackwardAction;
	UPROPERTY() TObjectPtr<UInputAction> LeftAction;
	UPROPERTY() TObjectPtr<UInputAction> RightAction;
	UPROPERTY() TObjectPtr<UInputAction> ZoomAction;
	UPROPERTY() TObjectPtr<UInputAction> RotateLeftAction;
	UPROPERTY() TObjectPtr<UInputAction> RotateRightAction;
	UPROPERTY() TObjectPtr<UInputAction> OrbitHoldAction;
	UPROPERTY() TObjectPtr<UInputAction> OrbitMouseXAction;

	UPROPERTY() TArray<TObjectPtr<UInputAction>> HotkeyActions;

	bool bIsOrbitingCamera = false;
	bool bAttackTargetingMode = false;
	bool bWorldInputBlockedByUI = false;
	FName SelectedCombatAbilityId;

	FTCEntityId LastHoveredEntityId;
	FTCCellCoord LastHoveredCell;
	FName LastHoverAbilityId;

	TWeakObjectPtr<AActor> PendingInteractActor;
	FTimerHandle StealthPollTimer;
};
