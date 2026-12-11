// Copyright TheChiBaCity. All Rights Reserved.

#include "TCGameMode.h"
#include "TCPartyCharacter.h"
#include "TCPlayerController.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "TCCharacterCreationSubsystem.h"
#include "TCCharacterRoster.h"
#include "TCItemCatalog.h"
#include "TCCombatActionCatalog.h"
#include "TCExplorationMovementComponent.h"
#include "TCTurnManagerSubsystem.h"
#include "TCCombatEffectActor.h"
#include "TCStatusEffects.h"
#include "TCGameplayTags.h"
#include "TCCoreTypes.h"
#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCSceneSetupSubsystem.h"
#include "TCDialogueManagerSubsystem.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCCharacterBase.h"
#include "TCInterfaces.h"
#include "TCUIManagerSubsystem.h"
#include "TCBenchmarkRunnerSubsystem.h"
#include "TCVisualProbeSubsystem.h"
#include "TCLog.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "EngineUtils.h"
#include "Particles/Emitter.h"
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

					// 车卡自动化演示：-TCDemoCreate=Cleric 时不开面板，直接按该职业确认，
					// 用于截图核验"确认后动作集/属性真的换了"，与面板共用同一条构造路径。
					FString DemoCreateClass;
					if (FParse::Value(FCommandLine::Get(), TEXT("TCDemoCreate="), DemoCreateClass))
					{
						FTimerHandle DemoCreateTimer;
						World->GetTimerManager().SetTimer(DemoCreateTimer,
							[WeakUI = TWeakObjectPtr<UTCUIManagerSubsystem>(UIManager), DemoCreateClass]()
						{
							const FTCClassCard* Class = UTCItemCatalog::FindClassCard(FName(*DemoCreateClass));
							if (!Class)
							{
								return;
							}
							if (UTCUIManagerSubsystem* M = WeakUI.Get())
							{
								M->ConfirmCharacterCreation(UTCItemCatalog::MakePlayerCardFromClass(*Class, TEXT("调查员")));
							}
						}, 2.5f, false);
					}

					// ---- 开场车卡（无存档玩家卡时弹一次）----
					// 角色那边的延后初始化只看 `IsCreationFlowActive()`（见 TCCharacterCreationSubsystem），
					// 所以这里即使晚于角色 BeginPlay 也不影响；确认/跳过后统一补初始化。
					if (UTCCharacterCreationSubsystem* Creation = World->GetGameInstance()
						? World->GetGameInstance()->GetSubsystem<UTCCharacterCreationSubsystem>() : nullptr)
					{
						TWeakObjectPtr<UTCUIManagerSubsystem> WeakUI(UIManager);
						TWeakObjectPtr<UTCCharacterCreationSubsystem> WeakCreation(Creation);

						UIManager->OnCharacterCreationConfirmed.RemoveAll(this);
						UIManager->OnCharacterCreationConfirmed.AddWeakLambda(this,
							[WeakCreation](const FTCCharacterCard& Card)
						{
							if (UTCCharacterCreationSubsystem* C = WeakCreation.Get())
							{
								C->ConfirmWithCard(Card);
							}
						});

						UIManager->OnCharacterCreationSkipped.RemoveAll(this);
						UIManager->OnCharacterCreationSkipped.AddWeakLambda(this, [WeakCreation]()
						{
							if (UTCCharacterCreationSubsystem* C = WeakCreation.Get())
							{
								C->SkipWithDefault();
							}
						});

						if (Creation->ShouldPromptAtStart() && DemoCreateClass.IsEmpty())
						{
							Creation->MarkPending();
							World->GetTimerManager().SetTimerForNextTick([WeakUI]()
							{
								if (UTCUIManagerSubsystem* M = WeakUI.Get())
								{
									M->OpenCharacterCreation();
								}
							});
						}
						else if (DemoCreateClass.IsEmpty() && !Creation->HasCreatedThisSession() && !Creation->IsPending())
						{
							// 有 UI 但不该弹面板（例如已从存档带卡）：保证没人被永久卡在"延后初始化"
							Creation->SkipWithDefault();
						}
					}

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

					UIManager->OnDialogueExitRequested.RemoveAll(this);
					UIManager->OnDialogueExitRequested.AddWeakLambda(this, [WeakPC]()
					{
						if (ATCPlayerController* PC = WeakPC.Get())
						{
							PC->Server_EndDialogue();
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
							PC->ExecuteVerbFromUI(TargetId, VerbId);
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

					LocalPC->OnLootContainerRequested.RemoveAll(this);
					LocalPC->OnLootContainerRequested.AddWeakLambda(this, [WeakUI](FName ContainerId, const FText& Title)
					{
						if (UTCUIManagerSubsystem* UI = WeakUI.Get())
						{
							UI->OpenLootModal(ContainerId, Title);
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

					LocalPC->OnCombatHotbarHotkeyPressed.RemoveAll(this);
					LocalPC->OnCombatHotbarHotkeyPressed.AddWeakLambda(this, [WeakUI](int32 SlotIdx)
					{
						if (UTCUIManagerSubsystem* UI = WeakUI.Get())
						{
							UI->HandleCombatHotbarHotkey(SlotIdx);
						}
					});

					LocalPC->OnToggleModalRequested.RemoveAll(this);
					LocalPC->OnToggleModalRequested.AddWeakLambda(this, [WeakUI](FName ModalName)
					{
						if (UTCUIManagerSubsystem* UI = WeakUI.Get())
						{
							if (ModalName == FName(TEXT("Inventory"))) UI->ToggleModal(ETCModalType::Inventory);
							else if (ModalName == FName(TEXT("CharacterSheet"))) UI->ToggleModal(ETCModalType::CharacterSheet);
							else if (ModalName == FName(TEXT("Journal"))) UI->ToggleModal(ETCModalType::Journal);
						}
					});

					LocalPC->OnEscapePressed.RemoveAll(this);
					LocalPC->OnEscapePressed.AddWeakLambda(this, [WeakUI]()
					{
						if (UTCUIManagerSubsystem* UI = WeakUI.Get())
						{
							UI->HandleEscapePressed();
						}
					});

					LocalPC->OnSelectedCombatAbilityChanged.RemoveAll(this);
					LocalPC->OnSelectedCombatAbilityChanged.AddWeakLambda(this, [WeakUI](FName AbilityId)
					{
						if (UTCUIManagerSubsystem* UI = WeakUI.Get())
						{
							UI->SetSelectedCombatAbility(AbilityId);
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

					UIManager->OnModalStackChanged.RemoveAll(this);
					UIManager->OnModalStackChanged.AddWeakLambda(this, [WeakPC](ETCModalType Top)
					{
						if (ATCPlayerController* PC = WeakPC.Get())
						{
							PC->SetWorldInputBlockedByUI(Top != ETCModalType::None && Top != ETCModalType::Dialogue);
						}
					});

					// 右键观察：敌我同一套只读面板
					LocalPC->OnInspectRequested.RemoveAll(this);
					TWeakObjectPtr<UTCUIManagerSubsystem> WeakInspectUI = UIManager;
					LocalPC->OnInspectRequested.AddWeakLambda(this, [WeakInspectUI](FTCEntityId TargetId)
					{
						if (UTCUIManagerSubsystem* UI = WeakInspectUI.Get())
						{
							UI->OpenUnitInspect(TargetId);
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

					UIManager->OnCombatActionSelected.RemoveAll(this);
					UIManager->OnCombatActionSelected.AddWeakLambda(this, [WeakPC](FName AbilityId)
					{
						if (ATCPlayerController* PC = WeakPC.Get())
						{
							PC->SelectCombatAction(AbilityId);
						}
					});

					UIManager->OnEquipItemRequested.RemoveAll(this);
					UIManager->OnEquipItemRequested.AddWeakLambda(this, [WeakPC](const FTCEntityId& CharId, ETCEquipSlot Slot, FName ItemId)
					{
						if (ATCPlayerController* PC = WeakPC.Get())
						{
							PC->Server_EquipItem(CharId, Slot, ItemId);
						}
					});

					UIManager->OnUnequipSlotRequested.RemoveAll(this);
					UIManager->OnUnequipSlotRequested.AddWeakLambda(this, [WeakPC](const FTCEntityId& CharId, ETCEquipSlot Slot)
					{
						if (ATCPlayerController* PC = WeakPC.Get())
						{
							PC->Server_UnequipSlot(CharId, Slot);
						}
					});

					UIManager->OnUseItemRequested.RemoveAll(this);
					UIManager->OnUseItemRequested.AddWeakLambda(this, [WeakPC](const FTCEntityId& CharId, FName ItemId)
					{
						if (ATCPlayerController* PC = WeakPC.Get())
						{
							PC->Server_UseConsumableItem(CharId, ItemId);
						}
					});

					UIManager->OnDropItemRequested.RemoveAll(this);
					UIManager->OnDropItemRequested.AddWeakLambda(this, [WeakPC](FName ItemId, int32 Count)
					{
						if (ATCPlayerController* PC = WeakPC.Get())
						{
							PC->Server_DropItem(ItemId, Count);
						}
					});

					UIManager->OnLootTakeRequested.RemoveAll(this);
					UIManager->OnLootTakeRequested.AddWeakLambda(this, [WeakPC](FName ContainerId, FName ItemId, int32 Count)
					{
						if (ATCPlayerController* PC = WeakPC.Get())
						{
							PC->Server_TakeItemFromContainer(ContainerId, ItemId, Count);
						}
					});

					UIManager->OnLootAllRequested.RemoveAll(this);
					UIManager->OnLootAllRequested.AddWeakLambda(this, [WeakPC](FName ContainerId)
					{
						if (ATCPlayerController* PC = WeakPC.Get())
						{
							PC->Server_LootAllFromContainer(ContainerId);
						}
					});

					UIManager->OnCancelConcentrationRequested.RemoveAll(this);
					UIManager->OnCancelConcentrationRequested.AddWeakLambda(this, [WeakPC](const FTCEntityId& CharId)
					{
						if (ATCPlayerController* PC = WeakPC.Get())
						{
							PC->Server_CancelConcentration(CharId);
						}
					});

					// 暂停菜单存档位：手动位保存 / 读取 / 删除，自动存档位只读
					UIManager->OnSaveSlotRequested.RemoveAll(this);
					UIManager->OnSaveSlotRequested.AddWeakLambda(this, [WeakPC](int32 SlotIndex)
					{
						if (ATCPlayerController* PC = WeakPC.Get())
						{
							PC->Server_SaveToSlot(SlotIndex);
						}
					});

					UIManager->OnLoadSlotRequested.RemoveAll(this);
					UIManager->OnLoadSlotRequested.AddWeakLambda(this, [WeakPC](int32 SlotIndex)
					{
						if (ATCPlayerController* PC = WeakPC.Get())
						{
							PC->Server_LoadFromSlot(SlotIndex);
						}
					});

					UIManager->OnLoadAutoSlotRequested.RemoveAll(this);
					UIManager->OnLoadAutoSlotRequested.AddWeakLambda(this, [WeakPC](int32 AutoSlotIndex)
					{
						if (ATCPlayerController* PC = WeakPC.Get())
						{
							PC->Server_LoadFromAutoSlot(AutoSlotIndex);
						}
					});

					UIManager->OnDeleteSlotRequested.RemoveAll(this);
					UIManager->OnDeleteSlotRequested.AddWeakLambda(this, [WeakPC](int32 SlotIndex)
					{
						if (ATCPlayerController* PC = WeakPC.Get())
						{
							PC->Server_DeleteSlot(SlotIndex);
						}
					});

					UIManager->OnQuitGameRequested.RemoveAll(this);
					UIManager->OnQuitGameRequested.AddWeakLambda(this, [WeakPC]()
					{
						if (ATCPlayerController* PC = WeakPC.Get())
						{
							UKismetSystemLibrary::QuitGame(PC, PC, EQuitPreference::Quit, false);
						}
					});

					// 全灭结算卡「重新开始本关」：重载当前关卡（全新一局，重置本关进度）
					UIManager->OnRestartLevelRequested.RemoveAll(this);
					UIManager->OnRestartLevelRequested.AddWeakLambda(this, [WeakPC]()
					{
						if (ATCPlayerController* PC = WeakPC.Get())
						{
							if (UWorld* World = PC->GetWorld())
							{
								const FString LevelName = UGameplayStatics::GetCurrentLevelName(World, true);
								UGameplayStatics::OpenLevel(World, FName(*LevelName));
							}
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

					UIManager->OnShortRestRequested.RemoveAll(this);
					UIManager->OnShortRestRequested.AddWeakLambda(this, [WeakPC]()
					{
						if (ATCPlayerController* PC = WeakPC.Get())
						{
							PC->Server_RequestShortRest();
						}
					});

					UIManager->OnLongRestRequested.RemoveAll(this);
					UIManager->OnLongRestRequested.AddWeakLambda(this, [WeakPC]()
					{
						if (ATCPlayerController* PC = WeakPC.Get())
						{
							PC->Server_RequestLongRest();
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
		// -TCHudShotDelay=<秒>：对话/面板有先后时序，固定 4s 常常错过"选项已出但未选择"的那一帧
		float HudShotDelay = 4.0f;
		FParse::Value(FCommandLine::Get(), TEXT("TCHudShotDelay="), HudShotDelay);

		FTimerHandle HudShotTimer;
		World->GetTimerManager().SetTimer(HudShotTimer, []()
		{
			FScreenshotRequest::RequestScreenshot(TEXT("HUDCheck"), true, false);
		}, FMath::Clamp(HudShotDelay, 0.5f, 60.f), false);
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
		}, 3.0f, false);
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

				// 演示悬停预测卡片：自动悬停至码头守卫队长
				const FTCEntityId ActiveId = TurnManager->GetActiveEntityId();
				const FName DemoSkill = (ActiveId.Id == FName(TEXT("Party_Cleric")))
					? FName(TEXT("SacredFlame"))
					: FName(TEXT("RangedAttack"));
				const FTCCombatHoverPreview DemoPrev = TurnManager->PreviewCombatTarget(
					ActiveId.IsValid() ? ActiveId : FTCEntityId::FromString(TEXT("Party_Investigator")),
					DemoSkill,
					FTCEntityId::FromString(TEXT("NPC_DockGuard_01")),
					FTCCellCoord::Invalid());
				TurnManager->SetHoverPreview(DemoPrev);
			}
		}, 2.0f, false);
	}

	// 技能表现核验入口：-TCDemoSpell=SacredFlame/Bless/HealingWord...
	// 自动把回合推进到持有该技能的角色，提交一次真实提案后抓图，验证动作表 VfxStyle 的实机表现。
	FString DemoSpellId;
	if (FParse::Value(FCommandLine::Get(), TEXT("TCDemoSpell="), DemoSpellId) && !DemoSpellId.IsEmpty())
	{
		const FName SpellId(*DemoSpellId);
		FTimerHandle SpellStartTimer;
		World->GetTimerManager().SetTimer(SpellStartTimer, [WeakWorld = TWeakObjectPtr<UWorld>(World)]()
		{
			if (UWorld* W = WeakWorld.Get())
			{
				if (UTCTurnManagerSubsystem* TurnManager = W->GetSubsystem<UTCTurnManagerSubsystem>())
				{
					if (!TurnManager->IsInCombat())
					{
						TurnManager->StartEncounter(
							FName(TEXT("Enc_VS_DockGate")),
							FTCEntityId::FromString(TEXT("Party_Investigator")), false);
					}
				}
			}
		}, 2.0f, false);

		TSharedPtr<FTimerHandle> SpellTryTimer = MakeShared<FTimerHandle>();
		TSharedPtr<int32> SpellAttempts = MakeShared<int32>(0);
		World->GetTimerManager().SetTimer(*SpellTryTimer,
			[WeakWorld = TWeakObjectPtr<UWorld>(World), SpellId, SpellTryTimer, SpellAttempts]()
			{
				UWorld* W = WeakWorld.Get();
				UTCTurnManagerSubsystem* TurnManager = W ? W->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
				if (!W || !TurnManager || !TurnManager->IsInCombat())
				{
					return;
				}
				if (++(*SpellAttempts) > 40)
				{
					W->GetTimerManager().ClearTimer(*SpellTryTimer);
					return;
				}

				const FTCEntityId ActiveId = TurnManager->GetActiveEntityId();
				const FTCCharacterSeed* Seed = UTCItemCatalog::FindCharacterSeed(ActiveId);
				if (!Seed || !Seed->AbilityIds.Contains(SpellId))
				{
					// 演示专用：快速轮转到持有目标技能的角色，不改变真实提案与结算路径
					TurnManager->ForceEndActiveTurn();
					return;
				}

				const FTCCombatActionDef* Def = UTCCombatActionCatalog::FindActionDef(SpellId);
				if (!Def)
				{
					W->GetTimerManager().ClearTimer(*SpellTryTimer);
					return;
				}

				FTCCombatActionProposal Proposal;
				Proposal.ActorId = ActiveId;
				Proposal.AbilityId = SpellId;
				Proposal.TargetEntityId = (Def->TargetMode == ETCCombatTargetMode::Hostile)
					? FTCEntityId::FromString(TEXT("NPC_DockGuard_01"))
					: ActiveId;
				if (!TurnManager->SubmitProposal(Proposal, 0))
				{
					return;
				}

				W->GetTimerManager().ClearTimer(*SpellTryTimer);
				FTimerHandle SpellShotTimer;
				W->GetTimerManager().SetTimer(SpellShotTimer, [SpellId]()
				{
					const FString ShotName = FString::Printf(TEXT("SpellCheck_%s"), *SpellId.ToString());
					FScreenshotRequest::RequestScreenshot(ShotName, true, false);
				}, 0.75f, false);
			}, 0.4f, true);
	}

	// 无视掩体文案核验入口：-TCDemoCoverIgnore 固定用牧师对守卫做圣火术悬停，
	// 不依赖先攻顺序，便于截图确认预览卡显示「无视掩体」而不是「全掩体阻挡」。
	if (FParse::Param(FCommandLine::Get(), TEXT("TCDemoCoverIgnore")))
	{
		FTimerHandle CoverStartTimer;
		World->GetTimerManager().SetTimer(CoverStartTimer, [WeakWorld = TWeakObjectPtr<UWorld>(World)]()
		{
			if (UWorld* W = WeakWorld.Get())
			{
				if (UTCTurnManagerSubsystem* TurnManager = W->GetSubsystem<UTCTurnManagerSubsystem>())
				{
					TurnManager->StartEncounter(
						FName(TEXT("Enc_VS_DockGate")),
						FTCEntityId::FromString(TEXT("Party_Investigator")), false);
				}
			}
		}, 2.0f, false);

		FTimerHandle CoverPreviewTimer;
		World->GetTimerManager().SetTimer(CoverPreviewTimer, [WeakWorld = TWeakObjectPtr<UWorld>(World)]()
		{
			UWorld* W = WeakWorld.Get();
			UTCTurnManagerSubsystem* TurnManager = W ? W->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
			if (!TurnManager || !TurnManager->IsInCombat())
			{
				return;
			}
			const FTCCombatHoverPreview Preview = TurnManager->PreviewCombatTarget(
				FTCEntityId::FromString(TEXT("Party_Cleric")),
				FName(TEXT("SacredFlame")),
				FTCEntityId::FromString(TEXT("NPC_DockGuard_01")),
				FTCCellCoord::Invalid());
			TurnManager->SetHoverPreview(Preview);
		}, 2.8f, false);

		FTimerHandle CoverShotTimer;
		World->GetTimerManager().SetTimer(CoverShotTimer, []()
		{
			FScreenshotRequest::RequestScreenshot(TEXT("CoverIgnoreCheck"), true, false);
		}, 3.6f, false);
	}

	// 倒地濒死核验入口：-TCDemoDowned 开战后把牧师打成倒地（截图核验"濒死"铭牌 / 可被救起）
	if (FParse::Param(FCommandLine::Get(), TEXT("TCDemoDowned")))
	{
		FTimerHandle DownedCombatTimer;
		World->GetTimerManager().SetTimer(DownedCombatTimer, [WeakWorld = TWeakObjectPtr<UWorld>(World)]()
		{
			if (UWorld* W = WeakWorld.Get())
			{
				if (UTCTurnManagerSubsystem* TurnManager = W->GetSubsystem<UTCTurnManagerSubsystem>())
				{
					TurnManager->StartEncounter(
						FName(TEXT("Enc_VS_DockGate")),
						FTCEntityId::FromString(TEXT("Party_Investigator")), false);
				}
			}
		}, 2.0f, false);

		FTimerHandle DownedApplyTimer;
		World->GetTimerManager().SetTimer(DownedApplyTimer, [WeakWorld = TWeakObjectPtr<UWorld>(World)]()
		{
			UWorld* W = WeakWorld.Get();
			UTCCharacterRegistrySubsystem* Registry = W ? W->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
			ATCCharacterBase* Cleric = Registry
				? Cast<ATCCharacterBase>(Registry->FindCharacter(FTCEntityId::FromString(TEXT("Party_Cleric"))))
				: nullptr;
			if (Cleric && Cleric->GetAttributeSet())
			{
				FGameplayEffectContextHandle Ctx;
				Cleric->GetAttributeSet()->ApplyDirectDamage(Cleric->GetAttributeSet()->GetMaxHealth() + 50.f, Ctx);
			}
		}, 3.4f, false);
	}

	// 烈火瓶表现核验入口：-TCDemoFireBomb 播一次"抛掷→落点爆炸"并抓图
	// 与战斗内 FireBomb 共用 TCCombatVFX::PlayFireBombThrow，保证截图与实机同一条表现路径
	if (FParse::Param(FCommandLine::Get(), TEXT("TCDemoFireBomb")))
	{
		FTimerHandle ThrowTimer;
		World->GetTimerManager().SetTimer(ThrowTimer, [WeakWorld = TWeakObjectPtr<UWorld>(World)]()
		{
			UWorld* W = WeakWorld.Get();
			if (!W)
			{
				return;
			}

			UTCCharacterRegistrySubsystem* Registry = W->GetSubsystem<UTCCharacterRegistrySubsystem>();
			ATCCharacterBase* Caster = Registry
				? Cast<ATCCharacterBase>(Registry->FindCharacter(FTCEntityId::FromString(TEXT("Party_Investigator"))))
				: nullptr;
			const ATCCharacterBase* Mark = Registry
				? Cast<ATCCharacterBase>(Registry->FindCharacter(FTCEntityId::FromString(TEXT("NPC_DockGuard_01"))))
				: nullptr;
			if (Caster)
			{
				const FVector From = Caster->GetActorLocation();
				// 落点压到地面附近：烈火瓶是在脚下炸开，不是在胸口悬着
				const FVector To = Mark
					? (Mark->GetActorLocation() - FVector(0.f, 0.f, 80.f))
					: (From + Caster->GetActorForwardVector() * 420.f);
				TCCombatVFX::PlayFireBombThrow(W, From, To);
			}
		}, 2.4f, false);

		FTimerHandle FireBombShotTimer;
		World->GetTimerManager().SetTimer(FireBombShotTimer, []()
		{
			FScreenshotRequest::RequestScreenshot(TEXT("FireBombCheck"), true, false);
		}, 3.6f, false);

		// 4.5s 后一帧：证明火焰/烟已经回收（特效不应常驻战场）
		FTimerHandle FireBombGoneTimer;
		World->GetTimerManager().SetTimer(FireBombGoneTimer, []()
		{
			FScreenshotRequest::RequestScreenshot(TEXT("FireBombGone"), true, false);
		}, 6.0f, false);

		// 飞行中一帧：证明确实有"抛出去的物体"，而不只是落点爆炸
		FTimerHandle FireBombFlightTimer;
		World->GetTimerManager().SetTimer(FireBombFlightTimer, []()
		{
			FScreenshotRequest::RequestScreenshot(TEXT("FireBombFlight"), true, false);
		}, 2.55f, false);
	}

	// 全屏面板核验入口：-TCDemoInventory / -TCDemoCharSheet / -TCDemoPause / -TCDemoJournal
	if (FParse::Param(FCommandLine::Get(), TEXT("TCDemoInventory"))
		|| FParse::Param(FCommandLine::Get(), TEXT("TCDemoCharSheet"))
		|| FParse::Param(FCommandLine::Get(), TEXT("TCDemoPause"))
		|| FParse::Param(FCommandLine::Get(), TEXT("TCDemoJournal")))
	{
		ETCModalType DemoModal = ETCModalType::Inventory;
		if (FParse::Param(FCommandLine::Get(), TEXT("TCDemoCharSheet"))) { DemoModal = ETCModalType::CharacterSheet; }
		else if (FParse::Param(FCommandLine::Get(), TEXT("TCDemoPause"))) { DemoModal = ETCModalType::Pause; }
		else if (FParse::Param(FCommandLine::Get(), TEXT("TCDemoJournal"))) { DemoModal = ETCModalType::Journal; }
		FTimerHandle DemoModalTimer;
		World->GetTimerManager().SetTimer(DemoModalTimer, [WeakWorld = TWeakObjectPtr<UWorld>(World), DemoModal]()
		{
			UWorld* W = WeakWorld.Get();
			if (!W)
			{
				return;
			}
			if (APlayerController* PC = W->GetFirstPlayerController())
			{
				if (ULocalPlayer* LP = PC->GetLocalPlayer())
				{
					if (UTCUIManagerSubsystem* UI = LP->GetSubsystem<UTCUIManagerSubsystem>())
					{
						UI->OpenModal(DemoModal);
					}
				}
			}
		}, 2.0f, false);
	}

	// 通关结算核验入口：-TCDemoLevelComplete 直接按当前账本汇总开结算卡（布局核验用）
	if (FParse::Param(FCommandLine::Get(), TEXT("TCDemoLevelComplete")))
	{
		FTimerHandle DemoLevelTimer;
		World->GetTimerManager().SetTimer(DemoLevelTimer, [WeakWorld = TWeakObjectPtr<UWorld>(World)]()
		{
			UWorld* W = WeakWorld.Get();
			if (!W)
			{
				return;
			}
			if (APlayerController* PC = W->GetFirstPlayerController())
			{
				if (ULocalPlayer* LP = PC->GetLocalPlayer())
				{
					if (UTCUIManagerSubsystem* UI = LP->GetSubsystem<UTCUIManagerSubsystem>())
					{
						UI->OpenLevelComplete(FName(TEXT("Exit_DockGate")));
					}
				}
			}
		}, 2.2f, false);
	}

	// 全灭结算核验入口：-TCDemoDefeat 直接打开失败结算卡（布局核验用）
	if (FParse::Param(FCommandLine::Get(), TEXT("TCDemoDefeat")))
	{
		FTimerHandle DemoDefeatTimer;
		World->GetTimerManager().SetTimer(DemoDefeatTimer, [WeakWorld = TWeakObjectPtr<UWorld>(World)]()
		{
			UWorld* W = WeakWorld.Get();
			if (!W)
			{
				return;
			}
			if (APlayerController* PC = W->GetFirstPlayerController())
			{
				// 清空小队生命，令核验截图呈现真实的全灭统计（SetHealth 不改死亡标签/尸体）
				if (UTCCharacterRegistrySubsystem* Reg = W->GetSubsystem<UTCCharacterRegistrySubsystem>())
				{
					for (const FTCEntityId& Id : Reg->GetAllEntityIds())
					{
						if (const ITCCombatant* Combatant = Cast<ITCCombatant>(Reg->FindCharacter(Id)))
						{
							if (Combatant->GetAssignedPlayerIndex() >= 0)
							{
								if (UTCAttributeSet* Attrs = Reg->FindAttributeSet(Id))
								{
									Attrs->SetHealth(0.f);
								}
							}
						}
					}
				}
				// 走真实事件路径触发失败卡：CombatEnded=0 → UI.HandleWorldEvent → MaybeOpenDefeat → 面板，
				// 同时校验"世界事件绑定 → 全灭检测 → 面板"整条链路（而非直接调 OpenDefeat）。
				if (UTCWorldLedgerSubsystem* Ledger = W->GetSubsystem<UTCWorldLedgerSubsystem>())
				{
					FTCWorldEvent DefeatEvent;
					DefeatEvent.EventTag = TCTags::WorldEvent::CombatEnded;
					DefeatEvent.PayloadInt = 0;
					Ledger->EmitWorldEvent(DefeatEvent);
				}
			}
		}, 2.2f, false);
	}

	// 搜刮面板核验入口：-TCDemoLoot 直接打开补给箱的搜刮面板
	if (FParse::Param(FCommandLine::Get(), TEXT("TCDemoLoot")))
	{
		FTimerHandle DemoLootTimer;
		World->GetTimerManager().SetTimer(DemoLootTimer, [WeakWorld = TWeakObjectPtr<UWorld>(World)]()
		{
			UWorld* W = WeakWorld.Get();
			if (!W)
			{
				return;
			}
			if (APlayerController* PC = W->GetFirstPlayerController())
			{
				if (ULocalPlayer* LP = PC->GetLocalPlayer())
				{
					if (UTCUIManagerSubsystem* UI = LP->GetSubsystem<UTCUIManagerSubsystem>())
					{
						UI->OpenLootModal(FName(TEXT("Cont_Supply_01")), FText::FromString(TEXT("码头补给箱")));
					}
				}
			}
		}, 2.2f, false);
	}

	// 单位观察面板核验入口：-TCDemoInspect 打开右键观察（敌我同一套面板）并抓图
	if (FParse::Param(FCommandLine::Get(), TEXT("TCDemoInspect")))
	{
		FTimerHandle DemoInspectTimer;
		World->GetTimerManager().SetTimer(DemoInspectTimer, [WeakWorld = TWeakObjectPtr<UWorld>(World)]()
		{
			UWorld* W = WeakWorld.Get();
			if (!W)
			{
				return;
			}

			// 先给守卫挂一个"倒地"，让状态区块有内容可看
			if (UTCCharacterRegistrySubsystem* Registry = W->GetSubsystem<UTCCharacterRegistrySubsystem>())
			{
				const FTCEntityId Guard = FTCEntityId::FromString(TEXT("NPC_DockGuard_01"));
				if (UTCAbilitySystemComponent* GuardASC = Registry->FindAbilitySystem(Guard))
				{
					// 与 Shove 的真实路径保持一致：挂无限 GE + 登记"目标回合结束"到期的回合条目
					const FActiveGameplayEffectHandle Handle = GuardASC->ApplyGameplayEffectToSelf(
						UTCGE_Status_Prone::StaticClass()->GetDefaultObject<UGameplayEffect>(), 1.f,
						GuardASC->MakeEffectContext());

					FTCTurnEffectSpec Spec;
					Spec.InstanceId = FGuid::NewGuid();
					Spec.StatusId = FName(TEXT("Prone"));
					Spec.ConditionTag = TCTags::State::Prone;
					Spec.SourceId = FTCEntityId::FromString(TEXT("Party_Investigator"));
					Spec.TargetId = Guard;
					Spec.RemainingRounds = 1;
					Spec.TickPhase = ETCTurnTickPhase::OnTargetTurnEnd;
					GuardASC->RegisterTurnEffect(Spec, Handle);
				}
			}

			if (APlayerController* PC = W->GetFirstPlayerController())
			{
				if (ULocalPlayer* LP = PC->GetLocalPlayer())
				{
					if (UTCUIManagerSubsystem* UI = LP->GetSubsystem<UTCUIManagerSubsystem>())
					{
						UI->OpenUnitInspect(FTCEntityId::FromString(TEXT("NPC_DockGuard_01")));
					}
				}
			}
		}, 2.0f, false);

		FTimerHandle InspectShotTimer;
		World->GetTimerManager().SetTimer(InspectShotTimer, []()
		{
			FScreenshotRequest::RequestScreenshot(TEXT("InspectCheck"), true, false);
		}, 3.2f, false);
	}

	// 动画核验入口：-TCDemoAnim=Melee1 直接给主角播一个 Mixamo 槽位并抓图
	// （用来肉眼确认重定向后的动作姿态/武器架势，不参与玩法结算）
	FString DemoAnimName;
	if (FParse::Value(FCommandLine::Get(), TEXT("TCDemoAnim="), DemoAnimName))
	{
		FTimerHandle DemoAnimTimer;
		World->GetTimerManager().SetTimer(DemoAnimTimer, [WeakWorld = TWeakObjectPtr<UWorld>(World), DemoAnimName]()
		{
			UWorld* W = WeakWorld.Get();
			UTCCharacterRegistrySubsystem* Registry = W ? W->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
			ATCCharacterBase* Party = Registry
				? Cast<ATCCharacterBase>(Registry->FindCharacter(FTCEntityId::FromString(TEXT("Party_Investigator"))))
				: nullptr;
			if (Party)
			{
				// 拉近角色自带相机臂：沿用真实游戏视角看武器挂点与动作细节
				if (USpringArmComponent* Boom = Party->FindComponentByClass<USpringArmComponent>())
				{
					Boom->TargetArmLength = 420.f;
					Boom->SetRelativeRotation(FRotator(-38.f, 0.f, 0.f));
				}
				const bool bHold = DemoAnimName.Contains(TEXT("Death"));
				if (Party->MainHandProp)
				{
					Party->MainHandProp->SetVisibility(true, true);
				}
				if (Party->OffHandProp)
				{
					Party->OffHandProp->SetVisibility(true, true);
				}
				Party->PlayAnimSlot(FName(*DemoAnimName), 1.f, false, bHold);
			}
		}, 3.0f, false);

		FTimerHandle DemoAnimShotTimer;
		World->GetTimerManager().SetTimer(DemoAnimShotTimer, []()
		{
			FScreenshotRequest::RequestScreenshot(TEXT("AnimCheck"), true, false);
		}, 3.55f, false);
	}

	// 动作动画映射核验入口：-TCDemoAction=Dodge 让当前行动者提交一个真实提案
	FString DemoActionId;
	if (FParse::Value(FCommandLine::Get(), TEXT("TCDemoAction="), DemoActionId))
	{
		FTimerHandle DemoActionTimer;
		World->GetTimerManager().SetTimer(DemoActionTimer, [WeakWorld = TWeakObjectPtr<UWorld>(World), DemoActionId]()
		{
			UWorld* W = WeakWorld.Get();
			UTCTurnManagerSubsystem* TurnManager = W ? W->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
			if (!TurnManager || !TurnManager->IsInCombat())
			{
				return;
			}
			const FTCEntityId ActiveId = TurnManager->GetActiveEntityId();
			if (!ActiveId.IsValid())
			{
				return;
			}
			FTCCombatActionProposal Proposal;
			Proposal.ActorId = ActiveId;
			Proposal.AbilityId = FName(*DemoActionId);
			Proposal.TargetEntityId = FTCEntityId::FromString(TEXT("NPC_DockGuard_01"));
			TurnManager->SubmitProposal(Proposal, 0);
		}, 4.0f, false);
	}

	// 受击特效时长核验入口：-TCDemoImpact 命中瞬间与 3.6s 后各抓一帧，并审计残留粒子宿主
	if (FParse::Param(FCommandLine::Get(), TEXT("TCDemoImpact")))
	{
		FTimerHandle ImpactTimer;
		World->GetTimerManager().SetTimer(ImpactTimer, [WeakWorld = TWeakObjectPtr<UWorld>(World)]()
		{
			UWorld* W = WeakWorld.Get();
			UTCCharacterRegistrySubsystem* Registry = W ? W->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
			// 在镜头必定覆盖的位置引爆（主角脚下前方），否则可能炸在画面外
			AActor* Caster = Registry ? Registry->FindCharacter(FTCEntityId::FromString(TEXT("Party_Investigator"))) : nullptr;
			if (!Caster)
			{
				return;
			}

			const FVector Center = Caster->GetActorLocation() + Caster->GetActorForwardVector() * 120.f - FVector(0.f, 0.f, 40.f);
			TCCombatVFX::PlayExplosion(W, Center, 200.f);
			// 同一位置再叠一发命中火花：用来确认"电火花也会自行消失"
			TCCombatVFX::PlayMeleeImpact(W, Center + FVector(0.f, 0.f, 40.f), false);

			FTimerHandle HotShot;
			W->GetTimerManager().SetTimer(HotShot, []()
			{
				FScreenshotRequest::RequestScreenshot(TEXT("ImpactHot"), true, false);
			}, 0.4f, false);

			FTimerHandle GoneShot;
			W->GetTimerManager().SetTimer(GoneShot, [WeakWorld]( )
			{
				FScreenshotRequest::RequestScreenshot(TEXT("ImpactGone"), true, false);

				int32 RemainingEmitters = 0;
				if (UWorld* World2 = WeakWorld.Get())
				{
					for (TActorIterator<AEmitter> It(World2); It; ++It)
					{
						++RemainingEmitters;
					}
				}
				UE_LOG(LogTemp, Warning, TEXT("[VFXAudit] 特效触发 3.6s 后，场上残留粒子宿主：%d"), RemainingEmitters);
			}, 3.6f, false);
		}, 2.0f, false);
	}

	// 技能表现族核验入口：-TCDemoAbilityFx=Radiant/Buff/Shove，在主角前方直接播放对应 VFX。
	// 只用于截图确认粒子/光照质感，与真实结算解耦；真实结算仍走 TCDemoSpell 或手玩。
	FString DemoAbilityFx;
	if (FParse::Value(FCommandLine::Get(), TEXT("TCDemoAbilityFx="), DemoAbilityFx))
	{
		FTimerHandle AbilityFxTimer;
		World->GetTimerManager().SetTimer(AbilityFxTimer,
			[WeakWorld = TWeakObjectPtr<UWorld>(World), DemoAbilityFx]()
			{
				UWorld* W = WeakWorld.Get();
				UTCCharacterRegistrySubsystem* Registry = W ? W->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
				AActor* Caster = Registry
					? Registry->FindCharacter(FTCEntityId::FromString(TEXT("Party_Investigator")))
					: nullptr;
				if (!Caster)
				{
					return;
				}

				const FVector Center = Caster->GetActorLocation()
					+ Caster->GetActorForwardVector() * 150.f
					+ FVector(0.f, 0.f, 20.f);
				if (DemoAbilityFx.Equals(TEXT("Radiant"), ESearchCase::IgnoreCase))
				{
					TCCombatVFX::PlayRadiantImpact(W, Center);
				}
				else if (DemoAbilityFx.Equals(TEXT("Buff"), ESearchCase::IgnoreCase))
				{
					TCCombatVFX::PlayBuffAura(W, Center);
				}
				else if (DemoAbilityFx.Equals(TEXT("Shove"), ESearchCase::IgnoreCase))
				{
					TCCombatVFX::PlayShoveImpact(W, Center);
				}
			}, 2.4f, false);

		FTimerHandle AbilityFxShotTimer;
		World->GetTimerManager().SetTimer(AbilityFxShotTimer, []()
		{
			FScreenshotRequest::RequestScreenshot(TEXT("AbilityFxCheck"), true, false);
		}, 2.55f, false);
	}

	// 倒地表现核验入口：-TCDemoProne 给守卫挂 Prone 并抓图（验证"推倒有表现"）
	if (FParse::Param(FCommandLine::Get(), TEXT("TCDemoProne")))
	{
		FTimerHandle DemoProneTimer;
		World->GetTimerManager().SetTimer(DemoProneTimer, [WeakWorld = TWeakObjectPtr<UWorld>(World)]()
		{
			UWorld* W = WeakWorld.Get();
			UTCCharacterRegistrySubsystem* Registry = W ? W->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
			if (!Registry)
			{
				return;
			}

			for (const TCHAR* GuardName : { TEXT("NPC_DockGuard_01"), TEXT("NPC_DockGuard_02") })
			{
				const FTCEntityId Guard = FTCEntityId::FromString(GuardName);
				if (UTCAbilitySystemComponent* GuardASC = Registry->FindAbilitySystem(Guard))
				{
					GuardASC->ApplyGameplayEffectToSelf(
						UTCGE_Status_Prone::StaticClass()->GetDefaultObject<UGameplayEffect>(), 1.f,
						GuardASC->MakeEffectContext());
				}
			}
		}, 2.0f, false);

		FTimerHandle ProneShotTimer;
		World->GetTimerManager().SetTimer(ProneShotTimer, []()
		{
			FScreenshotRequest::RequestScreenshot(TEXT("ProneCheck"), true, false);
		}, 2.8f, false);
	}

	// 对话 UI 核验入口：-TCDemoDialogue 展示检定结果；-TCDemoDialogueVoice 停在内心旁白；
	// -TCDemoDialogueChoices 停在主选项列表，便于核验回应卡信息层次。
	if (FParse::Param(FCommandLine::Get(), TEXT("TCDemoDialogue"))
		|| FParse::Param(FCommandLine::Get(), TEXT("TCDemoDialogueVoice"))
		|| FParse::Param(FCommandLine::Get(), TEXT("TCDemoDialogueChoices")))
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

			if (FParse::Param(FCommandLine::Get(), TEXT("TCDemoDialogueVoice")))
			{
				DialogueManager->ContinueDialogue(Initiator);
				return;
			}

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
									for (int32 Step = 0; Step < 6; ++Step)
									{
										const FTCDialogueClientView& StepView = Manager2->GetClientView();
										const bool bHasChoices = StepView.Choices.ContainsByPredicate(
											[](const FTCDialogueChoiceVM& Choice)
											{
												return !Choice.bIsImplicitContinue;
											});
										if (bHasChoices || !Manager2->IsDialogueActive())
										{
											break;
										}
										Manager2->ContinueDialogue(Initiator);
									}

								if (FParse::Param(FCommandLine::Get(), TEXT("TCDemoDialogueChoices")))
								{
									return;
								}

									// 再进一步：直接投一次白色游说检定，让"检定拆解横幅"出现在截图里
									FTimerHandle RollTimer;
									W3->GetTimerManager().SetTimer(RollTimer, [WeakW3 = TWeakObjectPtr<UWorld>(W3), Initiator]()
									{
										UWorld* W4 = WeakW3.Get();
										UTCDialogueManagerSubsystem* Manager3 = W4 ? W4->GetSubsystem<UTCDialogueManagerSubsystem>() : nullptr;
										if (!Manager3 || !Manager3->IsDialogueActive())
										{
											return;
										}

										const FTCDialogueClientView& View = Manager3->GetClientView();
										for (int32 ChoiceIdx = 0; ChoiceIdx < View.Choices.Num(); ++ChoiceIdx)
										{
											const FTCDialogueChoiceVM& Choice = View.Choices[ChoiceIdx];
											if (!Choice.bIsImplicitContinue && Choice.bIsSkillCheck && !Choice.bIsLocked)
											{
												Manager3->SelectChoice(Choice.ChoiceIndex, Initiator);
												break;
											}
										}
									}, 0.55f, false);
								}
							}
						}, 0.6f, false);
					}
				}
			}, 0.4f, false);
		}, 3.0f, false);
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
