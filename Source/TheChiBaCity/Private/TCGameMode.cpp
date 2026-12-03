// Copyright TheChiBaCity. All Rights Reserved.

#include "TCGameMode.h"
#include "TCPartyCharacter.h"
#include "TCPlayerController.h"
#include "TCExplorationMovementComponent.h"
#include "TCTurnManagerSubsystem.h"
#include "TCSceneSetupSubsystem.h"
#include "TCUIManagerSubsystem.h"
#include "TCBenchmarkRunnerSubsystem.h"
#include "TCVisualProbeSubsystem.h"
#include "TCLog.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/PlatformMisc.h"
#include "TimerManager.h"

ATCGameMode::ATCGameMode()
{
	DefaultPawnClass = ATCPartyCharacter::StaticClass();
	PlayerControllerClass = ATCPlayerController::StaticClass();
	bStartPlayersAsSpectators = false;
}

APawn* ATCGameMode::SpawnDefaultPawnFor_Implementation(AController* NewPlayer, AActor* StartSpot)
{
	// 静态入图优先：若关卡内已有对应 AssignedPlayerIndex 的小队角色，直接接管而不重复生成占位缸
	UWorld* World = GetWorld();
	int32 TargetPlayerIndex = 0;
	if (const ATCPlayerController* PC = Cast<ATCPlayerController>(NewPlayer))
	{
		TargetPlayerIndex = PC->PlayerIndex;
	}

	if (World)
	{
		for (TActorIterator<ATCPartyCharacter> It(World); It; ++It)
		{
			ATCPartyCharacter* Existing = *It;
			if (IsValid(Existing) && !Existing->GetController() && Existing->GetAssignedPlayerIndex() == TargetPlayerIndex)
			{
				UE_LOG(LogTCInteraction, Log, TEXT("[GameMode] 玩家 %d 接管静态小队角色 %s"),
					TargetPlayerIndex, *Existing->GetEntityId().ToString());
				return Existing;
			}
		}
	}

	return Super::SpawnDefaultPawnFor_Implementation(NewPlayer, StartSpot);
}

void ATCGameMode::SetupPartyFollow()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	ATCPartyCharacter* Leader = nullptr;
	TArray<ATCPartyCharacter*> Followers;

	for (TActorIterator<ATCPartyCharacter> It(World); It; ++It)
	{
		ATCPartyCharacter* PartyMember = *It;
		if (!IsValid(PartyMember))
		{
			continue;
		}
		if (PartyMember->GetController() != nullptr || PartyMember->GetAssignedPlayerIndex() == 0)
		{
			Leader = PartyMember;
		}
		else
		{
			Followers.Add(PartyMember);
		}
	}

	if (!Leader)
	{
		return;
	}

	for (int32 Index = 0; Index < Followers.Num(); ++Index)
	{
		if (UTCExplorationMovementComponent* ExploreMove = Followers[Index]->FindComponentByClass<UTCExplorationMovementComponent>())
		{
			ExploreMove->SetFollowTarget(Leader, Index);
			UE_LOG(LogTCInteraction, Log, TEXT("[GameMode] 队友 %s 跟随 %s（槽位 %d）"),
				*Followers[Index]->GetEntityId().ToString(), *Leader->GetEntityId().ToString(), Index);
		}
	}
}

void ATCGameMode::BeginPlay()
{
	Super::BeginPlay();

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	UE_LOG(LogTCInteraction, Log, TEXT("[GameMode] 关卡开始（Standalone = 1 人服务端）"));

	// 初始化本地视口 HUD（非无头、非探针截屏时装配 0-Tick Slate 覆层，并绑定控制器 RPC）
	if (!IsRunningDedicatedServer()
		&& !FParse::Param(FCommandLine::Get(), TEXT("nullrhi"))
		&& !FParse::Param(FCommandLine::Get(), TEXT("TCVisualProbes")))
	{
		if (ATCPlayerController* LocalPC = Cast<ATCPlayerController>(UGameplayStatics::GetPlayerController(World, 0)))
		{
			if (ULocalPlayer* LP = LocalPC->GetLocalPlayer())
			{
				if (UTCUIManagerSubsystem* UIManager = LP->GetSubsystem<UTCUIManagerSubsystem>())
				{
					UIManager->AttachViewportHUD();

					TWeakObjectPtr<ATCPlayerController> WeakPC(LocalPC);
					UIManager->OnDialogueChoiceSelected.RemoveAll(this);
					UIManager->OnDialogueChoiceSelected.AddWeakLambda(this, [WeakPC](int32 ChoiceIndex)
					{
						if (ATCPlayerController* PC = WeakPC.Get())
						{
							PC->Server_SelectDialogueChoice(ChoiceIndex);
						}
					});

					UIManager->OnDialogueContinued.RemoveAll(this);
					UIManager->OnDialogueContinued.AddWeakLambda(this, [WeakPC]()
					{
						if (ATCPlayerController* PC = WeakPC.Get())
						{
							PC->Server_ContinueDialogue();
						}
					});

					UIManager->OnDialogueAssistToggled.RemoveAll(this);
					UIManager->OnDialogueAssistToggled.AddWeakLambda(this, [WeakPC](FName AssistId)
					{
						if (ATCPlayerController* PC = WeakPC.Get())
						{
							PC->Server_ToggleDialogueAssist(AssistId);
						}
					});

					UIManager->OnEndTurnRequested.RemoveAll(this);
					UIManager->OnEndTurnRequested.AddWeakLambda(this, [WeakPC]()
					{
						if (ATCPlayerController* PC = WeakPC.Get())
						{
							PC->Server_EndTurn();
						}
					});

					UIManager->OnVerbSelected.RemoveAll(this);
					UIManager->OnVerbSelected.AddWeakLambda(this, [WeakPC](const FTCEntityId& TargetId, FName VerbId)
					{
						if (ATCPlayerController* PC = WeakPC.Get())
						{
							PC->Server_ExecuteAffordance(TargetId, VerbId);
						}
					});

					TWeakObjectPtr<UTCUIManagerSubsystem> WeakUI(UIManager);
					LocalPC->OnVerbMenuRequested.RemoveAll(this);
					LocalPC->OnVerbMenuRequested.AddWeakLambda(this, [WeakUI](const FTCEntityId& TargetId, const FText& Title, const TArray<FTCAffordanceOption>& Options)
					{
						if (UTCUIManagerSubsystem* UI = WeakUI.Get())
						{
							UI->OpenVerbMenu(TargetId, Title, Options);
						}
					});

					LocalPC->OnChoiceHotkeyPressed.RemoveAll(this);
					LocalPC->OnChoiceHotkeyPressed.AddWeakLambda(this, [WeakUI](int32 Index)
					{
						if (UTCUIManagerSubsystem* UI = WeakUI.Get())
						{
							UI->HandleChoiceHotkey(Index);
						}
					});

					LocalPC->OnAttackTargetingChanged.RemoveAll(this);
					LocalPC->OnAttackTargetingChanged.AddWeakLambda(this, [WeakUI](bool bEnabled)
					{
						if (UTCUIManagerSubsystem* UI = WeakUI.Get())
						{
							UI->SetAttackTargetingMode(bEnabled);
						}
					});

					LocalPC->OnPlayerHUDDirty.RemoveAll(this);
					LocalPC->OnPlayerHUDDirty.AddWeakLambda(this, [WeakUI]()
					{
						if (UTCUIManagerSubsystem* UI = WeakUI.Get())
						{
							UI->NotifyHUDStateChanged();
						}
					});

					UIManager->OnPartyMemberSelected.RemoveAll(this);
					UIManager->OnPartyMemberSelected.AddWeakLambda(this, [WeakPC](const FTCEntityId& EntityId)
					{
						if (ATCPlayerController* PC = WeakPC.Get())
						{
							PC->FocusOrSwitchPartyEntity(EntityId);
						}
					});

					UIManager->OnAttackActionRequested.RemoveAll(this);
					UIManager->OnAttackActionRequested.AddWeakLambda(this, [WeakPC]()
					{
						if (ATCPlayerController* PC = WeakPC.Get())
						{
							PC->ToggleAttackTargetingMode();
						}
					});

					UIManager->OnStealthActionRequested.RemoveAll(this);
					UIManager->OnStealthActionRequested.AddWeakLambda(this, [WeakPC]()
					{
						if (ATCPlayerController* PC = WeakPC.Get())
						{
							if (const ACharacter* Char = Cast<ACharacter>(PC->GetPawn()))
							{
								PC->Server_SetCrouch(!Char->bIsCrouched);
							}
						}
					});

					UIManager->OnFocusCameraRequested.RemoveAll(this);
					UIManager->OnFocusCameraRequested.AddWeakLambda(this, [WeakPC]()
					{
						if (ATCPlayerController* PC = WeakPC.Get())
						{
							PC->FocusCameraOnControlled();
						}
					});
				}
			}
		}
	}

	// 延迟至全部 Actor BeginPlay 后：统计注册数 + 装配小队扇形跟随 + 绑定进战停跟随
	FTimerHandle SummaryTimer;
	World->GetTimerManager().SetTimer(SummaryTimer, [WeakThis = TWeakObjectPtr<ATCGameMode>(this), WeakWorld = TWeakObjectPtr<UWorld>(World)]()
	{
		UWorld* CachedWorld = WeakWorld.Get();
		if (!CachedWorld)
		{
			return;
		}

		if (UTCSceneSetupSubsystem* SceneSetup = CachedWorld->GetSubsystem<UTCSceneSetupSubsystem>())
		{
			SceneSetup->LogRegistrySummary();
		}

		if (ATCGameMode* Self = WeakThis.Get())
		{
			Self->SetupPartyFollow();

			if (UTCTurnManagerSubsystem* TurnManager = CachedWorld->GetSubsystem<UTCTurnManagerSubsystem>())
			{
				TurnManager->OnCombatPhaseChanged.AddWeakLambda(Self, [WeakSelf = TWeakObjectPtr<ATCGameMode>(Self), WeakW = TWeakObjectPtr<UWorld>(CachedWorld)](ETCCombatPhase /*Old*/, ETCCombatPhase NewPhase)
				{
					UWorld* W = WeakW.Get();
					if (!W)
					{
						return;
					}
					if (NewPhase == ETCCombatPhase::TransitioningToCombat)
					{
						for (TActorIterator<ATCPartyCharacter> It(W); It; ++It)
						{
							if (UTCExplorationMovementComponent* Explore = It->FindComponentByClass<UTCExplorationMovementComponent>())
							{
								Explore->ClearFollowTarget();
							}
						}
					}
					else if (NewPhase == ETCCombatPhase::Exploration)
					{
						if (ATCGameMode* GM = WeakSelf.Get())
						{
							GM->SetupPartyFollow();
						}
					}
				});
			}
		}
	}, 0.5f, false);

	// 视觉探针入口：-TCVisualProbes 逐机位截图后自动退出（需真实 RHI，禁止 -nullrhi）
	if (FParse::Param(FCommandLine::Get(), TEXT("TCVisualProbes")))
	{
		FTimerHandle ProbeTimer;
		World->GetTimerManager().SetTimer(ProbeTimer, [this]()
		{
			if (UGameInstance* GameInstance = GetGameInstance())
			{
				if (UTCVisualProbeSubsystem* Probes = GameInstance->GetSubsystem<UTCVisualProbeSubsystem>())
				{
					Probes->StartProbes(
						FParse::Param(FCommandLine::Get(), TEXT("TCSceneCapture")),
						FParse::Param(FCommandLine::Get(), TEXT("TCWorldExposure")));
				}
			}
		}, 1.0f, false);
	}

	// 无头回归入口：-TCRunRegression 由命令行触发，跑完按失败数返回退出码（Gate 1 证据）
	if (FParse::Param(FCommandLine::Get(), TEXT("TCRunRegression")))
	{
		FTimerHandle RegressionTimer;
		World->GetTimerManager().SetTimer(RegressionTimer, [this]()
		{
			UGameInstance* GameInstance = GetGameInstance();
			UTCBenchmarkRunnerSubsystem* Runner = GameInstance ? GameInstance->GetSubsystem<UTCBenchmarkRunnerSubsystem>() : nullptr;
			if (!Runner)
			{
				UE_LOG(LogTCAutomation, Error, TEXT("[GameMode] 找不到回归 Runner"));
				FPlatformMisc::RequestExitWithStatus(false, 2);
				return;
			}

			const int32 Failures = Runner->RunAllSuites();
			FPlatformMisc::RequestExitWithStatus(false, Failures == 0 ? 0 : 1);
		}, 0.5f, false);
	}
}
