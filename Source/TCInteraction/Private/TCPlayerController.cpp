// Copyright TheChiBaCity. All Rights Reserved.

#include "TCPlayerController.h"
#include "TCCameraRigActor.h"
#include "TCCharacterBase.h"
#include "TCPartyCharacter.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCCombatActionCatalog.h"
#include "TCItemCatalog.h"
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
		if (UTCDialogueManagerSubsystem* DialogueManager = World->GetSubsystem<UTCDialogueManagerSubsystem>())
		{
			DialogueManager->OnViewUpdated.RemoveAll(this);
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

	const FKey HotkeyKeys[9] = {
		EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five,
		EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine
	};
	HotkeyActions.Reset();
	for (int32 i = 0; i < 9; ++i)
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

	for (int32 i = 0; i < 9; ++i)
	{
		DefaultContext->MapKey(HotkeyActions[i], HotkeyKeys[i]);
	}

	UE_LOG(LogTCInteraction, Log, TEXT("[Input] 运行时 IMC 装配完成（CRPG 镜头 + 1-9 战斗热键 + I/K/J/Esc 面板）"));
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
	SelectCombatAction(FName(TEXT("Attack")));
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

	UWorld* World = GetWorld();
	UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
	UTCDialogueManagerSubsystem* DialogueManager = World ? World->GetSubsystem<UTCDialogueManagerSubsystem>() : nullptr;
	if (!TurnManager || !TurnManager->IsInCombat() || bWorldInputBlockedByUI || (DialogueManager && DialogueManager->IsDialogueActive()))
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
			const FName DefaultAtk = (ControlledChar->GetTCAbilitySystem()
				&& ControlledChar->GetTCAbilitySystem()->HasMatchingGameplayTag(TCTags::Combat::Ranged))
				? FName(TEXT("RangedAttack"))
				: FName(TEXT("Attack"));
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
	if (bWorldInputBlockedByUI)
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
						if (ChosenAbility == FName(TEXT("Attack")) || ChosenAbility == FName(TEXT("RangedAttack")) || ChosenAbility == FName(TEXT("PowerStrike")))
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
	if (bWorldInputBlockedByUI)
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

void ATCPlayerController::HandleCrouch()
{
	if (bWorldInputBlockedByUI)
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

void ATCPlayerController::HandleEndTurn()
{
	UWorld* World = GetWorld();
	UTCDialogueManagerSubsystem* DialogueManager = World ? World->GetSubsystem<UTCDialogueManagerSubsystem>() : nullptr;
	if (DialogueManager && DialogueManager->IsDialogueActive())
	{
		Server_ContinueDialogue();
		return;
	}

	if (bWorldInputBlockedByUI)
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

	if (bWorldInputBlockedByUI)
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

	FHitResult Hit;
	if (GetHitResultUnderCursor(ECC_TC_Interaction, false, Hit))
	{
		if (ATCCharacterBase* HitChar = Cast<ATCCharacterBase>(Hit.GetActor()))
		{
			if (HitChar->IsCombatAlive() && HitChar->GetFactionTag() != ControlledChar->GetFactionTag())
			{
				UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
				if (TurnManager && TurnManager->IsInCombat())
				{
					Server_AttackOrApproachTarget(HitChar->GetEntityId(), NAME_None);
				}
				else
				{
					Server_ExecuteAffordance(HitChar->GetEntityId(), FName(TEXT("Attack")));
				}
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
	if (bWorldInputBlockedByUI)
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
	if (CameraRig && !bWorldInputBlockedByUI)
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
	if (CameraRig && !bWorldInputBlockedByUI && !FMath::IsNearlyZero(Axis))
	{
		CameraRig->AdjustZoom(Axis);
	}
}

void ATCPlayerController::HandleRotateCameraLeft()
{
	if (CameraRig && !bWorldInputBlockedByUI)
	{
		CameraRig->AddYawRotation(-25.f);
	}
}

void ATCPlayerController::HandleRotateCameraRight()
{
	if (CameraRig && !bWorldInputBlockedByUI)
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
		if (!DialogueManager->IsDialogueActive())
		{
			return;
		}
		DialogueManager->EndDialogue();
	}
}

void ATCPlayerController::Server_ToggleDialogueAssist_Implementation(FName AssistId)
{	ATCCharacterBase* ControlledChar = nullptr;
	if (!ResolveControlledCharacter(ControlledChar))
	{
		return;
	}

	if (UTCDialogueManagerSubsystem* DialogueManager = GetWorld() ? GetWorld()->GetSubsystem<UTCDialogueManagerSubsystem>() : nullptr)
	{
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

void ATCPlayerController::Server_SetCrouch_Implementation(bool bCrouch)
{
	ATCCharacterBase* ControlledChar = nullptr;
	if (!ResolveControlledCharacter(ControlledChar))
	{
		return;
	}

	ControlledChar->SetStealthMode(bCrouch);
	OnPlayerHUDDirty.Broadcast();
}

void ATCPlayerController::Server_EquipItem_Implementation(const FTCEntityId& CharacterId, ETCEquipSlot Slot, FName ItemId)
{
	UWorld* World = GetWorld();
	UTCWorldLedgerSubsystem* Ledger = World ? World->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr;
	if (!Ledger)
	{
		return;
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
	if (UTCWorldLedgerSubsystem* Ledger = GetWorld() ? GetWorld()->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr)
	{
		if (Ledger->UnequipSlotToContainer(CharacterId, Slot, FName(TEXT("Player_Inventory"))))
		{
			OnPlayerHUDDirty.Broadcast();
		}
	}
}

void ATCPlayerController::Server_UseConsumableItem_Implementation(const FTCEntityId& CharacterId, FName ItemId)
{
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
	if (UTCTurnManagerSubsystem* TurnManager = GetWorld() ? GetWorld()->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr)
	{
		if (TurnManager->CancelConcentration(CharacterId))
		{
			OnPlayerHUDDirty.Broadcast();
		}
	}
}

void ATCPlayerController::Server_QuickSave_Implementation()
{
	UWorld* World = GetWorld();
	UTCSaveSubsystem* SaveSys = (World && World->GetGameInstance()) ? World->GetGameInstance()->GetSubsystem<UTCSaveSubsystem>() : nullptr;
	UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
	if (!SaveSys)
	{
		return;
	}

	FString Error;
	const bool bSaved = SaveSys->SaveToSlot(0, Error);
	if (TurnManager)
	{
		TurnManager->EmitFeedback(
			bSaved ? NSLOCTEXT("TC", "QuickSaveOK", "快速存档完成（槽位 0）")
			       : FText::Format(NSLOCTEXT("TC", "QuickSaveFail", "存档失败：{0}"), FText::FromString(Error)),
			!bSaved);
	}
}

void ATCPlayerController::Server_QuickLoad_Implementation()
{
	UWorld* World = GetWorld();
	UTCSaveSubsystem* SaveSys = (World && World->GetGameInstance()) ? World->GetGameInstance()->GetSubsystem<UTCSaveSubsystem>() : nullptr;
	UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
	if (!SaveSys)
	{
		return;
	}

	FString Error;
	const bool bLoaded = SaveSys->LoadFromSlot(0, Error);
	if (TurnManager)
	{
		TurnManager->EmitFeedback(
			bLoaded ? NSLOCTEXT("TC", "QuickLoadOK", "快速读档成功（槽位 0）")
			        : FText::Format(NSLOCTEXT("TC", "QuickLoadFail", "读档失败：{0}"), FText::FromString(Error)),
			!bLoaded);
	}
	OnPlayerHUDDirty.Broadcast();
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
	Proposal.AbilityId = FName(TEXT("Attack"));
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

	const FName EffectiveAbility = !AbilityId.IsNone()
		? AbilityId
		: (SourceASC->HasMatchingGameplayTag(TCTags::Combat::Ranged) ? FName(TEXT("RangedAttack")) : FName(TEXT("Attack")));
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

	const int32 Budget = FMath::RoundToInt(SourceAttrs->GetMovementBudgetUnits());
	FTCGridPathFilter Filter;
	Filter.IgnoredEntities.Add(ControlledChar->GetEntityId());
	const TArray<FTCReachableCellInfo> Reachable = Grid->QueryReachableCells(SelfCell, Budget, Filter);

	FTCCellCoord BestCell = SelfCell;
	int32 BestCheb = Chebyshev;
	int32 BestCost = MAX_int32;
	for (const FTCReachableCellInfo& Info : Reachable)
	{
		if (Info.Cell == SelfCell)
		{
			continue;
		}
		const int32 DistCheb = FMath::Max(FMath::Abs(Info.Cell.X - TargetCell.X), FMath::Abs(Info.Cell.Y - TargetCell.Y));
		if (DistCheb < BestCheb || (DistCheb == BestCheb && Info.CostUnits < BestCost))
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
	const UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
	const bool bInCombat = TurnManager && TurnManager->IsInCombat();
	const float Dist = FVector::Dist2D(ControlledChar->GetActorLocation(), HitActor->GetActorLocation());
	if (Dist > 260.f && !bInCombat)
	{
		PendingInteractActor = HitActor;
		const FVector ApproachDir = (ControlledChar->GetActorLocation() - HitActor->GetActorLocation()).GetSafeNormal2D();
		const FVector ApproachPos = HitActor->GetActorLocation() + ApproachDir * 140.f;
		Server_RequestExploreMove(ApproachPos);
		return true;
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

	ATCCharacterBase* ControlledChar = nullptr;
	if (!ResolveControlledCharacter(ControlledChar) || !ControlledChar->IsStealthMode() || !ControlledChar->IsCombatAlive())
	{
		return;
	}

	ITCGridQueryService* Grid = TCGetGridQueryService(this);
	UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>();
	if (!Grid || !Ledger)
	{
		return;
	}

	for (TActorIterator<ATCCharacterBase> It(World); It; ++It)
	{
		ATCCharacterBase* Guard = *It;
		if (!Guard || !Guard->IsCombatAlive() || Guard->GetFactionTag() == ControlledChar->GetFactionTag())
		{
			continue;
		}

		if (FVector::Dist2D(Guard->GetActorLocation(), ControlledChar->GetActorLocation()) > 1600.f)
		{
			continue;
		}

		const FTCStealthVisionResult Stealth = Grid->QueryStealthDetection(
			Guard->GetActorLocation(),
			Guard->GetActorForwardVector(),
			ControlledChar->GetActorLocation());

		if (Stealth.bDetected)
		{
			ControlledChar->UnCrouch();
			Ledger->SetNPCAlertLevel(Guard->GetEntityId(), ETCAlertLevel::Hostile);
			UE_LOG(LogTCInteraction, Log, TEXT("[Stealth] %s 潜行被 %s 发觉，触发遭遇战"),
				*ControlledChar->GetEntityId().ToString(), *Guard->GetEntityId().ToString());
			if (ITCCombatTriggerService* CombatTrigger = TCGetCombatTriggerService(this))
			{
				CombatTrigger->TriggerEncounter(FName(TEXT("Enc_VS_DockGate")), Guard->GetEntityId(), false);
			}
			break;
		}
	}
}
