// Copyright TheChiBaCity. All Rights Reserved.

#include "TCPlayerController.h"
#include "TCCameraRigActor.h"
#include "TCCharacterBase.h"
#include "TCPartyCharacter.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCExplorationMovementComponent.h"
#include "TCCombatMovementComponent.h"
#include "TCInteractableActor.h"
#include "TCTurnManagerSubsystem.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCDialogueManagerSubsystem.h"
#include "TCSceneSetupSubsystem.h"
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

	// Server：订阅对话视图广播，逐帧转发给本客户端（含观战队友）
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
	if (const IConsoleVariable* AutoExposure = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DefaultFeature.AutoExposure")))
	{
		UE_LOG(LogTCInteraction, Log, TEXT("[CameraDiag] r.DefaultFeature.AutoExposure=%s"), *AutoExposure->GetString());
	}
	if (const IConsoleVariable* ExposureMethod = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DefaultFeature.AutoExposure.Method")))
	{
		UE_LOG(LogTCInteraction, Log, TEXT("[CameraDiag] AutoExposure.Method=%s"), *ExposureMethod->GetString());
	}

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
	ForwardAction = MakeBoolAction(TEXT("IA_TC_Forward"));
	BackwardAction = MakeBoolAction(TEXT("IA_TC_Backward"));
	LeftAction = MakeBoolAction(TEXT("IA_TC_Left"));
	RightAction = MakeBoolAction(TEXT("IA_TC_Right"));
	RotateLeftAction = MakeBoolAction(TEXT("IA_TC_RotateLeft"));
	RotateRightAction = MakeBoolAction(TEXT("IA_TC_RotateRight"));
	OrbitHoldAction = MakeBoolAction(TEXT("IA_TC_OrbitHold"));
	Hotkey1Action = MakeBoolAction(TEXT("IA_TC_Hotkey1"));
	Hotkey2Action = MakeBoolAction(TEXT("IA_TC_Hotkey2"));
	Hotkey3Action = MakeBoolAction(TEXT("IA_TC_Hotkey3"));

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
	DefaultContext->MapKey(ForwardAction, EKeys::W);
	DefaultContext->MapKey(BackwardAction, EKeys::S);
	DefaultContext->MapKey(LeftAction, EKeys::A);
	DefaultContext->MapKey(RightAction, EKeys::D);
	DefaultContext->MapKey(ZoomAction, EKeys::MouseWheelAxis);
	DefaultContext->MapKey(RotateLeftAction, EKeys::Q);
	DefaultContext->MapKey(RotateRightAction, EKeys::R);
	DefaultContext->MapKey(OrbitHoldAction, EKeys::MiddleMouseButton);
	DefaultContext->MapKey(OrbitMouseXAction, EKeys::MouseX);
	DefaultContext->MapKey(Hotkey1Action, EKeys::One);
	DefaultContext->MapKey(Hotkey2Action, EKeys::Two);
	DefaultContext->MapKey(Hotkey3Action, EKeys::Three);

	UE_LOG(LogTCInteraction, Log, TEXT("[Input] 运行时 IMC 装配完成（独立 CRPG 镜头 + 点地寻路单通道）"));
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
	EnhancedInput->BindAction(Hotkey1Action, ETriggerEvent::Started, this, &ATCPlayerController::HandleHotkey1);
	EnhancedInput->BindAction(Hotkey2Action, ETriggerEvent::Started, this, &ATCPlayerController::HandleHotkey2);
	EnhancedInput->BindAction(Hotkey3Action, ETriggerEvent::Started, this, &ATCPlayerController::HandleHotkey3);
}

void ATCPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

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

void ATCPlayerController::HandleClick()
{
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

	// 若处于攻击瞄准模式：点击敌对目标直接开战或攻击；点击油桶引爆；点击空地退出瞄准
	if (bAttackTargetingMode)
	{
		bAttackTargetingMode = false;
		OnAttackTargetingChanged.Broadcast(false);

		FHitResult AimHit;
		if (GetHitResultUnderCursor(ECC_TC_Interaction, false, AimHit))
		{
			if (ATCCharacterBase* HitChar = Cast<ATCCharacterBase>(AimHit.GetActor()))
			{
				if (HitChar->IsCombatAlive() && HitChar->GetFactionTag() != ControlledChar->GetFactionTag())
				{
					if (bInCombat)
					{
						Server_AttackOrApproachTarget(HitChar->GetEntityId());
					}
					else
					{
						Server_ExecuteAffordance(HitChar->GetEntityId(), FName(TEXT("Attack")));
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

	// 战斗中点击敌方目标或油桶 -> 自动近距走位+攻击 或 引爆油桶
	if (bInCombat)
	{
		FHitResult CombatHit;
		if (GetHitResultUnderCursor(ECC_TC_Interaction, false, CombatHit))
		{
			if (ATCCharacterBase* HitChar = Cast<ATCCharacterBase>(CombatHit.GetActor()))
			{
				if (HitChar->IsCombatAlive() && HitChar->GetFactionTag() != ControlledChar->GetFactionTag())
				{
					Server_AttackOrApproachTarget(HitChar->GetEntityId());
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

	// 非战斗（或战中搜刮/互动）：支持走近+多动词菜单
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

	// 点地移动（同时取消待执行的走近交互）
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

	// 光标未命中时：寻找角色身边 300cm 内最近的可交互物（方便纯键盘探索）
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

	UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
	if (TurnManager && TurnManager->IsInCombat())
	{
		Server_EndTurn();
		return;
	}

	HandleFocusCamera();
}

void ATCPlayerController::HandleRightClick()
{
	if (bAttackTargetingMode)
	{
		bAttackTargetingMode = false;
		OnAttackTargetingChanged.Broadcast(false);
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
					Server_AttackOrApproachTarget(HitChar->GetEntityId());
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
	if (CameraRig)
	{
		CameraRig->AddPanInput(ForwardAxis, RightAxis);
	}
}

void ATCPlayerController::HandleMoveForward(const FInputActionValue& Value)
{
	ApplyCameraPanInput(1.f, 0.f);
}

void ATCPlayerController::HandleMoveBackward(const FInputActionValue& Value)
{
	ApplyCameraPanInput(-1.f, 0.f);
}

void ATCPlayerController::HandleMoveLeft(const FInputActionValue& Value)
{
	ApplyCameraPanInput(0.f, -1.f);
}

void ATCPlayerController::HandleMoveRight(const FInputActionValue& Value)
{
	ApplyCameraPanInput(0.f, 1.f);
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

	UWorld* World = GetWorld();
	UTCDialogueManagerSubsystem* DialogueManager = World ? World->GetSubsystem<UTCDialogueManagerSubsystem>() : nullptr;
	if (DialogueManager)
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

	UWorld* World = GetWorld();
	UTCDialogueManagerSubsystem* DialogueManager = World ? World->GetSubsystem<UTCDialogueManagerSubsystem>() : nullptr;
	if (DialogueManager)
	{
		DialogueManager->ContinueDialogue(ControlledChar->GetEntityId());
	}
}

void ATCPlayerController::Server_ToggleDialogueAssist_Implementation(FName AssistId)
{
	ATCCharacterBase* ControlledChar = nullptr;
	if (!ResolveControlledCharacter(ControlledChar))
	{
		return;
	}

	UWorld* World = GetWorld();
	UTCDialogueManagerSubsystem* DialogueManager = World ? World->GetSubsystem<UTCDialogueManagerSubsystem>() : nullptr;
	if (DialogueManager)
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

	UWorld* World = GetWorld();
	UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
	if (TurnManager)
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

void ATCPlayerController::Server_EndTurn_Implementation()
{
	UWorld* World = GetWorld();
	UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
	if (TurnManager)
	{
		TurnManager->RequestEndTurn(PlayerIndex);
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
			UE_LOG(LogTCInteraction, Log, TEXT("[Debug] 触发遭遇 Enc_VS_DockGate"));
			Trigger->TriggerEncounter(FName(TEXT("Enc_VS_DockGate")), ControlledChar->GetEntityId(), false);
		}
		return;
	}

	// 战斗中：选最近的敌对存活目标提交攻击提案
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
		UE_LOG(LogTCInteraction, Warning, TEXT("[Debug] 没有可攻击的敌对目标"));
		return;
	}

	FTCCombatActionProposal Proposal;
	Proposal.ActorId = ControlledChar->GetEntityId();
	Proposal.AbilityId = FName(TEXT("Attack"));
	Proposal.TargetEntityId = BestTarget;

	UE_LOG(LogTCInteraction, Log, TEXT("[Debug] 提交攻击提案 -> %s"), *BestTarget.ToString());
	TurnManager->SubmitProposal(Proposal, PlayerIndex);
}

void ATCPlayerController::Server_SetCrouch_Implementation(bool bCrouch)
{
	ATCCharacterBase* ControlledChar = nullptr;
	if (!ResolveControlledCharacter(ControlledChar))
	{
		return;
	}

	// 走姿态系统：胶囊蹲伏 + 切换 ABP_Crouch + 过渡蒙太奇（单纯 Crouch() 不会有蹲伏动画）
	ControlledChar->SetStealthMode(bCrouch);
	OnPlayerHUDDirty.Broadcast();
}

void ATCPlayerController::HandleCameraZoom(const FInputActionValue& Value)
{
	const float Axis = Value.Get<float>();
	if (CameraRig && !FMath::IsNearlyZero(Axis))
	{
		CameraRig->AdjustZoom(Axis);
	}
}

void ATCPlayerController::HandleRotateCameraLeft()
{
	if (CameraRig)
	{
		CameraRig->AddYawRotation(-25.f);
	}
}

void ATCPlayerController::HandleRotateCameraRight()
{
	if (CameraRig)
	{
		CameraRig->AddYawRotation(25.f);
	}
}

void ATCPlayerController::HandleHotkey1()
{
	OnChoiceHotkeyPressed.Broadcast(0);
}

void ATCPlayerController::HandleHotkey2()
{
	OnChoiceHotkeyPressed.Broadcast(1);
}

void ATCPlayerController::HandleHotkey3()
{
	OnChoiceHotkeyPressed.Broadcast(2);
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

void ATCPlayerController::ToggleAttackTargetingMode()
{
	bAttackTargetingMode = !bAttackTargetingMode;
	OnAttackTargetingChanged.Broadcast(bAttackTargetingMode);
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

void ATCPlayerController::Server_AttackOrApproachTarget_Implementation(const FTCEntityId& TargetEntityId)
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

	const bool bRanged = SourceASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(FName(TEXT("Combat.Range.Ranged")), false));
	const int32 ReachCells = bRanged ? 8 : 1;

	const float HalfHeight = ControlledChar->GetCapsuleComponent() ? ControlledChar->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 96.f;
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
		Proposal.AbilityId = FName(TEXT("Attack"));
		Proposal.TargetEntityId = TargetEntityId;
		TurnManager->SubmitProposal(Proposal, PlayerIndex);
		return;
	}

	// 超出攻击距离：自动移动至预算内离目标最近的可达格，并在抵达后自动补击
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
				MoveComp->OnPathFinished.RemoveAll(this);
				MoveComp->OnPathFinished.AddWeakLambda(this, [WeakTM, ActorId, TargetEntityId, CallerIdx](bool bCompleted)
				{
					UTCTurnManagerSubsystem* TM = WeakTM.Get();
					if (bCompleted && TM && TM->IsInCombat())
					{
						FTCCombatActionProposal AtkProp;
						AtkProp.ActorId = ActorId;
						AtkProp.AbilityId = FName(TEXT("Attack"));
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
	if (const ATCInteractableActor* Obj = Cast<ATCInteractableActor>(HitActor))
	{
		TargetEntityId = Obj->EntityId;
		DisplayTitle = Obj->DisplayName.IsEmpty() ? FText::FromName(Obj->EntityId.Id) : Obj->DisplayName;
	}
	else if (const ITCCombatant* Combatant = Cast<ITCCombatant>(HitActor))
	{
		TargetEntityId = Combatant->GetEntityId();
		DisplayTitle = FText::FromName(TargetEntityId.Id);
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
		// 目标中心往往被自身碰撞体占据，走近至其边缘 140cm 处确保 NavMesh 顺畅到达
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
