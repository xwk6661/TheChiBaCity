// Copyright TheChiBaCity. All Rights Reserved.

#include "TCPlayerController.h"
#include "TCCharacterBase.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCExplorationMovementComponent.h"
#include "TCInteractableActor.h"
#include "TCTurnManagerSubsystem.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCDialogueManagerSubsystem.h"
#include "TCSceneSetupSubsystem.h"
#include "TCServiceRegistry.h"
#include "TCDialogueClientEvents.h"
#include "TCGridTypes.h"
#include "TCGameplayTags.h"
#include "TCLog.h"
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
#include "HAL/IConsoleManager.h"

ATCPlayerController::ATCPlayerController()
{
	bReplicates = true;
	bShowMouseCursor = true;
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
		}
	}
}

void ATCPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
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
	InteractAction = MakeBoolAction(TEXT("IA_TC_Interact"));
	CrouchAction = MakeBoolAction(TEXT("IA_TC_Crouch"));
	EndTurnAction = MakeBoolAction(TEXT("IA_TC_EndTurn"));
	DebugAction = MakeBoolAction(TEXT("IA_TC_DebugAction"));
	ForwardAction = MakeBoolAction(TEXT("IA_TC_Forward"));
	BackwardAction = MakeBoolAction(TEXT("IA_TC_Backward"));
	LeftAction = MakeBoolAction(TEXT("IA_TC_Left"));
	RightAction = MakeBoolAction(TEXT("IA_TC_Right"));

	DefaultContext = NewObject<UInputMappingContext>(this, TEXT("IMC_TC_Default"));
	DefaultContext->MapKey(ClickAction, EKeys::LeftMouseButton);
	DefaultContext->MapKey(InteractAction, EKeys::E);
	DefaultContext->MapKey(CrouchAction, EKeys::C);
	DefaultContext->MapKey(EndTurnAction, EKeys::SpaceBar);
	DefaultContext->MapKey(DebugAction, EKeys::F);
	DefaultContext->MapKey(ForwardAction, EKeys::W);
	DefaultContext->MapKey(BackwardAction, EKeys::S);
	DefaultContext->MapKey(LeftAction, EKeys::A);
	DefaultContext->MapKey(RightAction, EKeys::D);

	UE_LOG(LogTCInteraction, Log, TEXT("[Input] 运行时 IMC 装配完成（EnhancedInput 单通道，无 BindKey 混用）"));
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
	EnhancedInput->BindAction(InteractAction, ETriggerEvent::Started, this, &ATCPlayerController::HandleInteract);
	EnhancedInput->BindAction(CrouchAction, ETriggerEvent::Started, this, &ATCPlayerController::HandleCrouch);
	EnhancedInput->BindAction(EndTurnAction, ETriggerEvent::Started, this, &ATCPlayerController::HandleEndTurn);
	EnhancedInput->BindAction(DebugAction, ETriggerEvent::Started, this, &ATCPlayerController::HandleDebugAction);

	EnhancedInput->BindAction(ForwardAction, ETriggerEvent::Triggered, this, &ATCPlayerController::HandleMoveForward);
	EnhancedInput->BindAction(BackwardAction, ETriggerEvent::Triggered, this, &ATCPlayerController::HandleMoveBackward);
	EnhancedInput->BindAction(LeftAction, ETriggerEvent::Triggered, this, &ATCPlayerController::HandleMoveLeft);
	EnhancedInput->BindAction(RightAction, ETriggerEvent::Triggered, this, &ATCPlayerController::HandleMoveRight);
}

void ATCPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	SetControlRotation(FRotator(-55.f, 0.f, 0.f));
	SetViewTarget(InPawn);
}

bool ATCPlayerController::ResolveControlledCharacter(ATCCharacterBase*& OutCharacter) const
{
	OutCharacter = Cast<ATCCharacterBase>(GetPawn());
	if (!OutCharacter)
	{
		return false;
	}

	if (OutCharacter->GetAssignedPlayerIndex() != PlayerIndex)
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

	// 优先交互物
	FHitResult Hit;
	if (GetHitResultUnderCursor(ECC_TC_Interaction, false, Hit))
	{
		if (ATCInteractableActor* InteractableActor = Cast<ATCInteractableActor>(Hit.GetActor()))
		{
			const TArray<FTCAffordanceOption> Options = InteractableActor->GetAffordanceOptions(ControlledChar->GetEntityId());
			for (const FTCAffordanceOption& Option : Options)
			{
				if (Option.bEnabled)
				{
					Server_ExecuteAffordance(InteractableActor->EntityId, Option.VerbId);
					return;
				}
			}
			UE_LOG(LogTCInteraction, Log, TEXT("[Input] %s 当前无可用动词"), *InteractableActor->EntityId.ToString());
			return;
		}
	}

	// 点地移动
	FHitResult GroundHit;
	if (!GetHitResultUnderCursor(ECC_Visibility, false, GroundHit))
	{
		return;
	}

	UWorld* World = GetWorld();
	UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;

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
		if (ATCInteractableActor* InteractableActor = Cast<ATCInteractableActor>(Hit.GetActor()))
		{
			const TArray<FTCAffordanceOption> Options = InteractableActor->GetAffordanceOptions(ControlledChar->GetEntityId());
			for (const FTCAffordanceOption& Option : Options)
			{
				if (Option.bEnabled)
				{
					Server_ExecuteAffordance(InteractableActor->EntityId, Option.VerbId);
					return;
				}
			}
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

	Server_SetCrouch(!ControlledChar->bIsCrouched);
}

void ATCPlayerController::HandleEndTurn()
{
	UWorld* World = GetWorld();
	UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
	if (TurnManager && TurnManager->IsInCombat())
	{
		Server_EndTurn();
	}
}

void ATCPlayerController::HandleDebugAction()
{
	Server_DebugAction();
}

void ATCPlayerController::ApplyMoveInput(float ForwardAxis, float RightAxis)
{
	ATCCharacterBase* ControlledChar = nullptr;
	if (!ResolveControlledCharacter(ControlledChar))
	{
		return;
	}

	const float Yaw = GetControlRotation().Yaw;
	const FRotator YawRotation(0.f, Yaw, 0.f);
	const FVector Forward = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
	const FVector Right = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

	if (!FMath::IsNearlyZero(ForwardAxis))
	{
		ControlledChar->AddMovementInput(Forward, ForwardAxis);
	}
	if (!FMath::IsNearlyZero(RightAxis))
	{
		ControlledChar->AddMovementInput(Right, RightAxis);
	}
}

void ATCPlayerController::HandleMoveForward(const FInputActionValue& Value)
{
	ApplyMoveInput(1.f, 0.f);
}

void ATCPlayerController::HandleMoveBackward(const FInputActionValue& Value)
{
	ApplyMoveInput(-1.f, 0.f);
}

void ATCPlayerController::HandleMoveLeft(const FInputActionValue& Value)
{
	ApplyMoveInput(0.f, -1.f);
}

void ATCPlayerController::HandleMoveRight(const FInputActionValue& Value)
{
	ApplyMoveInput(0.f, 1.f);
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

	if (bCrouch)
	{
		ControlledChar->Crouch();
	}
	else
	{
		ControlledChar->UnCrouch();
	}
}
