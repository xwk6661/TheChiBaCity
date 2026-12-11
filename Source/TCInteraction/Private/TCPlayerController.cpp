// Copyright TheChiBaCity. All Rights Reserved.

#include "TCPlayerController.h"
#include "TCInputGate.h"
#include "TCCameraRigActor.h"
#include "TCCharacterBase.h"
#include "TCPartyCharacter.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCCombatActionCatalog.h"
#include "TCItemCatalog.h"
#include "TCProgressionSubsystem.h"
#include "TCExplorationMovementComponent.h"
#include "TCCombatMovementComponent.h"
#include "TCInteractableActor.h"
#include "TCTurnManagerSubsystem.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCDialogueManagerSubsystem.h"
#include "TCSceneSetupSubsystem.h"
#include "TCSaveSubsystem.h"
#include "TCGridSubsystem.h"
#include "TCServiceRegistry.h"
#include "TCDialogueClientEvents.h"
#include "TCGridTypes.h"
#include "TCGameplayTags.h"
#include "TCLog.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputActionValue.h"
#include "InputCoreTypes.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"

ATCPlayerController::ATCPlayerController()
{
	bReplicates = true;
	bShowMouseCursor = true;
	bAutoManageActiveCameraTarget = false;
	PlayerIndex = 0;
}

void ATCPlayerController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATCPlayerController, PlayerIndex);
}

void ATCPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (IsLocalController())
	{
		// 视觉探针/截图入口由外部 SetHoverPreview 注入固定预览，鼠标未悬停时不要清掉它
		bFreezeHoverPreview = FParse::Param(FCommandLine::Get(), TEXT("TCFreezeHoverPreview"));

		EnsureInputAssets();

		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
		{
			if (DefaultContext)
			{
				Subsystem->AddMappingContext(DefaultContext, 0);
			}
		}

		FInputModeGameAndUI InputMode;
		InputMode.SetHideCursorDuringCapture(false);
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(InputMode);
		bShowMouseCursor = true;

		EnsureCameraRig();

		if (UWorld* World = GetWorld())
		{
			if (UTCTurnManagerSubsystem* TurnManager = World->GetSubsystem<UTCTurnManagerSubsystem>())
			{
				// 镜头跟随行动者 + 命中震屏：只在本机表现层订阅，不参与结算
				TurnManager->OnTurnStarted.AddUObject(this, &ATCPlayerController::HandleTurnStartedForCamera);
				TurnManager->OnCombatImpact.AddUObject(this, &ATCPlayerController::HandleCombatImpactForCamera);
				TurnManager->OnReactionPrompt.AddUObject(this, &ATCPlayerController::HandleReactionPromptState);
			}
		}
	}

	if (HasAuthority() && GetWorld())
	{
		FTimerHandle CameraDiagTimer;
		GetWorld()->GetTimerManager().SetTimer(
			CameraDiagTimer,
			FTimerDelegate::CreateUObject(this, &ATCPlayerController::LogCameraDiagnostics),
			1.5f,
			false);
	}

	if (HasAuthority())
	{
		if (UWorld* World = GetWorld())
		{
			if (UTCDialogueManagerSubsystem* DialogueManager = World->GetSubsystem<UTCDialogueManagerSubsystem>())
			{
				DialogueManager->OnViewUpdated.AddUObject(this, &ATCPlayerController::HandleDialogueViewUpdated);
			}

			// 检查点自动存档：战斗胜利 / 门解锁 / 任务推进时滚动写一档
			if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
			{
				Ledger->OnWorldEventEmitted.AddUObject(this, &ATCPlayerController::HandleCheckpointWorldEvent);
			}

			World->GetTimerManager().SetTimer(
				StealthPollTimer,
				this,
				&ATCPlayerController::TickStealthDetection,
				0.6f,
				true);
		}
	}
}

void ATCPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StealthPollTimer);
		if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
		{
			Ledger->OnWorldEventEmitted.RemoveAll(this);
		}
		if (UTCDialogueManagerSubsystem* DialogueManager = World->GetSubsystem<UTCDialogueManagerSubsystem>())
		{
			DialogueManager->OnViewUpdated.RemoveAll(this);
		}
		if (UTCTurnManagerSubsystem* TurnManager = World->GetSubsystem<UTCTurnManagerSubsystem>())
		{
			TurnManager->OnTurnStarted.RemoveAll(this);
			TurnManager->OnCombatImpact.RemoveAll(this);
			TurnManager->OnReactionPrompt.RemoveAll(this);
		}
	}

	Super::EndPlay(EndPlayReason);
}

void ATCPlayerController::LogCameraDiagnostics()
{
	FVector ViewLocation = FVector::ZeroVector;
	FRotator ViewRotation = FRotator::ZeroRotator;
	GetPlayerViewPoint(ViewLocation, ViewRotation);

	APawn* ControlledPawn = GetPawn();
	UE_LOG(LogTCInteraction, Log, TEXT("[CameraDiag] Pawn=%s PawnLoc=%s View=%s Rot=%s"),
		ControlledPawn ? *ControlledPawn->GetName() : TEXT("NULL"),
		ControlledPawn ? *ControlledPawn->GetActorLocation().ToString() : TEXT("N/A"),
		*ViewLocation.ToString(), *ViewRotation.ToString());
}

void ATCPlayerController::HandleDialogueViewUpdated(const FTCDialogueClientView& View)
{
	Client_UpdateDialogueView(View);
}

void ATCPlayerController::Client_UpdateDialogueView_Implementation(const FTCDialogueClientView& View)
{
	FTCDialogueClientEvents::OnDialogueViewReceived.Broadcast(View);
}

void ATCPlayerController::EnsureInputAssets()
{
	if (DefaultContext)
	{
		return;
	}

	auto MakeBoolAction = [this](const TCHAR* Name) -> UInputAction*
	{
		UInputAction* Action = NewObject<UInputAction>(this, Name);
		Action->ValueType = EInputActionValueType::Boolean;
		return Action;
	};

	ClickAction = MakeBoolAction(TEXT("IA_TC_Click"));
	RightClickAction = MakeBoolAction(TEXT("IA_TC_RightClick"));
	InteractAction = MakeBoolAction(TEXT("IA_TC_Interact"));
	CrouchAction = MakeBoolAction(TEXT("IA_TC_Crouch"));
	ShortRestAction = MakeBoolAction(TEXT("IA_TC_ShortRest"));
	LongRestAction = MakeBoolAction(TEXT("IA_TC_LongRest"));
	EndTurnAction = MakeBoolAction(TEXT("IA_TC_EndTurn"));
	FocusCameraAction = MakeBoolAction(TEXT("IA_TC_FocusCamera"));
	SwitchPartyAction = MakeBoolAction(TEXT("IA_TC_SwitchParty"));
	ToggleInventoryAction = MakeBoolAction(TEXT("IA_TC_ToggleInventory"));
	ToggleCharacterAction = MakeBoolAction(TEXT("IA_TC_ToggleCharacter"));
	ToggleJournalAction = MakeBoolAction(TEXT("IA_TC_ToggleJournal"));
	EscapeAction = MakeBoolAction(TEXT("IA_TC_Escape"));
	ForwardAction = MakeBoolAction(TEXT("IA_TC_Forward"));
	BackwardAction = MakeBoolAction(TEXT("IA_TC_Backward"));
	LeftAction = MakeBoolAction(TEXT("IA_TC_Left"));
	RightAction = MakeBoolAction(TEXT("IA_TC_Right"));
	RotateLeftAction = MakeBoolAction(TEXT("IA_TC_RotateLeft"));
	RotateRightAction = MakeBoolAction(TEXT("IA_TC_RotateRight"));
	OrbitHoldAction = MakeBoolAction(TEXT("IA_TC_OrbitHold"));

	// 技能栏热键 1-9 + 0：动作表随系统扩张会超过 9 个（2026-12-06 加入毒瓶后调查员为 10 个），
	// 第 10 个槽位固定映射到 `0`，与 HUD 徽标 `[0]` 同口径。
	const FKey HotkeyKeys[10] = {
		EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five,
		EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine, EKeys::Zero
	};
	HotkeyActions.Reset();
	for (int32 i = 0; i < 10; ++i)
	{
		HotkeyActions.Add(MakeBoolAction(*FString::Printf(TEXT("IA_TC_Hotkey%d"), i + 1)));
	}

	ZoomAction = NewObject<UInputAction>(this, TEXT("IA_TC_Zoom"));
	ZoomAction->ValueType = EInputActionValueType::Axis1D;

	OrbitMouseXAction = NewObject<UInputAction>(this, TEXT("IA_TC_OrbitMouseX"));
	OrbitMouseXAction->ValueType = EInputActionValueType::Axis1D;

	DefaultContext = NewObject<UInputMappingContext>(this, TEXT("IMC_TC_Default"));
	DefaultContext->MapKey(ClickAction, EKeys::LeftMouseButton);
	DefaultContext->MapKey(RightClickAction, EKeys::RightMouseButton);
	DefaultContext->MapKey(InteractAction, EKeys::E);
	DefaultContext->MapKey(CrouchAction, EKeys::C);
	DefaultContext->MapKey(ShortRestAction, EKeys::G);
	DefaultContext->MapKey(LongRestAction, EKeys::H);
	DefaultContext->MapKey(EndTurnAction, EKeys::SpaceBar);
	DefaultContext->MapKey(FocusCameraAction, EKeys::F);
	DefaultContext->MapKey(SwitchPartyAction, EKeys::Tab);
	DefaultContext->MapKey(ToggleInventoryAction, EKeys::I);
	DefaultContext->MapKey(ToggleCharacterAction, EKeys::K);
	DefaultContext->MapKey(ToggleJournalAction, EKeys::J);
	DefaultContext->MapKey(EscapeAction, EKeys::Escape);
	DefaultContext->MapKey(ForwardAction, EKeys::W);
	DefaultContext->MapKey(BackwardAction, EKeys::S);
	DefaultContext->MapKey(LeftAction, EKeys::A);
	DefaultContext->MapKey(RightAction, EKeys::D);
	DefaultContext->MapKey(ZoomAction, EKeys::MouseWheelAxis);
	DefaultContext->MapKey(RotateLeftAction, EKeys::Q);
	DefaultContext->MapKey(RotateRightAction, EKeys::R);
	DefaultContext->MapKey(OrbitHoldAction, EKeys::MiddleMouseButton);
	DefaultContext->MapKey(OrbitMouseXAction, EKeys::MouseX);

	// 10 个动作槽全量映射：旧循环写成 `i < 9`，第 10 槽的 `0` 键从未接上，
	// 表现为「十项动作里最后一项快捷键按了没反应」（HUD 却照样显示 [0] 徽标）。
	for (int32 i = 0; i < HotkeyActions.Num() && i < 10; ++i)
	{
		DefaultContext->MapKey(HotkeyActions[i], HotkeyKeys[i]);
	}

	UE_LOG(LogTCInteraction, Log, TEXT("[Input] 运行时 IMC 装配完成（CRPG 镜头 + 1-9/0 战斗热键 + I/K/J/Esc 面板 + G 短休 / H 长休）"));
}

void ATCPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	EnsureInputAssets();

	UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(InputComponent);
	if (!EnhancedInput)
	{
		UE_LOG(LogTCInteraction, Error, TEXT("[Input] InputComponent 不是 EnhancedInputComponent，检查 DefaultInput.ini"));
		return;
	}

	EnhancedInput->BindAction(ClickAction, ETriggerEvent::Started, this, &ATCPlayerController::HandleClick);
	EnhancedInput->BindAction(RightClickAction, ETriggerEvent::Started, this, &ATCPlayerController::HandleRightClick);
	EnhancedInput->BindAction(InteractAction, ETriggerEvent::Started, this, &ATCPlayerController::HandleInteract);
	EnhancedInput->BindAction(CrouchAction, ETriggerEvent::Started, this, &ATCPlayerController::HandleCrouch);
	EnhancedInput->BindAction(ShortRestAction, ETriggerEvent::Started, this, &ATCPlayerController::HandleShortRest);
	EnhancedInput->BindAction(LongRestAction, ETriggerEvent::Started, this, &ATCPlayerController::HandleLongRest);
	EnhancedInput->BindAction(EndTurnAction, ETriggerEvent::Started, this, &ATCPlayerController::HandleEndTurn);
	EnhancedInput->BindAction(FocusCameraAction, ETriggerEvent::Started, this, &ATCPlayerController::HandleFocusCamera);
	EnhancedInput->BindAction(SwitchPartyAction, ETriggerEvent::Started, this, &ATCPlayerController::HandleSwitchPartyMember);
	EnhancedInput->BindAction(ToggleInventoryAction, ETriggerEvent::Started, this, &ATCPlayerController::HandleToggleInventory);
	EnhancedInput->BindAction(ToggleCharacterAction, ETriggerEvent::Started, this, &ATCPlayerController::HandleToggleCharacterSheet);
	EnhancedInput->BindAction(ToggleJournalAction, ETriggerEvent::Started, this, &ATCPlayerController::HandleToggleJournal);
	EnhancedInput->BindAction(EscapeAction, ETriggerEvent::Started, this, &ATCPlayerController::HandleEscape);

	EnhancedInput->BindAction(ForwardAction, ETriggerEvent::Triggered, this, &ATCPlayerController::HandleMoveForward);
	EnhancedInput->BindAction(BackwardAction, ETriggerEvent::Triggered, this, &ATCPlayerController::HandleMoveBackward);
	EnhancedInput->BindAction(LeftAction, ETriggerEvent::Triggered, this, &ATCPlayerController::HandleMoveLeft);
	EnhancedInput->BindAction(RightAction, ETriggerEvent::Triggered, this, &ATCPlayerController::HandleMoveRight);

	EnhancedInput->BindAction(ZoomAction, ETriggerEvent::Triggered, this, &ATCPlayerController::HandleCameraZoom);
	EnhancedInput->BindAction(RotateLeftAction, ETriggerEvent::Started, this, &ATCPlayerController::HandleRotateCameraLeft);
	EnhancedInput->BindAction(RotateRightAction, ETriggerEvent::Started, this, &ATCPlayerController::HandleRotateCameraRight);
	EnhancedInput->BindAction(OrbitHoldAction, ETriggerEvent::Started, this, &ATCPlayerController::HandleMiddleMousePressed);
	EnhancedInput->BindAction(OrbitHoldAction, ETriggerEvent::Completed, this, &ATCPlayerController::HandleMiddleMouseReleased);
	EnhancedInput->BindAction(OrbitMouseXAction, ETriggerEvent::Triggered, this, &ATCPlayerController::HandleMouseOrbitDelta);

	for (int32 i = 0; i < HotkeyActions.Num(); ++i)
	{
		EnhancedInput->BindAction(HotkeyActions[i], ETriggerEvent::Started, this, &ATCPlayerController::HandleHotkeyIndex, i);
	}
}

void ATCPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	SetSelectedCombatAbility(NAME_None);

	if (CameraRig && IsValid(CameraRig))
	{
		SetViewTarget(CameraRig);
		if (InPawn)
		{
			CameraRig->FocusOnLocation(InPawn->GetActorLocation(), false);
		}
	}
	OnPlayerHUDDirty.Broadcast();
}

void ATCPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	TickPendingInteraction(DeltaTime);
	UpdateCombatHoverPreview();
}

bool ATCPlayerController::ResolveControlledCharacter(ATCCharacterBase*& OutCharacter) const
{
	OutCharacter = Cast<ATCCharacterBase>(GetPawn());
	if (!OutCharacter)
	{
		return false;
	}

	const UWorld* World = GetWorld();
	const bool bStandalonePartyControl = (World && World->GetNetMode() == NM_Standalone && PlayerIndex == 0 && OutCharacter->GetAssignedPlayerIndex() >= 0);
	if (OutCharacter->GetAssignedPlayerIndex() != PlayerIndex && !bStandalonePartyControl)
	{
		UE_LOG(LogTCInteraction, Warning, TEXT("[RPC] 归属校验失败：玩家 %d 试图操控 %s（归属 %d）"),
			PlayerIndex, *OutCharacter->GetEntityId().ToString(), OutCharacter->GetAssignedPlayerIndex());
		OutCharacter = nullptr;
		return false;
	}

	return true;
}

bool ATCPlayerController::CanControlCharacter(const FTCEntityId& CharacterId) const
{
	const UWorld* World = GetWorld();
	const UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	const ATCCharacterBase* TargetChar = Registry ? Cast<ATCCharacterBase>(Registry->FindCharacter(CharacterId)) : nullptr;
	if (!TargetChar)
	{
		return false;
	}

	const int32 OwnerIndex = TargetChar->GetAssignedPlayerIndex();
	const bool bStandalonePartyControl = (World->GetNetMode() == NM_Standalone && PlayerIndex == 0 && OwnerIndex >= 0);
	return OwnerIndex == PlayerIndex || bStandalonePartyControl;
}

bool ATCPlayerController::IsPartyInventoryOperator() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	if (World->GetNetMode() == NM_Standalone && PlayerIndex == 0)
	{
		return true;
	}

	const UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	return Registry && Registry->GetAllEntityIds().ContainsByPredicate([this](const FTCEntityId& Id)
	{
		return CanControlCharacter(Id);
	});
}

bool ATCPlayerController::HasSaveAuthority() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	// 远程客户端无权存读档；Host（ListenServer）与单机可以
	return World->GetNetMode() != NM_Client;
}

void ATCPlayerController::SetSelectedCombatAbility(FName NewAbilityId)
{
	if (SelectedCombatAbilityId == NewAbilityId && bAttackTargetingMode == !NewAbilityId.IsNone())
	{
		return;
	}

	SelectedCombatAbilityId = NewAbilityId;
	bAttackTargetingMode = !NewAbilityId.IsNone();
	LastHoverAbilityId = NAME_None;
	OnAttackTargetingChanged.Broadcast(bAttackTargetingMode);
	OnSelectedCombatAbilityChanged.Broadcast(SelectedCombatAbilityId);
	OnPlayerHUDDirty.Broadcast();
}

void ATCPlayerController::ToggleAttackTargetingMode()
{
	ATCCharacterBase* ControlledChar = nullptr;
	if (!ResolveControlledCharacter(ControlledChar))
	{
		return;
	}
	const bool bPreferRanged = ControlledChar->GetTCAbilitySystem()
		&& ControlledChar->GetTCAbilitySystem()->HasMatchingGameplayTag(TCTags::Combat::Ranged);
	SelectCombatAction(UTCCombatActionCatalog::GetDefaultAttackActionId(
		this, ControlledChar->GetEntityId(), bPreferRanged));
}

void ATCPlayerController::SelectCombatAction(FName AbilityId)
{
	if (AbilityId.IsNone())
	{
		SetSelectedCombatAbility(NAME_None);
		return;
	}

	ATCCharacterBase* ControlledChar = nullptr;
	if (!ResolveControlledCharacter(ControlledChar))
	{
		return;
	}

	UWorld* World = GetWorld();
	UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
	const bool bInCombat = TurnManager && TurnManager->IsInCombat();
	const FTCCombatActionDef* Def = UTCCombatActionCatalog::FindActionDef(AbilityId);

	// 自我即时释放技能（Dash / Disengage / Dodge / UsePotion）
	if (Def && Def->TargetMode == ETCCombatTargetMode::Self)
	{
		SetSelectedCombatAbility(NAME_None);
		if (bInCombat)
		{
			FTCCombatActionProposal Proposal;
			Proposal.ActorId = ControlledChar->GetEntityId();
			Proposal.AbilityId = AbilityId;
			Proposal.TargetEntityId = ControlledChar->GetEntityId();
			Server_SubmitCombatProposal(Proposal);
		}
		else if (Def->bAllowOutOfCombat && !Def->RequiredItemId.IsNone())
		{
			Server_UseConsumableItem(ControlledChar->GetEntityId(), Def->RequiredItemId);
		}
		else if (TurnManager)
		{
			TurnManager->EmitFeedback(NSLOCTEXT("TC", "CombatOnlySkill", "该动作仅可在战斗中使用"), true);
		}
		return;
	}

	// 再次点击同一个技能则取消瞄准
	if (SelectedCombatAbilityId == AbilityId)
	{
		SetSelectedCombatAbility(NAME_None);
		return;
	}

	SetSelectedCombatAbility(AbilityId);
}

void ATCPlayerController::UpdateCombatHoverPreview()
{
	if (!IsLocalController())
	{
		return;
	}
	if (bFreezeHoverPreview)
	{
		return;
	}

	UWorld* World = GetWorld();
	UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
	UTCDialogueManagerSubsystem* DialogueManager = World ? World->GetSubsystem<UTCDialogueManagerSubsystem>() : nullptr;
	if (!TurnManager || !TurnManager->IsInCombat() || IsWorldInputBlocked() || (DialogueManager && DialogueManager->IsDialogueActive()))
	{
		if (LastHoveredCell.IsValid() || LastHoveredEntityId.IsValid())
		{
			LastHoveredCell = FTCCellCoord::Invalid();
			LastHoveredEntityId = FTCEntityId();
			if (TurnManager)
			{
				TurnManager->ClearHoverPreview();
			}
		}
		return;
	}

	ATCCharacterBase* ControlledChar = nullptr;
	if (!ResolveControlledCharacter(ControlledChar))
	{
		return;
	}

	ITCGridQueryService* Grid = TCGetGridQueryService(this);
	if (!Grid)
	{
		return;
	}

	FTCEntityId HoveredEntity;
	FHitResult UnitHit;
	if (GetHitResultUnderCursor(ECC_TC_Interaction, false, UnitHit))
	{
		if (const ATCCharacterBase* HitChar = Cast<ATCCharacterBase>(UnitHit.GetActor()))
		{
			if (HitChar->IsCombatAlive())
			{
				HoveredEntity = HitChar->GetEntityId();
			}
		}
	}

	FTCCellCoord HoveredCell = FTCCellCoord::Invalid();
	FHitResult GroundHit;
	if (GetHitResultUnderCursor(ECC_Visibility, false, GroundHit))
	{
		HoveredCell = Grid->WorldToCell(GroundHit.ImpactPoint);
	}

	if (HoveredEntity == LastHoveredEntityId
		&& HoveredCell == LastHoveredCell
		&& SelectedCombatAbilityId == LastHoverAbilityId)
	{
		return;
	}

	LastHoveredEntityId = HoveredEntity;
	LastHoveredCell = HoveredCell;
	LastHoverAbilityId = SelectedCombatAbilityId;

	if (!SelectedCombatAbilityId.IsNone())
	{
		const FTCCombatActionDef* Def = UTCCombatActionCatalog::FindActionDef(SelectedCombatAbilityId);
		if (Def && Def->TargetMode == ETCCombatTargetMode::CellOrAoE)
		{
			const FTCCombatHoverPreview Prev = TurnManager->PreviewCombatTarget(
				ControlledChar->GetEntityId(), SelectedCombatAbilityId, HoveredEntity, HoveredCell);
			TurnManager->SetHoverPreview(Prev);
			return;
		}
		if (HoveredEntity.IsValid())
		{
			const FTCCombatHoverPreview Prev = TurnManager->PreviewCombatTarget(
				ControlledChar->GetEntityId(), SelectedCombatAbilityId, HoveredEntity, HoveredCell);
			TurnManager->SetHoverPreview(Prev);
			return;
		}
		TurnManager->ClearHoverPreview();
		return;
	}

	// 智能上下文模式：悬停敌方预览攻击，悬停地面预览移动路径+借机警告
	if (HoveredEntity.IsValid() && HoveredEntity != ControlledChar->GetEntityId())
	{
		UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
		const AActor* HoverActor = Registry ? Registry->FindCharacter(HoveredEntity) : nullptr;
		const ITCCombatant* HoverCombatant = Cast<ITCCombatant>(HoverActor);
		if (HoverCombatant && HoverCombatant->GetFactionTag() != ControlledChar->GetFactionTag())
		{
			const bool bPreferRanged = ControlledChar->GetTCAbilitySystem()
				&& ControlledChar->GetTCAbilitySystem()->HasMatchingGameplayTag(TCTags::Combat::Ranged);
			const FName DefaultAtk = UTCCombatActionCatalog::GetDefaultAttackActionId(
				this, ControlledChar->GetEntityId(), bPreferRanged);
			if (DefaultAtk.IsNone())
			{
				TurnManager->ClearHoverPreview();
				return;
			}
			const FTCCombatHoverPreview Prev = TurnManager->PreviewCombatTarget(
				ControlledChar->GetEntityId(), DefaultAtk, HoveredEntity, HoveredCell);
			TurnManager->SetHoverPreview(Prev);
			return;
		}
	}

	if (HoveredCell.IsValid())
	{
		const FTCCombatHoverPreview Prev = TurnManager->PreviewCombatTarget(
			ControlledChar->GetEntityId(), FName(TEXT("Move")), FTCEntityId(), HoveredCell);
		TurnManager->SetHoverPreview(Prev);
		return;
	}

	TurnManager->ClearHoverPreview();
}

void ATCPlayerController::HandleClick()
{
	if (IsWorldInputBlocked())
	{
		return;
	}

	ATCCharacterBase* ControlledChar = nullptr;
	if (!ResolveControlledCharacter(ControlledChar))
	{
		return;
	}

	UWorld* World = GetWorld();
	UTCDialogueManagerSubsystem* DialogueManager = World ? World->GetSubsystem<UTCDialogueManagerSubsystem>() : nullptr;
	if (DialogueManager && DialogueManager->IsDialogueActive())
	{
		return;
	}

	UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
	const bool bInCombat = TurnManager && TurnManager->IsInCombat();

	// 1) 显式技能/法术瞄准模式
	if (!SelectedCombatAbilityId.IsNone())
	{
		const FName ChosenAbility = SelectedCombatAbilityId;
		const FTCCombatActionDef* Def = UTCCombatActionCatalog::FindActionDef(ChosenAbility);
		SetSelectedCombatAbility(NAME_None);

		if (Def && Def->TargetMode == ETCCombatTargetMode::CellOrAoE)
		{
			FHitResult GroundHit;
			if (GetHitResultUnderCursor(ECC_Visibility, false, GroundHit))
			{
				if (ITCGridQueryService* Grid = TCGetGridQueryService(this))
				{
					FTCCombatActionProposal Prop;
					Prop.ActorId = ControlledChar->GetEntityId();
					Prop.AbilityId = ChosenAbility;
					Prop.TargetCell = Grid->WorldToCell(GroundHit.ImpactPoint);
					Server_SubmitCombatProposal(Prop);
				}
			}
			return;
		}

		FHitResult AimHit;
		if (GetHitResultUnderCursor(ECC_TC_Interaction, false, AimHit))
		{
			if (ATCCharacterBase* HitChar = Cast<ATCCharacterBase>(AimHit.GetActor()))
			{
				if (HitChar->IsCombatAlive())
				{
					if (!bInCombat)
					{
						if (HitChar->GetFactionTag() != ControlledChar->GetFactionTag())
						{
							Server_ExecuteAffordance(HitChar->GetEntityId(), FName(TEXT("Attack")));
						}
						return;
					}

					const bool bHostileTarget = (HitChar->GetFactionTag() != ControlledChar->GetFactionTag());
					const bool bWantsAlly = (Def && Def->TargetMode == ETCCombatTargetMode::Ally);
					if ((bWantsAlly && !bHostileTarget) || (!bWantsAlly && bHostileTarget))
					{
						if (Def && UTCCombatActionCatalog::IsMeleeAction(*Def))
						{
							Server_AttackOrApproachTarget(HitChar->GetEntityId(), ChosenAbility);
						}
						else
						{
							FTCCombatActionProposal Prop;
							Prop.ActorId = ControlledChar->GetEntityId();
							Prop.AbilityId = ChosenAbility;
							Prop.TargetEntityId = HitChar->GetEntityId();
							Server_SubmitCombatProposal(Prop);
						}
						return;
					}
					if (TurnManager)
					{
						TurnManager->EmitFeedback(bWantsAlly
							? NSLOCTEXT("TC", "NeedAllyTarget", "该技能只能对友方单位释放")
							: NSLOCTEXT("TC", "NeedHostileTarget", "该技能只能对敌方单位释放"), true);
					}
					return;
				}
			}
			else if (ATCInteractableActor* Prop = Cast<ATCInteractableActor>(AimHit.GetActor()))
			{
				if (Prop->EntityId.Id == FName(TEXT("Prop_OilBarrel_01")) && Prop->ObjectHP > 0)
				{
					Server_ExecuteAffordance(Prop->EntityId, FName(TEXT("Ignite")));
					return;
				}
			}
		}
		return;
	}

	// 2) 战斗智能上下文模式：点敌方自动走近并攻击 / 点油桶引爆
	if (bInCombat)
	{
		FHitResult CombatHit;
		if (GetHitResultUnderCursor(ECC_TC_Interaction, false, CombatHit))
		{
			if (ATCCharacterBase* HitChar = Cast<ATCCharacterBase>(CombatHit.GetActor()))
			{
				if (HitChar->IsCombatAlive() && HitChar->GetFactionTag() != ControlledChar->GetFactionTag())
				{
					Server_AttackOrApproachTarget(HitChar->GetEntityId(), NAME_None);
					return;
				}
			}
			else if (ATCInteractableActor* Prop = Cast<ATCInteractableActor>(CombatHit.GetActor()))
			{
				if (Prop->EntityId.Id == FName(TEXT("Prop_OilBarrel_01")) && Prop->ObjectHP > 0)
				{
					if (FVector::Dist2D(ControlledChar->GetActorLocation(), Prop->GetActorLocation()) <= 350.f)
					{
						Server_ExecuteAffordance(Prop->EntityId, FName(TEXT("Ignite")));
						return;
					}
				}
			}
		}
	}

	// 3) 非战斗（或战中搜刮/互动）：走近 + 多动词菜单 / Loot 面板
	FHitResult Hit;
	if (GetHitResultUnderCursor(ECC_TC_Interaction, false, Hit))
	{
		AActor* HitActor = Hit.GetActor();
		if (HitActor && HitActor != ControlledChar && HitActor->Implements<UTCInteractable>())
		{
			if (TryOpenOrExecuteInteraction(HitActor, ControlledChar))
			{
				return;
			}
		}
	}

	// 4) 点地移动
	PendingInteractActor.Reset();
	FHitResult GroundHit;
	if (!GetHitResultUnderCursor(ECC_Visibility, false, GroundHit))
	{
		return;
	}

	if (TurnManager && TurnManager->IsInCombat())
	{
		ITCGridQueryService* Grid = TCGetGridQueryService(this);
		if (!Grid)
		{
			return;
		}

		FTCCombatActionProposal Proposal;
		Proposal.ActorId = ControlledChar->GetEntityId();
		Proposal.AbilityId = FName(TEXT("Move"));
		Proposal.TargetCell = Grid->WorldToCell(GroundHit.ImpactPoint);
		Server_SubmitCombatProposal(Proposal);
		return;
	}

	Server_RequestExploreMove(GroundHit.ImpactPoint);
}

void ATCPlayerController::HandleInteract()
{
	if (IsWorldInputBlocked())
	{
		return;
	}

	ATCCharacterBase* ControlledChar = nullptr;
	if (!ResolveControlledCharacter(ControlledChar))
	{
		return;
	}

	FHitResult Hit;
	if (GetHitResultUnderCursor(ECC_TC_Interaction, false, Hit))
	{
		AActor* HitActor = Hit.GetActor();
		if (HitActor && HitActor != ControlledChar && HitActor->Implements<UTCInteractable>())
		{
			if (TryOpenOrExecuteInteraction(HitActor, ControlledChar))
			{
				return;
			}
		}
	}

	if (UWorld* World = GetWorld())
	{
		AActor* Nearest = nullptr;
		float BestDist = 300.f;
		for (TActorIterator<ATCCharacterBase> It(World); It; ++It)
		{
			ATCCharacterBase* Candidate = *It;
			if (Candidate && Candidate != ControlledChar)
			{
				const float Dist = FVector::Dist(ControlledChar->GetActorLocation(), Candidate->GetActorLocation());
				if (Dist < BestDist)
				{
					BestDist = Dist;
					Nearest = Candidate;
				}
			}
		}

		for (TActorIterator<ATCInteractableActor> It(World); It; ++It)
		{
			ATCInteractableActor* Obj = *It;
			const float Dist = FVector::Dist(ControlledChar->GetActorLocation(), Obj->GetActorLocation());
			if (Dist < BestDist)
			{
				BestDist = Dist;
				Nearest = Obj;
			}
		}

		if (Nearest)
		{
			TryOpenOrExecuteInteraction(Nearest, ControlledChar);
		}
	}
}

bool ATCPlayerController::IsWorldInputBlocked() const
{
	if (bWorldInputBlockedByUI)
	{
		return true;
	}

	// UI（模态/动词菜单/对话）打开时由 L0 闸门统一遮罩，避免点击穿透到下层地块
	if (const UTCInputGateSubsystem* Gate = UTCInputGateSubsystem::Get(this))
	{
		return Gate->IsBlocked();
	}
	return false;
}

void ATCPlayerController::HandleCrouch()
{
	if (IsWorldInputBlocked())
	{
		return;
	}

	ATCCharacterBase* ControlledChar = nullptr;
	if (!ResolveControlledCharacter(ControlledChar))
	{
		return;
	}

	Server_SetCrouch(!ControlledChar->IsStealthMode());
}

void ATCPlayerController::HandleShortRest()
{
	if (IsWorldInputBlocked())
	{
		return;
	}

	Server_RequestShortRest();
}

void ATCPlayerController::HandleLongRest()
{
	if (IsWorldInputBlocked())
	{
		return;
	}

	Server_RequestLongRest();
}

void ATCPlayerController::HandleEndTurn()
{
	UWorld* World = GetWorld();
	UTCDialogueManagerSubsystem* DialogueManager = World ? World->GetSubsystem<UTCDialogueManagerSubsystem>() : nullptr;
	if (DialogueManager && DialogueManager->IsDialogueActive())
	{
		Server_ContinueDialogue();
		return;
	}

	if (IsWorldInputBlocked())
	{
		return;
	}

	UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
	if (TurnManager && TurnManager->IsInCombat())
	{
		SetSelectedCombatAbility(NAME_None);
		Server_EndTurn();
		return;
	}

	HandleFocusCamera();
}

void ATCPlayerController::HandleRightClick()
{
	if (!SelectedCombatAbilityId.IsNone())
	{
		SetSelectedCombatAbility(NAME_None);
		return;
	}

	if (IsWorldInputBlocked())
	{
		return;
	}

	// 战斗中正在自动移动：右键先当"停下"，符合"右键取消"的统一心智
	if (UTCTurnManagerSubsystem* TurnManager = GetWorld() ? GetWorld()->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr)
	{
		if (TurnManager->IsInCombat() && TurnManager->IsMoveInProgress())
		{
			Server_StopCombatMove();
			return;
		}
	}

	ATCCharacterBase* ControlledChar = nullptr;
	if (!ResolveControlledCharacter(ControlledChar))
	{
		return;
	}

	UWorld* World = GetWorld();
	UTCDialogueManagerSubsystem* DialogueManager = World ? World->GetSubsystem<UTCDialogueManagerSubsystem>() : nullptr;
	if (DialogueManager && DialogueManager->IsDialogueActive())
	{
		return;
	}

	FHitResult Hit;
	if (GetHitResultUnderCursor(ECC_TC_Interaction, false, Hit))
	{
		if (ATCCharacterBase* HitChar = Cast<ATCCharacterBase>(Hit.GetActor()))
		{
			// 右键 = 观察（敌我同一套面板：属性/状态/装备/物资）。
			// 攻击仍由左键智能上下文与技能栏负责，避免"想看一眼敌人却冲上去开打"。
			if (HitChar->IsCombatAlive())
			{
				OnInspectRequested.Broadcast(HitChar->GetEntityId());
				return;
			}
		}
	}

	PendingInteractActor.Reset();
	Server_StopExploreMove();
}

void ATCPlayerController::HandleFocusCamera()
{
	FocusCameraOnControlled();
}

void ATCPlayerController::HandleSwitchPartyMember()
{
	if (IsWorldInputBlocked())
	{
		return;
	}

	UWorld* World = GetWorld();
	UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
	if (!World || (TurnManager && TurnManager->IsInCombat()))
	{
		return;
	}

	ATCCharacterBase* Current = nullptr;
	if (!ResolveControlledCharacter(Current))
	{
		return;
	}

	const FName NextId = (Current->GetEntityId().Id == FName(TEXT("Party_Investigator")))
		? FName(TEXT("Party_Cleric"))
		: FName(TEXT("Party_Investigator"));
	FocusOrSwitchPartyEntity(FTCEntityId(NextId));
}

void ATCPlayerController::HandleToggleInventory()
{
	OnToggleModalRequested.Broadcast(FName(TEXT("Inventory")));
}

void ATCPlayerController::HandleToggleCharacterSheet()
{
	OnToggleModalRequested.Broadcast(FName(TEXT("CharacterSheet")));
}

void ATCPlayerController::HandleToggleJournal()
{
	OnToggleModalRequested.Broadcast(FName(TEXT("Journal")));
}

void ATCPlayerController::HandleEscape()
{
	if (!SelectedCombatAbilityId.IsNone())
	{
		SetSelectedCombatAbility(NAME_None);
		return;
	}
	OnEscapePressed.Broadcast();
}

void ATCPlayerController::HandleHotkeyIndex(int32 Index)
{
	// 借机决策窗口：1/2 只用来作答，不落到技能栏
	if (bReactionPromptOpen)
	{
		if (Index < 2)
		{
			OnChoiceHotkeyPressed.Broadcast(Index);
		}
		return;
	}

	UWorld* World = GetWorld();
	UTCDialogueManagerSubsystem* DialogueManager = World ? World->GetSubsystem<UTCDialogueManagerSubsystem>() : nullptr;
	if (DialogueManager && DialogueManager->IsDialogueActive())
	{
		// 对话最多展示 6 条选项，热键同口径放开到 1-6
		if (Index < 6)
		{
			OnChoiceHotkeyPressed.Broadcast(Index);
		}
		return;
	}

	if (IsWorldInputBlocked())
	{
		// 模态面板/动词菜单打开时，数字键只服务于面板，不能选技能或答题
		return;
	}

	if (Index < 4)
	{
		OnChoiceHotkeyPressed.Broadcast(Index);
	}
	OnCombatHotbarHotkeyPressed.Broadcast(Index);
}

void ATCPlayerController::HandleMiddleMousePressed()
{
	bIsOrbitingCamera = true;
}

void ATCPlayerController::HandleMiddleMouseReleased()
{
	bIsOrbitingCamera = false;
}

void ATCPlayerController::HandleMouseOrbitDelta(const FInputActionValue& Value)
{
	if (!bIsOrbitingCamera || !CameraRig)
	{
		return;
	}
	const float Axis = Value.Get<float>();
	if (!FMath::IsNearlyZero(Axis))
	{
		CameraRig->AddYawRotation(Axis * 2.4f);
	}
}

void ATCPlayerController::ApplyCameraPanInput(float ForwardAxis, float RightAxis)
{
	if (CameraRig && !IsWorldInputBlocked())
	{
		CameraRig->AddPanInput(ForwardAxis, RightAxis);
	}
}

void ATCPlayerController::HandleMoveForward(const FInputActionValue& Value) { ApplyCameraPanInput(1.f, 0.f); }
void ATCPlayerController::HandleMoveBackward(const FInputActionValue& Value) { ApplyCameraPanInput(-1.f, 0.f); }
void ATCPlayerController::HandleMoveLeft(const FInputActionValue& Value) { ApplyCameraPanInput(0.f, -1.f); }
void ATCPlayerController::HandleMoveRight(const FInputActionValue& Value) { ApplyCameraPanInput(0.f, 1.f); }

void ATCPlayerController::HandleCameraZoom(const FInputActionValue& Value)
{
	const float Axis = Value.Get<float>();
	if (CameraRig && !IsWorldInputBlocked() && !FMath::IsNearlyZero(Axis))
	{
		CameraRig->AdjustZoom(Axis);
	}
}

void ATCPlayerController::HandleRotateCameraLeft()
{
	if (CameraRig && !IsWorldInputBlocked())
	{
		CameraRig->AddYawRotation(-25.f);
	}
}

void ATCPlayerController::HandleRotateCameraRight()
{
	if (CameraRig && !IsWorldInputBlocked())
	{
		CameraRig->AddYawRotation(25.f);
	}
}

void ATCPlayerController::Server_RequestExploreMove_Implementation(const FVector& Destination)
{
	ATCCharacterBase* ControlledChar = nullptr;
	if (!ResolveControlledCharacter(ControlledChar))
	{
		return;
	}

	if (UTCExplorationMovementComponent* Explore = ControlledChar->FindComponentByClass<UTCExplorationMovementComponent>())
	{
		Explore->RequestMoveToLocation(Destination);
	}
}

void ATCPlayerController::Server_StopExploreMove_Implementation()
{
	ATCCharacterBase* ControlledChar = nullptr;
	if (!ResolveControlledCharacter(ControlledChar))
	{
		return;
	}

	if (UTCExplorationMovementComponent* Explore = ControlledChar->FindComponentByClass<UTCExplorationMovementComponent>())
	{
		Explore->StopMoving();
	}
}

void ATCPlayerController::Server_SelectDialogueChoice_Implementation(int32 ChoiceIndex)
{
	ATCCharacterBase* ControlledChar = nullptr;
	if (!ResolveControlledCharacter(ControlledChar))
	{
		return;
	}

	if (UTCDialogueManagerSubsystem* DialogueManager = GetWorld() ? GetWorld()->GetSubsystem<UTCDialogueManagerSubsystem>() : nullptr)
	{
		// 归属校验：只有对话决策者的操控者可以选择（联机下观战队友不能替别人做决定）
		if (!DialogueManager->IsDecisionOwner(ControlledChar->GetEntityId()))
		{
			return;
		}
		DialogueManager->SelectChoice(ChoiceIndex, ControlledChar->GetEntityId());
	}
}

void ATCPlayerController::Server_ContinueDialogue_Implementation()
{
	ATCCharacterBase* ControlledChar = nullptr;
	if (!ResolveControlledCharacter(ControlledChar))
	{
		return;
	}

	if (UTCDialogueManagerSubsystem* DialogueManager = GetWorld() ? GetWorld()->GetSubsystem<UTCDialogueManagerSubsystem>() : nullptr)
	{
		if (!DialogueManager->IsDecisionOwner(ControlledChar->GetEntityId()))
		{
			return;
		}
		DialogueManager->ContinueDialogue(ControlledChar->GetEntityId());
	}
}

void ATCPlayerController::Server_EndDialogue_Implementation()
{
	// 只有当前决策者（或其操控者）可以主动结束对话，避免观战队友误踢
	ATCCharacterBase* ControlledChar = nullptr;
	if (!ResolveControlledCharacter(ControlledChar))
	{
		return;
	}

	if (UTCDialogueManagerSubsystem* DialogueManager = GetWorld() ? GetWorld()->GetSubsystem<UTCDialogueManagerSubsystem>() : nullptr)
	{
		if (!DialogueManager->IsDialogueActive() || !DialogueManager->IsDecisionOwner(ControlledChar->GetEntityId()))
		{
			return;
		}
		DialogueManager->EndDialogue();
	}
}

void ATCPlayerController::Server_ToggleDialogueAssist_Implementation(FName AssistId)
{
	ATCCharacterBase* ControlledChar = nullptr;
	if (!ResolveControlledCharacter(ControlledChar))
	{
		return;
	}

	if (UTCDialogueManagerSubsystem* DialogueManager = GetWorld() ? GetWorld()->GetSubsystem<UTCDialogueManagerSubsystem>() : nullptr)
	{
		if (!DialogueManager->IsDecisionOwner(ControlledChar->GetEntityId()))
		{
			return;
		}
		DialogueManager->ToggleAssist(AssistId, ControlledChar->GetEntityId());
	}
}

void ATCPlayerController::Server_SubmitCombatProposal_Implementation(const FTCCombatActionProposal& Proposal)
{
	ATCCharacterBase* ControlledChar = nullptr;
	if (!ResolveControlledCharacter(ControlledChar))
	{
		return;
	}

	if (UTCTurnManagerSubsystem* TurnManager = GetWorld() ? GetWorld()->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr)
	{
		TurnManager->SubmitProposal(Proposal, PlayerIndex);
	}
}

void ATCPlayerController::Server_ExecuteAffordance_Implementation(const FTCEntityId& TargetId, FName VerbId)
{
	ATCCharacterBase* ControlledChar = nullptr;
	if (!ResolveControlledCharacter(ControlledChar))
	{
		return;
	}

	UWorld* World = GetWorld();
	UTCSceneSetupSubsystem* SceneSetup = World ? World->GetSubsystem<UTCSceneSetupSubsystem>() : nullptr;
	AActor* Target = SceneSetup ? SceneSetup->FindEntity(TargetId) : nullptr;
	if (!Target || !Target->Implements<UTCInteractable>())
	{
		return;
	}

	if (ITCInteractable* Interactable = Cast<ITCInteractable>(Target))
	{
		Interactable->Server_ExecuteAffordance(ControlledChar->GetEntityId(), VerbId);
	}
}

void ATCPlayerController::ExecuteVerbFromUI(const FTCEntityId& TargetId, FName VerbId)
{
	// 借机攻击决策复用动词菜单通道（1/2 热键与点击都能用），菜单已在选择时自动关闭
	if (VerbId == FName(TEXT("Reaction_Attack")) || VerbId == FName(TEXT("Reaction_Pass")))
	{
		Server_ResolveReaction(VerbId == FName(TEXT("Reaction_Attack")));
		return;
	}

	if (VerbId == FName(TEXT("Loot")) && OnLootContainerRequested.IsBound())
	{
		UWorld* World = GetWorld();
		UTCSceneSetupSubsystem* SceneSetup = World ? World->GetSubsystem<UTCSceneSetupSubsystem>() : nullptr;
		AActor* Target = SceneSetup ? SceneSetup->FindEntity(TargetId) : nullptr;

		FName ContainerId;
		FText Title = FText::FromString(UTCItemCatalog::GetCharacterProfile(TargetId).DisplayName);
		if (const ATCInteractableActor* Obj = Cast<ATCInteractableActor>(Target))
		{
			ContainerId = Obj->LootContainerId;
			if (!Obj->DisplayName.IsEmpty())
			{
				Title = Obj->DisplayName;
			}
		}
		else if (Cast<ATCCharacterBase>(Target))
		{
			ContainerId = FName(*FString::Printf(TEXT("Corpse_%s"), *TargetId.ToString()));
			Title = FText::FromString(UTCItemCatalog::GetCharacterProfile(TargetId).DisplayName + TEXT(" 的尸体"));
		}

		if (!ContainerId.IsNone())
		{
			OnLootContainerRequested.Broadcast(ContainerId, Title);
			return;
		}
	}

	Server_ExecuteAffordance(TargetId, VerbId);
}

void ATCPlayerController::Server_EndTurn_Implementation()
{
	if (UTCTurnManagerSubsystem* TurnManager = GetWorld() ? GetWorld()->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr)
	{
		TurnManager->RequestEndTurn(PlayerIndex);
	}
}

void ATCPlayerController::Server_StopCombatMove_Implementation()
{
	if (UTCTurnManagerSubsystem* TurnManager = GetWorld() ? GetWorld()->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr)
	{
		TurnManager->CancelActiveMove(PlayerIndex);
	}
}

void ATCPlayerController::Server_ResolveReaction_Implementation(bool bUseReaction)
{
	if (UTCTurnManagerSubsystem* TurnManager = GetWorld() ? GetWorld()->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr)
	{
		TurnManager->ResolveReactionPrompt(PlayerIndex, bUseReaction);
	}
}

void ATCPlayerController::Server_SetCrouch_Implementation(bool bCrouch)
{
	ATCCharacterBase* ControlledChar = nullptr;
	if (!ResolveControlledCharacter(ControlledChar))
	{
		return;
	}

	ControlledChar->SetStealthMode(bCrouch);

	// 单人下潜行是全队姿态：否则队友大摇大摆跟在身后，"潜行"只是主角一个人蹲着走。
	// 联机时每个玩家只管自己名下的角色，这里不再连带切换。
	if (GetWorld() && GetWorld()->GetNetMode() == NM_Standalone)
	{
		if (UTCCharacterRegistrySubsystem* Registry = GetWorld()->GetSubsystem<UTCCharacterRegistrySubsystem>())
		{
			for (const FTCEntityId& MemberId : Registry->GetAllEntityIds())
			{
				ATCCharacterBase* Member = Cast<ATCCharacterBase>(Registry->FindCharacter(MemberId));
				if (Member && Member != ControlledChar && Member->GetAssignedPlayerIndex() >= 0 && Member->IsCombatAlive())
				{
					Member->SetStealthMode(bCrouch);
				}
			}
		}
	}
	OnPlayerHUDDirty.Broadcast();
}

void ATCPlayerController::Server_RequestShortRest_Implementation()
{
	ATCCharacterBase* ControlledChar = nullptr;
	if (!ResolveControlledCharacter(ControlledChar))
	{
		return;
	}

	UWorld* World = GetWorld();
	UTCProgressionSubsystem* Progression = World ? World->GetSubsystem<UTCProgressionSubsystem>() : nullptr;
	if (!Progression)
	{
		return;
	}

	FText Message;
	const bool bOk = Progression->RequestShortRest(ControlledChar->GetEntityId(), Message);
	if (!bOk)
	{
		if (ITCCombatFeedbackSink* Sink = TCGetCombatFeedbackSink(this))
		{
			Sink->PushCombatFeedback(Message, true);
		}
	}
	OnPlayerHUDDirty.Broadcast();
}

void ATCPlayerController::Server_RequestLongRest_Implementation()
{
	ATCCharacterBase* ControlledChar = nullptr;
	if (!ResolveControlledCharacter(ControlledChar))
	{
		return;
	}

	UWorld* World = GetWorld();
	UTCProgressionSubsystem* Progression = World ? World->GetSubsystem<UTCProgressionSubsystem>() : nullptr;
	if (!Progression)
	{
		return;
	}

	FText Message;
	const bool bOk = Progression->RequestLongRest(ControlledChar->GetEntityId(), Message);
	if (!bOk)
	{
		if (ITCCombatFeedbackSink* Sink = TCGetCombatFeedbackSink(this))
		{
			Sink->PushCombatFeedback(Message, true);
		}
	}
	OnPlayerHUDDirty.Broadcast();
}

void ATCPlayerController::Server_EquipItem_Implementation(const FTCEntityId& CharacterId, ETCEquipSlot Slot, FName ItemId)
{
	UWorld* World = GetWorld();
	UTCWorldLedgerSubsystem* Ledger = World ? World->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr;
	if (!Ledger || !World)
	{
		return;
	}

	// 归属校验：只能给自己可操控的小队角色换装（旧实现完全没校验，客户端可替任意角色换装）
	UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	const ATCCharacterBase* TargetChar = Registry ? Cast<ATCCharacterBase>(Registry->FindCharacter(CharacterId)) : nullptr;
	if (!TargetChar)
	{
		return;
	}
	const int32 OwnerIndex = TargetChar->GetAssignedPlayerIndex();
	const bool bStandalonePartyControl = (World->GetNetMode() == NM_Standalone && PlayerIndex == 0 && OwnerIndex >= 0);
	if (OwnerIndex != PlayerIndex && !bStandalonePartyControl)
	{
		UE_LOG(LogTCInteraction, Warning, TEXT("[RPC] 越权换装：玩家 %d 试图操作归属 %d 的 %s"),
			PlayerIndex, OwnerIndex, *CharacterId.ToString());
		return;
	}

	// 战斗内换装属于"物品交互"：每回合 1 次，超出则拒绝（战外不限）
	if (UTCTurnManagerSubsystem* TurnManager = World->GetSubsystem<UTCTurnManagerSubsystem>())
	{
		if (TurnManager->IsInCombat() && !TurnManager->TryConsumeEquipInteraction(CharacterId))
		{
			return;
		}
	}

	const FTCItemDef* Def = UTCItemCatalog::FindItem(ItemId);
	if (!Def || Def->EquipSlot == ETCEquipSlot::None)
	{
		return;
	}

	const ETCEquipSlot TargetSlot = (Slot != ETCEquipSlot::None) ? Slot : Def->EquipSlot;
	if (Ledger->EquipItemFromContainer(CharacterId, TargetSlot, ItemId, FName(TEXT("Player_Inventory"))))
	{
		OnPlayerHUDDirty.Broadcast();
	}
}

void ATCPlayerController::Server_UnequipSlot_Implementation(const FTCEntityId& CharacterId, ETCEquipSlot Slot)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// 与换装同口径：归属校验 + 战斗内每回合 1 次物品交互
	UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	const ATCCharacterBase* TargetChar = Registry ? Cast<ATCCharacterBase>(Registry->FindCharacter(CharacterId)) : nullptr;
	if (!TargetChar)
	{
		return;
	}
	const int32 OwnerIndex = TargetChar->GetAssignedPlayerIndex();
	const bool bStandalonePartyControl = (World->GetNetMode() == NM_Standalone && PlayerIndex == 0 && OwnerIndex >= 0);
	if (OwnerIndex != PlayerIndex && !bStandalonePartyControl)
	{
		UE_LOG(LogTCInteraction, Warning, TEXT("[RPC] 越权卸装：玩家 %d 试图操作归属 %d 的 %s"),
			PlayerIndex, OwnerIndex, *CharacterId.ToString());
		return;
	}

	if (UTCTurnManagerSubsystem* TurnManager = World->GetSubsystem<UTCTurnManagerSubsystem>())
	{
		if (TurnManager->IsInCombat() && !TurnManager->TryConsumeEquipInteraction(CharacterId))
		{
			return;
		}
	}

	if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
	{
		if (Ledger->UnequipSlotToContainer(CharacterId, Slot, FName(TEXT("Player_Inventory"))))
		{
			OnPlayerHUDDirty.Broadcast();
		}
	}
}

void ATCPlayerController::Server_UseConsumableItem_Implementation(const FTCEntityId& CharacterId, FName ItemId)
{
	// 归属校验：只能给自己可操控的小队角色使用消耗品
	if (!CanControlCharacter(CharacterId))
	{
		UE_LOG(LogTCInteraction, Warning, TEXT("[RPC] 越权使用消耗品：玩家 %d 试图操作 %s"), PlayerIndex, *CharacterId.ToString());
		return;
	}

	if (UTCTurnManagerSubsystem* TurnManager = GetWorld() ? GetWorld()->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr)
	{
		if (TurnManager->UseConsumableItem(CharacterId, ItemId))
		{
			OnPlayerHUDDirty.Broadcast();
		}
	}
}

void ATCPlayerController::Server_TakeItemFromContainer_Implementation(FName ContainerId, FName ItemId, int32 Count)
{
	// 共享背包权限：只有操控着小队成员的玩家可以搬动 Player_Inventory
	if (!IsPartyInventoryOperator())
	{
		UE_LOG(LogTCInteraction, Warning, TEXT("[RPC] 越权取物：玩家 %d 没有小队背包权限"), PlayerIndex);
		return;
	}

	if (UTCWorldLedgerSubsystem* Ledger = GetWorld() ? GetWorld()->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr)
	{
		if (Ledger->MoveItem(ContainerId, FName(TEXT("Player_Inventory")), ItemId, FMath::Max(1, Count)))
		{
			if (ContainerId == FName(TEXT("Cont_Supply_01")) && ItemId == FName(TEXT("Clue_DockLedger")))
			{
				Ledger->SetFact(FName(TEXT("Clue_DockLedger")), 1);
			}
			OnPlayerHUDDirty.Broadcast();
		}
	}
}

void ATCPlayerController::Server_LootAllFromContainer_Implementation(FName ContainerId)
{
	if (!IsPartyInventoryOperator())
	{
		UE_LOG(LogTCInteraction, Warning, TEXT("[RPC] 越权搜刮：玩家 %d 没有小队背包权限"), PlayerIndex);
		return;
	}

	if (UTCWorldLedgerSubsystem* Ledger = GetWorld() ? GetWorld()->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr)
	{
		if (Ledger->LootAllItems(ContainerId, FName(TEXT("Player_Inventory"))) > 0)
		{
			if (ContainerId == FName(TEXT("Cont_Supply_01")))
			{
				Ledger->SetFact(FName(TEXT("Clue_DockLedger")), 1);
			}
			OnPlayerHUDDirty.Broadcast();
		}
	}
}

void ATCPlayerController::Server_DropItem_Implementation(FName ItemId, int32 Count)
{
	if (!IsPartyInventoryOperator())
	{
		UE_LOG(LogTCInteraction, Warning, TEXT("[RPC] 越权丢弃：玩家 %d 没有小队背包权限"), PlayerIndex);
		return;
	}

	if (UTCWorldLedgerSubsystem* Ledger = GetWorld() ? GetWorld()->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr)
	{
		if (Ledger->ConsumeItem(FName(TEXT("Player_Inventory")), ItemId, FMath::Max(1, Count)))
		{
			OnPlayerHUDDirty.Broadcast();
		}
	}
}

void ATCPlayerController::Server_CancelConcentration_Implementation(const FTCEntityId& CharacterId)
{
	if (!CanControlCharacter(CharacterId))
	{
		UE_LOG(LogTCInteraction, Warning, TEXT("[RPC] 越权取消专注：玩家 %d 试图操作 %s"), PlayerIndex, *CharacterId.ToString());
		return;
	}

	if (UTCTurnManagerSubsystem* TurnManager = GetWorld() ? GetWorld()->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr)
	{
		if (TurnManager->CancelConcentration(CharacterId))
		{
			OnPlayerHUDDirty.Broadcast();
		}
	}
}

void ATCPlayerController::Server_SaveToSlot_Implementation(int32 SlotIndex)
{
	UWorld* World = GetWorld();
	UTCSaveSubsystem* SaveSys = (World && World->GetGameInstance()) ? World->GetGameInstance()->GetSubsystem<UTCSaveSubsystem>() : nullptr;
	UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
	if (!SaveSys || !HasSaveAuthority())
	{
		return;
	}

	if (SlotIndex < 0 || SlotIndex >= UTCSaveSubsystem::ManualSlotCount)
	{
		if (TurnManager)
		{
			TurnManager->EmitFeedback(NSLOCTEXT("TC", "SlotIndexInvalid", "存档位无效"), true);
		}
		return;
	}

	// 战斗中不允许存档：先攻队列、回合与回合内状态不在存档范围内，战时存档读回必然状态错乱
	if (TurnManager && TurnManager->IsInCombat())
	{
		TurnManager->EmitFeedback(NSLOCTEXT("TC", "QuickSaveBlockedInCombat", "战斗中无法存档，请先结束战斗"), true);
		return;
	}

	FString Error;
	const bool bSaved = SaveSys->SaveToSlot(SlotIndex, Error);
	if (TurnManager)
	{
		TurnManager->EmitFeedback(
			bSaved
				? FText::Format(NSLOCTEXT("TC", "SlotSaveOK", "存档完成（存档位 {0}）"), FText::AsNumber(SlotIndex + 1))
				: FText::Format(NSLOCTEXT("TC", "QuickSaveFail", "存档失败：{0}"), FText::FromString(Error)),
			!bSaved);
	}
}

void ATCPlayerController::Server_LoadFromSlot_Implementation(int32 SlotIndex)
{
	UWorld* World = GetWorld();
	UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
	if (SlotIndex < 0 || SlotIndex >= UTCSaveSubsystem::ManualSlotCount)
	{
		if (TurnManager)
		{
			TurnManager->EmitFeedback(NSLOCTEXT("TC", "SlotIndexInvalid", "存档位无效"), true);
		}
		return;
	}

	LoadFromSlotInternal(SlotIndex);
}

void ATCPlayerController::Server_LoadFromAutoSlot_Implementation(int32 AutoSlotIndex)
{
	UWorld* World = GetWorld();
	UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
	if (AutoSlotIndex < 1 || AutoSlotIndex > UTCSaveSubsystem::AutoSlotCount)
	{
		if (TurnManager)
		{
			TurnManager->EmitFeedback(NSLOCTEXT("TC", "SlotIndexInvalid", "存档位无效"), true);
		}
		return;
	}

	LoadFromSlotInternal(-AutoSlotIndex);
}

void ATCPlayerController::Server_DeleteSlot_Implementation(int32 SlotIndex)
{
	UWorld* World = GetWorld();
	UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
	if (!World || !HasSaveAuthority())
	{
		return;
	}

	const bool bDeleted = UTCSaveSubsystem::DeleteManualSlot(SlotIndex);
	if (TurnManager)
	{
		TurnManager->EmitFeedback(
			bDeleted
				? FText::Format(NSLOCTEXT("TC", "SlotDeleteOK", "已删除存档位 {0}"), FText::AsNumber(SlotIndex + 1))
				: NSLOCTEXT("TC", "SlotIndexInvalid", "存档位无效"),
			!bDeleted);
	}
	OnPlayerHUDDirty.Broadcast();
}

void ATCPlayerController::LoadFromSlotInternal(int32 SlotId)
{
	UWorld* World = GetWorld();
	UTCSaveSubsystem* SaveSys = (World && World->GetGameInstance()) ? World->GetGameInstance()->GetSubsystem<UTCSaveSubsystem>() : nullptr;
	UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
	if (!SaveSys || !HasSaveAuthority())
	{
		return;
	}

	// 读档前先中止当前战斗：战斗过程不入档，读回的一定是探索态存档
	if (TurnManager && TurnManager->IsInCombat())
	{
		TurnManager->AbortCombat();
	}

	const bool bIsAuto = SlotId < 0;
	const int32 FileIndex = bIsAuto ? -SlotId : SlotId;

	FString Error;
	const bool bLoaded = bIsAuto ? SaveSys->LoadFromAutoSlot(FileIndex, Error) : SaveSys->LoadFromSlot(FileIndex, Error);
	if (TurnManager)
	{
		const FText SlotLabel = bIsAuto
			? FText::Format(NSLOCTEXT("TC", "AutoSlotLabel", "自动存档 {0}"), FText::AsNumber(FileIndex))
			: FText::Format(NSLOCTEXT("TC", "ManualSlotLabel", "存档位 {0}"), FText::AsNumber(FileIndex + 1));
		TurnManager->EmitFeedback(
			bLoaded
				? FText::Format(NSLOCTEXT("TC", "QuickLoadOK", "读档成功（{0}）"), SlotLabel)
				: FText::Format(NSLOCTEXT("TC", "QuickLoadFail", "读档失败：{0}"), FText::FromString(Error)),
			!bLoaded);
	}
	OnPlayerHUDDirty.Broadcast();
}

void ATCPlayerController::HandleCheckpointWorldEvent(const FTCWorldEvent& Event)
{
	const bool bCombatVictory = Event.EventTag == TCTags::WorldEvent::CombatEnded && Event.PayloadInt == 1;
	const bool bDoorUnlocked = Event.EventTag == TCTags::WorldEvent::DoorUnlocked;
	const bool bQuestAdvanced = Event.EventTag == TCTags::WorldEvent::QuestAdvanced;
	if (!bCombatVictory && !bDoorUnlocked && !bQuestAdvanced)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// 延后一拍：等本次事件的所有监听方（尸体转换 / 掉落 / 日志）处理完再落盘
	const FString Reason = bCombatVictory ? FString(TEXT("战斗胜利"))
		: (bDoorUnlocked ? FString(TEXT("门已解锁")) : FString(TEXT("任务推进")));
	World->GetTimerManager().SetTimerForNextTick([WeakThis = TWeakObjectPtr<ATCPlayerController>(this), Reason]()
	{
		if (ATCPlayerController* Controller = WeakThis.Get())
		{
			Controller->PerformCheckpointAutoSave(Reason);
		}
	});
}

void ATCPlayerController::PerformCheckpointAutoSave(const FString& Reason)
{
	UWorld* World = GetWorld();
	UTCSaveSubsystem* SaveSys = (World && World->GetGameInstance()) ? World->GetGameInstance()->GetSubsystem<UTCSaveSubsystem>() : nullptr;
	UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	if (!World || !SaveSys || !Registry || !HasSaveAuthority())
	{
		return;
	}

	// 战斗过程不入档：战时写出的档读回必然状态错乱
	if (TurnManager && TurnManager->IsInCombat())
	{
		return;
	}

	// 小队有人阵亡时不写检查点：项目没有复活机制，别让最近的自动档把减员固化下来（手动存档不受限）
	for (const FTCEntityId& EntityId : Registry->GetAllEntityIds())
	{
		const ATCCharacterBase* Unit = Cast<ATCCharacterBase>(Registry->FindCharacter(EntityId));
		if (Unit && Unit->GetAssignedPlayerIndex() >= 0 && !Unit->IsCombatAlive())
		{
			UE_LOG(LogTCInteraction, Log, TEXT("[Save] 小队有成员阵亡，跳过检查点自动存档（%s）"), *Reason);
			return;
		}
	}

	// 同一段时间内多个检查点（通关结算 + 任务推进，或开门 + 任务推进）只落一档；
	// 冷却计时记在存档子系统上，出口结算自己写的那一档同样计入
	constexpr float CheckpointAutoSaveCooldownSeconds = 10.f;
	if (SaveSys->IsAutoSaveOnCooldown(CheckpointAutoSaveCooldownSeconds))
	{
		return;
	}

	FString Error;
	if (!SaveSys->AutoSave(Error, CheckpointAutoSaveCooldownSeconds))
	{
		UE_LOG(LogTCInteraction, Warning, TEXT("[Save] 检查点自动存档失败（%s）：%s"), *Reason, *Error);
		return;
	}

	UE_LOG(LogTCInteraction, Log, TEXT("[Save] 检查点自动存档（%s）"), *Reason);
	if (TurnManager)
	{
		TurnManager->EmitFeedback(
			FText::Format(NSLOCTEXT("TC", "CheckpointAutoSave", "自动存档：{0}"), FText::FromString(Reason)), false);
	}
}

void ATCPlayerController::Server_DebugAction_Implementation()
{
	ATCCharacterBase* ControlledChar = nullptr;
	if (!ResolveControlledCharacter(ControlledChar))
	{
		return;
	}

	UWorld* World = GetWorld();
	UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;

	if (!TurnManager || !TurnManager->IsInCombat())
	{
		if (ITCCombatTriggerService* Trigger = TCGetCombatTriggerService(this))
		{
			Trigger->TriggerEncounter(FName(TEXT("Enc_VS_DockGate")), ControlledChar->GetEntityId(), false);
		}
		return;
	}

	UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	FTCEntityId BestTarget;
	float BestDistance = TNumericLimits<float>::Max();

	for (const FTCInitiativeEntry& Entry : TurnManager->GetInitiativeOrder())
	{
		if (Entry.PlayerIndex >= 0 || !Entry.bAlive)
		{
			continue;
		}
		if (AActor* Candidate = Registry ? Registry->FindCharacter(Entry.EntityId) : nullptr)
		{
			const float Distance = FVector::Dist(ControlledChar->GetActorLocation(), Candidate->GetActorLocation());
			if (Distance < BestDistance)
			{
				BestDistance = Distance;
				BestTarget = Entry.EntityId;
			}
		}
	}

	if (!BestTarget.IsValid())
	{
		return;
	}

	FTCCombatActionProposal Proposal;
	Proposal.ActorId = ControlledChar->GetEntityId();
	const bool bPreferRanged = ControlledChar->GetTCAbilitySystem()
		&& ControlledChar->GetTCAbilitySystem()->HasMatchingGameplayTag(TCTags::Combat::Ranged);
	Proposal.AbilityId = UTCCombatActionCatalog::GetDefaultAttackActionId(
		this, ControlledChar->GetEntityId(), bPreferRanged);
	if (Proposal.AbilityId.IsNone())
	{
		return;
	}
	Proposal.TargetEntityId = BestTarget;
	TurnManager->SubmitProposal(Proposal, PlayerIndex);
}

void ATCPlayerController::EnsureCameraRig()
{
	UWorld* World = GetWorld();
	if (!World || CameraRig || IsRunningDedicatedServer())
	{
		return;
	}

	const FVector StartFocus = GetPawn() ? GetPawn()->GetActorLocation() : FVector(-950.f, 0.f, 96.f);
	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = this;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	CameraRig = World->SpawnActor<ATCCameraRigActor>(ATCCameraRigActor::StaticClass(), StartFocus, FRotator::ZeroRotator, SpawnParams);
	if (CameraRig)
	{
		CameraRig->FocusOnLocation(StartFocus, true);
		SetViewTarget(CameraRig);
	}
}

void ATCPlayerController::FocusCameraOnControlled()
{
	if (CameraRig && GetPawn())
	{
		CameraRig->FocusOnLocation(GetPawn()->GetActorLocation(), false);
	}
}

void ATCPlayerController::HandleTurnStartedForCamera(FTCEntityId EntityId, int32 Round)
{
	if (!CameraRig || !IsLocalController())
	{
		return;
	}

	UWorld* World = GetWorld();
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
	if (!Registry || !TurnManager)
	{
		return;
	}

	// 我方回合：镜头回到自己并开启跟随；敌方回合：镜头推到行动者，
	// 否则高台弩手在画面外放箭时，玩家只会看到血条莫名下降。
	if (TurnManager->GetActivePlayerIndex() >= 0)
	{
		if (APawn* ControlledPawn = GetPawn())
		{
			CameraRig->SetFollowTarget(ControlledPawn, false);
			CameraRig->FocusOnLocation(ControlledPawn->GetActorLocation(), false);
			return;
		}
	}

	if (AActor* ActiveActor = Registry->FindCharacter(EntityId))
	{
		CameraRig->SetFollowTarget(ActiveActor, false);
		CameraRig->FocusOnLocation(ActiveActor->GetActorLocation(), false);
	}
}

void ATCPlayerController::HandleCombatImpactForCamera(FVector WorldLocation, bool bCritical, bool bIsHeal)
{
	if (!CameraRig || !IsLocalController())
	{
		return;
	}

	// 只震一点：暴击明显、普通命中轻微、治疗不震（治疗已有绿光与音效）
	const float Amplitude = bIsHeal ? 0.f : (bCritical ? 10.f : 4.5f);
	CameraRig->AddShake(Amplitude, bCritical ? 0.24f : 0.14f);
}

void ATCPlayerController::HandleReactionPromptState(bool bOpened, FText MoverName, int32 ReactorCount)
{
	// 提示开着时把 1/2 从"选技能"手里拿走，避免作答的同时顺手选中一个法术
	bReactionPromptOpen = bOpened;
	(void)MoverName;
	(void)ReactorCount;
}

void ATCPlayerController::FocusOrSwitchPartyEntity(const FTCEntityId& TargetEntityId)
{
	if (!TargetEntityId.IsValid())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const UTCTurnManagerSubsystem* TurnManager = World->GetSubsystem<UTCTurnManagerSubsystem>();
	if (TurnManager && TurnManager->IsInCombat())
	{
		if (const UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>())
		{
			if (const AActor* Target = Registry->FindCharacter(TargetEntityId))
			{
				if (CameraRig)
				{
					CameraRig->FocusOnLocation(Target->GetActorLocation(), false);
				}
			}
		}
		return;
	}

	Server_SwitchPartyMember(TargetEntityId);
}

void ATCPlayerController::Server_SwitchPartyMember_Implementation(const FTCEntityId& TargetEntityId)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() != NM_Standalone)
	{
		return;
	}

	UTCTurnManagerSubsystem* TurnManager = World->GetSubsystem<UTCTurnManagerSubsystem>();
	if (TurnManager && TurnManager->IsInCombat())
	{
		return;
	}

	UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	ATCPartyCharacter* NewLeader = Registry ? Cast<ATCPartyCharacter>(Registry->FindCharacter(TargetEntityId)) : nullptr;
	if (!NewLeader || !NewLeader->IsCombatAlive())
	{
		return;
	}

	if (GetPawn() != NewLeader)
	{
		Possess(NewLeader);
	}

	int32 Slot = 0;
	for (TActorIterator<ATCPartyCharacter> It(World); It; ++It)
	{
		ATCPartyCharacter* Member = *It;
		if (!Member || !Member->IsCombatAlive())
		{
			continue;
		}
		if (UTCExplorationMovementComponent* Explore = Member->FindComponentByClass<UTCExplorationMovementComponent>())
		{
			if (Member == NewLeader)
			{
				Explore->ClearFollowTarget();
			}
			else
			{
				Explore->SetFollowTarget(NewLeader, Slot++);
			}
		}
	}
}

void ATCPlayerController::Server_AttackOrApproachTarget_Implementation(const FTCEntityId& TargetEntityId, FName AbilityId)
{
	ATCCharacterBase* ControlledChar = nullptr;
	if (!ResolveControlledCharacter(ControlledChar) || !TargetEntityId.IsValid())
	{
		return;
	}

	UWorld* World = GetWorld();
	UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	UTCGridSubsystem* Grid = World ? World->GetSubsystem<UTCGridSubsystem>() : nullptr;
	if (!TurnManager || !TurnManager->IsInCombat() || !Registry || !Grid)
	{
		return;
	}

	AActor* TargetActor = Registry->FindCharacter(TargetEntityId);
	UTCAbilitySystemComponent* SourceASC = ControlledChar->GetTCAbilitySystem();
	UTCAttributeSet* SourceAttrs = ControlledChar->GetAttributeSet();
	if (!TargetActor || !SourceASC || !SourceAttrs)
	{
		return;
	}

	if (UTCCombatMovementComponent* MoveComp = ControlledChar->FindComponentByClass<UTCCombatMovementComponent>())
	{
		MoveComp->OnPathFinished.RemoveAll(this);
	}

	// 未显式选招（智能点击）时按"接近 + 近战"处理；远程只有在技能栏明确选中时才用，
	// 否则玩家点一下远处的敌人，角色会莫名其妙掏弩射击或反向冲过去。
	const bool bPreferRanged = SourceASC->HasMatchingGameplayTag(TCTags::Combat::Ranged);
	const FName EffectiveAbility = !AbilityId.IsNone()
		? AbilityId
		: UTCCombatActionCatalog::GetDefaultAttackActionId(this, ControlledChar->GetEntityId(), bPreferRanged);
	if (EffectiveAbility.IsNone())
	{
		return;
	}
	const FTCCombatActionDef* Def = UTCCombatActionCatalog::FindActionDef(EffectiveAbility);
	const int32 ReachCells = Def ? FMath::Max(1, Def->RangeCells) : 1;

	const float HalfHeight = ControlledChar->GetCapsuleComponent() ? ControlledChar->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() : 96.f;
	const FTCCellCoord SelfCell = Grid->WorldToCell(ControlledChar->GetActorLocation() - FVector(0.f, 0.f, HalfHeight));
	const FTCCellCoord TargetCell = Grid->WorldToCell(TargetActor->GetActorLocation() - FVector(0.f, 0.f, HalfHeight));
	if (!SelfCell.IsValid() || !TargetCell.IsValid())
	{
		return;
	}

	const int32 Chebyshev = FMath::Max(FMath::Abs(SelfCell.X - TargetCell.X), FMath::Abs(SelfCell.Y - TargetCell.Y));
	if (Chebyshev <= ReachCells)
	{
		FTCCombatActionProposal Proposal;
		Proposal.ActorId = ControlledChar->GetEntityId();
		Proposal.AbilityId = EffectiveAbility;
		Proposal.TargetEntityId = TargetEntityId;
		TurnManager->SubmitProposal(Proposal, PlayerIndex);
		return;
	}

	// 只有"必须贴身"的动作才允许自动走近。远程射击/法术超出射程时一律原地提示，
	// 绝不替玩家把角色一路挪到敌人身边（旧实现只按距离判断，导致按下射击却冲到脸上）。
	const bool bMeleeAction = Def && UTCCombatActionCatalog::IsMeleeAction(*Def);
	if (!bMeleeAction)
	{
		const FText ActionName = Def ? Def->DisplayName : FText::FromName(EffectiveAbility);
		TurnManager->EmitFeedback(FText::Format(
			NSLOCTEXT("TC", "OutOfRangeNoApproach", "目标超出「{0}」射程（{1} 格 > {2} 格）：请先移动靠近，或改用近战"),
			ActionName, FText::AsNumber(Chebyshev), FText::AsNumber(ReachCells)), true);
		return;
	}

	const int32 Budget = FMath::RoundToInt(SourceAttrs->GetMovementBudgetUnits());
	FTCGridPathFilter Filter;
	Filter.IgnoredEntities.Add(ControlledChar->GetEntityId());
	const TArray<FTCReachableCellInfo> Reachable = Grid->QueryReachableCells(SelfCell, Budget, Filter);

	FTCCellCoord BestCell = SelfCell;
	int32 BestCheb = Chebyshev;
	int32 BestCost = MAX_int32;
	const FVector TargetFoot = TargetActor->GetActorLocation() - FVector(0.f, 0.f, HalfHeight);
	for (const FTCReachableCellInfo& Info : Reachable)
	{
		if (Info.Cell == SelfCell)
		{
			continue;
		}
		const int32 DistCheb = FMath::Max(FMath::Abs(Info.Cell.X - TargetCell.X), FMath::Abs(Info.Cell.Y - TargetCell.Y));

		// 只接受"真正更接近目标"的格。旧实现在等距时也接受（代价比 MAX_int32 小即命中），
		// 被障碍挡路时角色会横移到一样远的格子，白白耗掉移动力。
		const bool bCloser = DistCheb < BestCheb;
		const bool bSameBestDistance = (DistCheb == BestCheb) && (BestCheb < Chebyshev);
		if (!bCloser && !bSameBestDistance)
		{
			continue;
		}

		// 走过去以后必须打得着：目标被全掩体挡住的格子不选（贴着墙绕过去也砍不到）
		const FTCVisionResult ApproachVision = Grid->QueryVisionAndCover(Grid->CellToWorld(Info.Cell), TargetFoot);
		if (!ApproachVision.bHasLineOfSight || ApproachVision.Cover == ETCCoverLevel::Total)
		{
			continue;
		}

		if (bCloser || Info.CostUnits < BestCost)
		{
			BestCell = Info.Cell;
			BestCheb = DistCheb;
			BestCost = Info.CostUnits;
		}
	}

	if (BestCell == SelfCell)
	{
		TurnManager->EmitFeedback(NSLOCTEXT("TC", "CantReachTarget", "移动力不足，无法接近该目标"), true);
		return;
	}

	FTCCombatActionProposal MoveProp;
	MoveProp.ActorId = ControlledChar->GetEntityId();
	MoveProp.AbilityId = FName(TEXT("Move"));
	MoveProp.TargetCell = BestCell;

	if (TurnManager->SubmitProposal(MoveProp, PlayerIndex))
	{
		if (BestCheb <= ReachCells)
		{
			if (UTCCombatMovementComponent* MoveComp = ControlledChar->FindComponentByClass<UTCCombatMovementComponent>())
			{
				const FTCEntityId ActorId = ControlledChar->GetEntityId();
				const int32 CallerIdx = PlayerIndex;
				TWeakObjectPtr<UTCTurnManagerSubsystem> WeakTM(TurnManager);
				TWeakObjectPtr<ATCCharacterBase> WeakChar(ControlledChar);
				MoveComp->OnPathFinished.AddWeakLambda(this, [WeakTM, WeakChar, ActorId, TargetEntityId, EffectiveAbility, CallerIdx](bool bCompleted)
				{
					UTCTurnManagerSubsystem* TM = WeakTM.Get();
					ATCCharacterBase* Char = WeakChar.Get();
					if (bCompleted && TM && TM->IsInCombat() && Char && Char->IsCombatAlive())
					{
						FTCCombatActionProposal AtkProp;
						AtkProp.ActorId = ActorId;
						AtkProp.AbilityId = EffectiveAbility;
						AtkProp.TargetEntityId = TargetEntityId;
						TM->SubmitProposal(AtkProp, CallerIdx);
					}
				});
			}
		}
	}
}

bool ATCPlayerController::TryOpenOrExecuteInteraction(AActor* HitActor, ATCCharacterBase* ControlledChar)
{
	if (!HitActor || !ControlledChar || !HitActor->Implements<UTCInteractable>())
	{
		return false;
	}

	FTCEntityId TargetEntityId;
	FText DisplayTitle;
	FName DirectLootContainerId;
	if (const ATCInteractableActor* Obj = Cast<ATCInteractableActor>(HitActor))
	{
		TargetEntityId = Obj->EntityId;
		DisplayTitle = Obj->DisplayName.IsEmpty() ? FText::FromName(Obj->EntityId.Id) : Obj->DisplayName;
		DirectLootContainerId = Obj->LootContainerId;
	}
	else if (const ITCCombatant* Combatant = Cast<ITCCombatant>(HitActor))
	{
		TargetEntityId = Combatant->GetEntityId();
		DisplayTitle = FText::FromString(UTCItemCatalog::GetCharacterProfile(TargetEntityId).DisplayName);
		if (!Combatant->IsCombatAlive())
		{
			DirectLootContainerId = FName(*FString::Printf(TEXT("Corpse_%s"), *TargetEntityId.ToString()));
			DisplayTitle = FText::FromString(UTCItemCatalog::GetCharacterProfile(TargetEntityId).DisplayName + TEXT(" 的尸体"));
		}
	}

	if (!TargetEntityId.IsValid())
	{
		return false;
	}

	const ITCInteractable* Interactable = Cast<ITCInteractable>(HitActor);
	const TArray<FTCAffordanceOption> Options = Interactable ? Interactable->GetAffordanceOptions(ControlledChar->GetEntityId()) : TArray<FTCAffordanceOption>();
	if (Options.Num() == 0)
	{
		return false;
	}

	UWorld* World = GetWorld();
	UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
	const bool bInCombat = TurnManager && TurnManager->IsInCombat();
	const float Dist = FVector::Dist2D(ControlledChar->GetActorLocation(), HitActor->GetActorLocation());
	if (Dist > ATCInteractableActor::InteractReachCm)
	{
		if (bInCombat)
		{
			// 战斗中不替玩家移动（移动要走提案、耗移动力、可能触发借机攻击），只提示先靠近
			TurnManager->EmitFeedback(NSLOCTEXT("TC", "InteractTooFarInCombat", "距离太远，无法交互：请先移动到目标旁边"), true);
			return true;
		}

		PendingInteractActor = HitActor;
		const FVector ApproachDir = (ControlledChar->GetActorLocation() - HitActor->GetActorLocation()).GetSafeNormal2D();
		const FVector ApproachPos = HitActor->GetActorLocation() + ApproachDir * 140.f;
		Server_RequestExploreMove(ApproachPos);
		return true;
	}

	// 对话优先：能交谈的 NPC 直接进对话，不再先弹"交谈/扒窃/动手"三选一。
	// 扒窃与开战改由对话内选项承载（见 D_VS_GateGuard.sud 的"顺手牵羊"与红色威胁检定），
	// 无对话脚本的对象仍回退到动词菜单（箱子/尸体/门等）。
	if (const FTCAffordanceOption* TalkOption = Options.FindByPredicate([](const FTCAffordanceOption& Option)
	{
		return Option.VerbId == FName(TEXT("Talk"));
	}))
	{
		if (TalkOption->bEnabled)
		{
			Server_ExecuteAffordance(TargetEntityId, FName(TEXT("Talk")));
			return true;
		}
	}

	if (Options.Num() > 1 && OnVerbMenuRequested.IsBound())
	{
		OnVerbMenuRequested.Broadcast(TargetEntityId, DisplayTitle, Options);
		return true;
	}

	for (const FTCAffordanceOption& Option : Options)
	{
		if (Option.bEnabled)
		{
			if (Option.VerbId == FName(TEXT("Loot")) && !DirectLootContainerId.IsNone() && OnLootContainerRequested.IsBound())
			{
				OnLootContainerRequested.Broadcast(DirectLootContainerId, DisplayTitle);
				return true;
			}
			Server_ExecuteAffordance(TargetEntityId, Option.VerbId);
			return true;
		}
	}

	return false;
}

void ATCPlayerController::TickPendingInteraction(float /*DeltaTime*/)
{
	AActor* Target = PendingInteractActor.Get();
	if (!Target)
	{
		PendingInteractActor.Reset();
		return;
	}

	ATCCharacterBase* ControlledChar = nullptr;
	if (!ResolveControlledCharacter(ControlledChar))
	{
		PendingInteractActor.Reset();
		return;
	}

	if (FVector::Dist2D(ControlledChar->GetActorLocation(), Target->GetActorLocation()) <= 260.f)
	{
		PendingInteractActor.Reset();
		Server_StopExploreMove();
		TryOpenOrExecuteInteraction(Target, ControlledChar);
	}
}

void ATCPlayerController::TickStealthDetection()
{
	UWorld* World = GetWorld();
	if (!World || !HasAuthority())
	{
		return;
	}

	UTCTurnManagerSubsystem* TurnManager = World->GetSubsystem<UTCTurnManagerSubsystem>();
	if (TurnManager && TurnManager->IsInCombat())
	{
		return;
	}

	ITCGridQueryService* Grid = TCGetGridQueryService(this);
	UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>();
	UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	ITCRuleQueryService* Rules = TCGetRuleQueryService(this);
	if (!Grid || !Ledger || !Registry || !Rules)
	{
		return;
	}

	// 近距离必然暴露；超出该距离时，潜行者用一次隐匿检定对抗守卫的被动察觉。
	// 旧实现是"蹲着进入 24m 视锥即被发现"，隐匿技能毫无作用。
	constexpr float AutoDetectDistanceCm = 500.f;

	TArray<ATCCharacterBase*> Sneakers;
	TArray<ATCCharacterBase*> Observers;
	for (TActorIterator<ATCCharacterBase> It(World); It; ++It)
	{
		ATCCharacterBase* Unit = *It;
		if (!Unit || !Unit->IsCombatAlive())
		{
			continue;
		}
		if (Unit->GetAssignedPlayerIndex() >= 0)
		{
			// 公开行走不算潜行：守卫看得见也不构成敌意，只有处于潜行姿态的成员才参与察觉判定
			if (Unit->IsStealthMode())
			{
				Sneakers.Add(Unit);
			}
		}
		else
		{
			Observers.Add(Unit);
		}
	}

	for (ATCCharacterBase* Sneaker : Sneakers)
	{
		for (ATCCharacterBase* Observer : Observers)
		{
			if (Observer->GetFactionTag() == Sneaker->GetFactionTag())
			{
				continue;
			}
			if (FVector::Dist2D(Observer->GetActorLocation(), Sneaker->GetActorLocation()) > TCGridSamples::StealthMaxDistanceCm)
			{
				continue;
			}

			const FTCStealthVisionResult Stealth = Grid->QueryStealthDetection(
				Observer->GetActorLocation(),
				Observer->GetActorForwardVector(),
				Sneaker->GetActorLocation());

			const FString PairKey = Observer->GetEntityId().Id.ToString() + TEXT("|") + Sneaker->GetEntityId().Id.ToString();
			if (!Stealth.bInsideCone || Stealth.bOccluded)
			{
				// 脱离视线：本次暴露结束，下次再进入视锥需要重新掷骰
				StealthSightings.Remove(PairKey);
				continue;
			}

			bool bDetectedNow = true;
			if (Stealth.DistanceCm > AutoDetectDistanceCm)
			{
				FTCStealthSighting& Sighting = StealthSightings.FindOrAdd(PairKey);
				if (!Sighting.bActive)
				{
					// 同一次"持续可见"只掷一次；每次新的暴露序号递增，既不重复刷骰也不给读档刷骰留口子
					const int32 ExposureIndex = StealthExposureCounts.FindOrAdd(PairKey);
					FTCRollRequest Request;
					Request.RollerId = Sneaker->GetEntityId();
					Request.CheckOrSkillTag = TCTags::Skill::Stealth;
					Request.DC = FMath::Max(10, Rules->GetPassiveSkillScore(Observer->GetEntityId(), TCTags::Skill::Perception));
					Request.ContextSeedKey = FName(*FString::Printf(TEXT("Stealth:%s:%d"), *PairKey, ExposureIndex));

					const FTCRollResult Roll = Rules->ExecuteDeterministicRoll(Request);
					Sighting.bActive = true;
					Sighting.bUnnoticed = Roll.bSuccess;
					++StealthExposureCounts.FindOrAdd(PairKey);

					UE_LOG(LogTCInteraction, Log, TEXT("[Stealth] %s 对 %s 隐匿检定 %s（骰 %d + %d = %d vs 被动察觉 DC %d）"),
						*Sneaker->GetEntityId().ToString(), *Observer->GetEntityId().ToString(),
						Roll.bSuccess ? TEXT("成功") : TEXT("失败"), Roll.ChosenDie, Roll.TotalBonus, Roll.FinalTotal, Roll.DC);
				}
				bDetectedNow = !Sighting.bUnnoticed;
			}

			if (!bDetectedNow)
			{
				continue;
			}

			StealthSightings.Remove(PairKey);
			// 用 SetStealthMode 退出姿态：旧实现直接 UnCrouch，胶囊起来了但潜行标志还挂着
			Sneaker->SetStealthMode(false);
			Ledger->SetNPCAlertLevel(Observer->GetEntityId(), ETCAlertLevel::Hostile);
			UE_LOG(LogTCInteraction, Log, TEXT("[Stealth] %s 潜行被 %s 发觉，触发遭遇战"),
				*Sneaker->GetEntityId().ToString(), *Observer->GetEntityId().ToString());
			if (TurnManager)
			{
				TurnManager->EmitFeedback(FText::Format(
					NSLOCTEXT("TC", "StealthSpotted", "{0} 的潜行被 {1} 察觉！"),
					FText::FromString(UTCItemCatalog::GetCharacterProfile(Sneaker->GetEntityId()).DisplayName),
					FText::FromString(UTCItemCatalog::GetCharacterProfile(Observer->GetEntityId()).DisplayName)), true);
			}
			if (ITCCombatTriggerService* CombatTrigger = TCGetCombatTriggerService(this))
			{
				CombatTrigger->TriggerEncounter(FName(TEXT("Enc_VS_DockGate")), Observer->GetEntityId(), false);
			}
			return;
		}
	}
}
