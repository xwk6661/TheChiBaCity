// Copyright TheChiBaCity. All Rights Reserved.

#include "TCGameMode.h"
#include "TCPartyCharacter.h"
#include "TCPlayerController.h"
#include "TCExplorationMovementComponent.h"
#include "TCTurnManagerSubsystem.h"
#include "TCSceneSetupSubsystem.h"
#include "TCDialogueManagerSubsystem.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCCharacterBase.h"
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
#include "UnrealClient.h"
#include "Misc/Parse.h"
#include "HAL/PlatformMisc.h"
#include "TimerManager.h"

ATCGameMode::ATCGameMode()
{
	DefaultPawnClass = ATCPartyCharacter::StaticClass();
	PlayerControllerClass = ATCPlayerController::StaticClass();
	bStartPlayersAsSpectators = false;
}

ATCPartyCharacter* ATCGameMode::FindTakeoverCandidate(int32 PlayerIndex) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	ATCPartyCharacter* Best = nullptr;
	int32 CandidateCount = 0;
	for (TActorIterator<ATCPartyCharacter> It(World); It; ++It)
	{
		ATCPartyCharacter* Existing = *It;
		if (!IsValid(Existing))
		{
			continue;
		}

		++CandidateCount;
		UE_LOG(LogTCInteraction, Log, TEXT("[GameMode] 候选小队角色 %s（entity=%s, index=%d, controller=%s）"),
			*Existing->GetName(), *Existing->GetEntityId().ToString(),
			Existing->GetAssignedPlayerIndex(), *GetNameSafe(Existing->GetController()));

		// 只接管"未被人操控且 EntityId 有效"的静态角色，避免接管空身份的占位体
		if (Existing->GetController() != nullptr || !Existing->GetEntityId().IsValid())
		{
			continue;
		}

		if (Existing->GetAssignedPlayerIndex() == PlayerIndex)
		{
			Best = Existing;
			break;
		}
	}

	UE_LOG(LogTCInteraction, Log, TEXT("[GameMode] 玩家 %d 接管查询：候选 %d 个，命中 %s"),
		PlayerIndex, CandidateCount, Best ? *Best->GetEntityId().ToString() : TEXT("无"));
	return Best;
}

APawn* ATCGameMode::SpawnDefaultPawnFor_Implementation(AController* NewPlayer, AActor* StartSpot)
{
	// 静态入图优先：若关卡内已有对应 AssignedPlayerIndex 的小队角色，直接接管而不重复生成占位缸
	const ATCPlayerController* PC = Cast<ATCPlayerController>(NewPlayer);
	const int32 TargetPlayerIndex = PC ? PC->PlayerIndex : 0;

	if (ATCPartyCharacter* Existing = FindTakeoverCandidate(TargetPlayerIndex))
	{
		UE_LOG(LogTCInteraction, Log, TEXT("[GameMode] 玩家 %d 接管静态小队角色 %s（SpawnDefaultPawnFor）"),
			TargetPlayerIndex, *Existing->GetEntityId().ToString());
		return Existing;
	}

	return Super::SpawnDefaultPawnFor_Implementation(NewPlayer, StartSpot);
}

APawn* ATCGameMode::SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform)
{
	// UE 5.6 的 RestartPlayer 在部分路径直接走 SpawnDefaultPawnAtTransform，必须同样做静态接管，
	// 否则会生成 EntityId 为空的占位角色（历史 bug：实机攻击/对话全部失效）
	const ATCPlayerController* PC = Cast<ATCPlayerController>(NewPlayer);
	const int32 TargetPlayerIndex = PC ? PC->PlayerIndex : 0;

	if (ATCPartyCharacter* Existing = FindTakeoverCandidate(TargetPlayerIndex))
	{
		UE_LOG(LogTCInteraction, Log, TEXT("[GameMode] 玩家 %d 接管静态小队角色 %s（SpawnDefaultPawnAtTransform）"),
			TargetPlayerIndex, *Existing->GetEntityId().ToString());
		return Existing;
	}

	UE_LOG(LogTCInteraction, Warning, TEXT("[GameMode] 玩家 %d 未找到可接管的静态小队角色，回退为生成占位 Pawn（EntityId 将为空）"),
		TargetPlayerIndex);
	return Super::SpawnDefaultPawnAtTransform_Implementation(NewPlayer, SpawnTransform);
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

			// HUD 首次装配发生在角色注册之前（小队卡片会空白），此处补一次全量刷新
			if (APlayerController* LocalPC = CachedWorld->GetFirstPlayerController())
			{
				if (ULocalPlayer* LP = LocalPC->GetLocalPlayer())
				{
					if (UTCUIManagerSubsystem* UIManager = LP->GetSubsystem<UTCUIManagerSubsystem>())
					{
						UIManager->NotifyHUDStateChanged();
					}
				}
			}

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

	// HUD 截图核验入口：-TCHudShot 在加载后 N 秒抓一张含 Slate UI 的整屏图到 Saved/Screenshots/
	if (FParse::Param(FCommandLine::Get(), TEXT("TCHudShot")))
	{
		FTimerHandle HudShotTimer;
		World->GetTimerManager().SetTimer(HudShotTimer, []()
		{
			FScreenshotRequest::RequestScreenshot(TEXT("HUDCheck"), true, false);
		}, 4.0f, false);
	}

	// 蹲伏姿态核验入口：-TCDemoCrouch 自动进入潜行（截图/联调用）
	if (FParse::Param(FCommandLine::Get(), TEXT("TCDemoCrouch")))
	{
		FTimerHandle DemoCrouchTimer;
		World->GetTimerManager().SetTimer(DemoCrouchTimer, [WeakWorld = TWeakObjectPtr<UWorld>(World)]()
		{
			UWorld* W = WeakWorld.Get();
			if (!W)
			{
				return;
			}

			if (UTCCharacterRegistrySubsystem* Registry = W->GetSubsystem<UTCCharacterRegistrySubsystem>())
			{
				if (ATCCharacterBase* Party = Cast<ATCCharacterBase>(Registry->FindCharacter(FTCEntityId::FromString(TEXT("Party_Investigator")))))
				{
					Party->SetStealthMode(true);
				}
			}
		}, 2.0f, false);
	}

	// 战斗 HUD 核验入口：-TCDemoCombat 自动触发码头遭遇战（截图/联调用）
	if (FParse::Param(FCommandLine::Get(), TEXT("TCDemoCombat")))
	{
		FTimerHandle DemoCombatTimer;
		World->GetTimerManager().SetTimer(DemoCombatTimer, [WeakWorld = TWeakObjectPtr<UWorld>(World)]()
		{
			UWorld* W = WeakWorld.Get();
			if (!W)
			{
				return;
			}

			if (UTCTurnManagerSubsystem* TurnManager = W->GetSubsystem<UTCTurnManagerSubsystem>())
			{
				TurnManager->StartEncounter(
					FName(TEXT("Enc_VS_DockGate")),
					FTCEntityId::FromString(TEXT("Party_Investigator")), false);
			}
		}, 2.0f, false);
	}

	// 对话 UI 核验入口：-TCDemoDialogue 自动与码头守卫开一段对话（仅用于截图/联调）
	if (FParse::Param(FCommandLine::Get(), TEXT("TCDemoDialogue")))
	{
		FTimerHandle DemoDialogueTimer;
		World->GetTimerManager().SetTimer(DemoDialogueTimer, [WeakWorld = TWeakObjectPtr<UWorld>(World)]()
		{
			UWorld* W = WeakWorld.Get();
			UTCDialogueManagerSubsystem* DialogueManager = W ? W->GetSubsystem<UTCDialogueManagerSubsystem>() : nullptr;
			if (!DialogueManager)
			{
				return;
			}

			const FTCEntityId Speaker = FTCEntityId::FromString(TEXT("NPC_DockGuard_01"));
			const FTCEntityId Initiator = FTCEntityId::FromString(TEXT("Party_Investigator"));
			DialogueManager->StartDialogueByPath(
				TEXT("/Game/Dialogue/D_VS_GateGuard.D_VS_GateGuard"),
				FName(TEXT("D_VS_GateGuard")), Speaker, Initiator);

			// 推进两句，露出三个选项卡片（截图核验用）
			FTimerHandle ContinueTimer;
			W->GetTimerManager().SetTimer(ContinueTimer, [WeakW = TWeakObjectPtr<UWorld>(W), Initiator]()
			{
				if (UWorld* W2 = WeakW.Get())
				{
					if (UTCDialogueManagerSubsystem* Manager = W2->GetSubsystem<UTCDialogueManagerSubsystem>())
					{
						Manager->ContinueDialogue(Initiator);

						FTimerHandle SecondTimer;
						W2->GetTimerManager().SetTimer(SecondTimer, [WeakW2 = TWeakObjectPtr<UWorld>(W2), Initiator]()
						{
							if (UWorld* W3 = WeakW2.Get())
							{
								if (UTCDialogueManagerSubsystem* Manager2 = W3->GetSubsystem<UTCDialogueManagerSubsystem>())
								{
									Manager2->ContinueDialogue(Initiator);
								}
							}
						}, 0.6f, false);
					}
				}
			}, 0.6f, false);
		}, 2.0f, false);
	}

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
