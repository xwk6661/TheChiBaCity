// Copyright TheChiBaCity. All Rights Reserved.

#include "TCUIManagerSubsystem.h"
#include "TCHUDOverlayWidget.h"
#include "TCDialogueManagerSubsystem.h"
#include "TCDialogueClientEvents.h"
#include "TCTurnManagerSubsystem.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCAttributeSet.h"
#include "TCInterfaces.h"
#include "TCGameplayTags.h"
#include "TCLog.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Widgets/SWeakWidget.h"

void UTCUIManagerSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// 客户端：订阅 Server 下发的对话视图（观战与发起者共用同一条通路）
	FTCDialogueClientEvents::OnDialogueViewReceived.AddUObject(this, &UTCUIManagerSubsystem::SetReplicatedDialogueView);

	if (UWorld* World = GetWorld())
	{
		if (UTCTurnManagerSubsystem* TurnManager = World->GetSubsystem<UTCTurnManagerSubsystem>())
		{
			TurnManager->OnCombatPhaseChanged.AddWeakLambda(this, [this](ETCCombatPhase, ETCCombatPhase) { RefreshHUD(); });
			TurnManager->OnTurnStarted.AddWeakLambda(this, [this](FTCEntityId, int32) { RefreshHUD(); });
			TurnManager->OnTurnEnded.AddWeakLambda(this, [this](FTCEntityId) { RefreshHUD(); });
			// 战斗操作反馈（拒绝原因 / 命中 / 伤害）-> 屏幕浮动提示
			TurnManager->OnCombatFeedback.AddWeakLambda(this, [this](FText Message, FLinearColor Color, bool)
			{
				PushToast(Message, Color);
			});
		}

		if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
		{
			Ledger->OnWorldEventEmitted.AddUObject(this, &UTCUIManagerSubsystem::HandleWorldEvent);
		}
	}

	UE_LOG(LogTCUI, Log, TEXT("[UI] 模态栈初始化（0-Tick，无头安全）"));
}

void UTCUIManagerSubsystem::BindWorldEvents()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// LocalPlayerSubsystem 的 Initialize 可能早于世界子系统创建，此处（HUD 挂载时）补绑一次，
	// 否则战斗浮动提示与战况日志会永久收不到事件（历史 bug）。
	if (UTCTurnManagerSubsystem* TurnManager = World->GetSubsystem<UTCTurnManagerSubsystem>())
	{
		TurnManager->OnCombatPhaseChanged.RemoveAll(this);
		TurnManager->OnTurnStarted.RemoveAll(this);
		TurnManager->OnTurnEnded.RemoveAll(this);
		TurnManager->OnCombatFeedback.RemoveAll(this);

		TurnManager->OnCombatPhaseChanged.AddWeakLambda(this, [this](ETCCombatPhase, ETCCombatPhase) { RefreshHUD(); });
		TurnManager->OnTurnStarted.AddWeakLambda(this, [this](FTCEntityId, int32) { RefreshHUD(); });
		TurnManager->OnTurnEnded.AddWeakLambda(this, [this](FTCEntityId) { RefreshHUD(); });
		TurnManager->OnCombatFeedback.AddWeakLambda(this, [this](FText Message, FLinearColor Color, bool)
		{
			PushToast(Message, Color);
		});
	}

	if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
	{
		Ledger->OnWorldEventEmitted.RemoveAll(this);
		Ledger->OnWorldEventEmitted.AddUObject(this, &UTCUIManagerSubsystem::HandleWorldEvent);
	}
}

void UTCUIManagerSubsystem::Deinitialize()
{
	DetachViewportHUD();
	FTCDialogueClientEvents::OnDialogueViewReceived.RemoveAll(this);
	ModalStack.Reset();
	Super::Deinitialize();
}

void UTCUIManagerSubsystem::AttachViewportHUD()
{
	// 世界子系统此时已就绪：补绑战斗反馈/世界事件（Initialize 阶段可能拿不到）
	BindWorldEvents();

	if (HUDWidget.IsValid())
	{
		return;
	}

	if (IsRunningDedicatedServer() || FParse::Param(FCommandLine::Get(), TEXT("nullrhi")))
	{
		return;
	}

	if (!GEngine || !GEngine->GameViewport)
	{
		return;
	}

	HUDWidget = SNew(STCHUDOverlayWidget).UIManager(this);
	ViewportHostWidget = SNew(SWeakWidget).PossiblyNullContent(HUDWidget.ToSharedRef());
	GEngine->GameViewport->AddViewportWidgetContent(ViewportHostWidget.ToSharedRef(), 10);
	RefreshHUD();
}

void UTCUIManagerSubsystem::DetachViewportHUD()
{
	if (ViewportHostWidget.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(ViewportHostWidget.ToSharedRef());
	}
	ViewportHostWidget.Reset();
	HUDWidget.Reset();
}

void UTCUIManagerSubsystem::RefreshHUD()
{
	if (HUDWidget.IsValid())
	{
		HUDWidget->RefreshFromSubsystem();
	}
}

void UTCUIManagerSubsystem::PushToast(const FText& Text, const FLinearColor& Color, float DurationSeconds)
{
	if (Text.IsEmpty())
	{
		return;
	}

	ToastText = Text;
	ToastColor = Color;
	bToastActive = true;
	RefreshHUD();

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// 0-Tick：到期由世界计时器清除并刷新一次，不做每帧轮询
	World->GetTimerManager().ClearTimer(ToastTimerHandle);
	TWeakObjectPtr<UTCUIManagerSubsystem> WeakThis(this);
	World->GetTimerManager().SetTimer(ToastTimerHandle, [WeakThis]()
	{
		if (UTCUIManagerSubsystem* Self = WeakThis.Get())
		{
			Self->bToastActive = false;
			Self->RefreshHUD();
		}
	}, FMath::Max(0.5f, DurationSeconds), false);
}

void UTCUIManagerSubsystem::HandleWorldEvent(const FTCWorldEvent& Event)
{
	if (Event.EventTag == TCTags::WorldEvent::CombatStarted)
	{
		LastCombatOutcome = -1;
		CloseVerbMenu();
	}
	else if (Event.EventTag == TCTags::WorldEvent::CombatEnded)
	{
		LastCombatOutcome = Event.PayloadInt;
	}

	FString Entry;
	if (Event.EventTag == TCTags::WorldEvent::CombatStarted)
	{
		Entry = FString::Printf(TEXT("[战斗开始] 参战 %d 人 · 掷先攻"), Event.PayloadInt);
	}
	else if (Event.EventTag == TCTags::Cue::CombatHit)
	{
		Entry = FString::Printf(TEXT("[命中] %s -> %s (%s) 造成 %d 点伤害"),
			*Event.InstigatorId.ToString(), *Event.TargetId.ToString(), *Event.PayloadName.ToString(), Event.PayloadInt);
	}
	else if (Event.EventTag == TCTags::Cue::CombatMiss)
	{
		Entry = FString::Printf(TEXT("[未命中] %s -> %s (%s)"),
			*Event.InstigatorId.ToString(), *Event.TargetId.ToString(), *Event.PayloadName.ToString());
	}
	else if (Event.EventTag == TCTags::WorldEvent::EntityDied)
	{
		Entry = FString::Printf(TEXT("[阵亡] %s 已倒下"), *Event.TargetId.ToString());
	}
	else if (Event.EventTag == TCTags::WorldEvent::DoorUnlocked)
	{
		Entry = FString::Printf(TEXT("[解锁/开启] %s (%s)"), *Event.TargetId.ToString(), *Event.PayloadName.ToString());
	}
	else if (Event.EventTag == TCTags::WorldEvent::ItemMoved)
	{
		Entry = FString::Printf(TEXT("[拾取] 从 %s 获得 %d 种物品"), *Event.PayloadName.ToString(), Event.PayloadInt);
	}
	else if (Event.EventTag == TCTags::WorldEvent::CombatEnded)
	{
		Entry = Event.PayloadInt == 1 ? TEXT("[战斗结束] 胜利！可搜刮敌人尸体获取钥匙/物资") : TEXT("[战斗结束] 小队全灭");
	}
	else
	{
		Entry = FString::Printf(TEXT("[%s] %s (%d)"),
			*Event.EventTag.ToString(), *Event.PayloadName.ToString(), Event.PayloadInt);
	}

	RecentEventLogs.Add(Entry);
	if (RecentEventLogs.Num() > 6)
	{
		RecentEventLogs.RemoveAt(0, RecentEventLogs.Num() - 6);
	}
	RefreshHUD();
}

void UTCUIManagerSubsystem::OpenVerbMenu(const FTCEntityId& TargetId, const FText& DisplayTitle, const TArray<FTCAffordanceOption>& Options)
{
	bVerbMenuOpen = true;
	VerbMenuTargetId = TargetId;
	VerbMenuTitle = DisplayTitle;
	VerbMenuOptions = Options;
	RefreshHUD();
}

void UTCUIManagerSubsystem::CloseVerbMenu()
{
	if (!bVerbMenuOpen)
	{
		return;
	}
	bVerbMenuOpen = false;
	VerbMenuTargetId = FTCEntityId();
	VerbMenuTitle = FText::GetEmpty();
	VerbMenuOptions.Reset();
	RefreshHUD();
}

void UTCUIManagerSubsystem::SelectVerbOption(int32 OptionIndex)
{
	if (!bVerbMenuOpen || !VerbMenuOptions.IsValidIndex(OptionIndex))
	{
		return;
	}

	const FTCAffordanceOption Chosen = VerbMenuOptions[OptionIndex];
	const FTCEntityId TargetId = VerbMenuTargetId;
	if (!Chosen.bEnabled)
	{
		return;
	}

	CloseVerbMenu();
	OnVerbSelected.Broadcast(TargetId, Chosen.VerbId);
}

void UTCUIManagerSubsystem::HandleChoiceHotkey(int32 Index)
{
	if (bVerbMenuOpen)
	{
		SelectVerbOption(Index);
		return;
	}

	const FTCDialogueClientView View = GetDialogueView();
	if (View.bIsActive && View.Choices.IsValidIndex(Index) && !View.Choices[Index].bIsLocked)
	{
		OnDialogueChoiceSelected.Broadcast(View.Choices[Index].ChoiceIndex);
	}
}

void UTCUIManagerSubsystem::ToggleInventoryDrawer()
{
	bInventoryDrawerOpen = !bInventoryDrawerOpen;
	RefreshHUD();
}

void UTCUIManagerSubsystem::ToggleCombatLog()
{
	bCombatLogCollapsed = !bCombatLogCollapsed;
	RefreshHUD();
}

void UTCUIManagerSubsystem::DismissCombatBanner()
{
	LastCombatOutcome = -1;
	RefreshHUD();
}

void UTCUIManagerSubsystem::SetAttackTargetingMode(bool bEnabled)
{
	if (bAttackTargetingMode != bEnabled)
	{
		bAttackTargetingMode = bEnabled;
		RefreshHUD();
	}
}

bool UTCUIManagerSubsystem::OpenModal(ETCModalType Type)
{
	if (Type == ETCModalType::None)
	{
		return false;
	}

	if (ModalStack.Contains(Type))
	{
		return true;
	}

	// 对话与背包/暂停互斥：打开对话时先关闭其它模态
	if (Type == ETCModalType::Dialogue)
	{
		ModalStack.RemoveAll([](const ETCModalType& Existing)
		{
			return Existing != ETCModalType::Dialogue;
		});
	}
	else if (ModalStack.Contains(ETCModalType::Dialogue))
	{
		UE_LOG(LogTCUI, Warning, TEXT("[UI] 对话进行中，拒绝打开模态 %d"), static_cast<int32>(Type));
		return false;
	}

	ModalStack.Add(Type);
	OnModalStackChanged.Broadcast(GetTopModal());
	RefreshHUD();
	return true;
}

void UTCUIManagerSubsystem::CloseModal(ETCModalType Type)
{
	ModalStack.Remove(Type);
	OnModalStackChanged.Broadcast(GetTopModal());
	RefreshHUD();
}

void UTCUIManagerSubsystem::CloseAllModals()
{
	ModalStack.Reset();
	OnModalStackChanged.Broadcast(ETCModalType::None);
	RefreshHUD();
}

ETCModalType UTCUIManagerSubsystem::GetTopModal() const
{
	return ModalStack.Num() > 0 ? ModalStack.Last() : ETCModalType::None;
}

bool UTCUIManagerSubsystem::IsModalOpen(ETCModalType Type) const
{
	return ModalStack.Contains(Type);
}

FTCDialogueClientView UTCUIManagerSubsystem::GetDialogueView() const
{
	const UWorld* World = GetWorld();

	// 客户端只认 Server 下发的镜像；Server/Standalone 直读权威状态
	if (World && World->GetNetMode() == NM_Client)
	{
		return ReplicatedDialogueView;
	}

	if (World)
	{
		if (const UTCDialogueManagerSubsystem* DialogueManager = World->GetSubsystem<UTCDialogueManagerSubsystem>())
		{
			return DialogueManager->GetClientView();
		}
	}

	return FTCDialogueClientView();
}

void UTCUIManagerSubsystem::SetReplicatedDialogueView(const FTCDialogueClientView& View)
{
	ReplicatedDialogueView = View;

	if (View.bIsActive)
	{
		OpenModal(ETCModalType::Dialogue);
	}
	else
	{
		CloseModal(ETCModalType::Dialogue);
	}

	OnModalStackChanged.Broadcast(GetTopModal());
	RefreshHUD();
}

FTCCombatHUDView UTCUIManagerSubsystem::BuildCombatHUDView() const
{
	FTCCombatHUDView View;
	View.LastCombatOutcome = LastCombatOutcome;

	const UWorld* World = GetWorld();
	if (!World)
	{
		return View;
	}

	if (const ULocalPlayer* LP = GetLocalPlayer())
	{
		if (const APlayerController* PC = LP->GetPlayerController(World))
		{
			if (const APawn* Pawn = PC->GetPawn())
			{
				if (const ITCCombatant* Combatant = Cast<ITCCombatant>(Pawn))
				{
					View.ControlledEntity = Combatant->GetEntityId();
				}
				if (const ACharacter* Char = Cast<ACharacter>(Pawn))
				{
					// TCUI 不依赖 TCInteraction：用移动组件的蹲伏状态（蹲伏意图/实际蹲伏）即可
					const UCharacterMovementComponent* MoveComp = Char->GetCharacterMovement();
					View.bIsCrouched = MoveComp && MoveComp->IsCrouching();
				}
			}
		}
	}

	const UTCTurnManagerSubsystem* TurnManager = World->GetSubsystem<UTCTurnManagerSubsystem>();
	const UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	const bool bInCombat = TurnManager && TurnManager->IsInCombat();

	if (const UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
	{
		if (const FTCContainerRecord* Inv = Ledger->GetContainer(FName(TEXT("Player_Inventory"))))
		{
			for (const TPair<FName, int32>& Pair : Inv->Items)
			{
				if (Pair.Value > 0)
				{
					View.InventoryItems.Add(FString::Printf(TEXT("%s x%d"), *Pair.Key.ToString(), Pair.Value));
				}
			}
		}

		const bool bGateOpen = Ledger->GetFact(FName(TEXT("DockGate_Open"))) > 0;
		const bool bHasKey = Ledger->GetItemCount(FName(TEXT("Player_Inventory")), FName(TEXT("Key_DockGate"))) > 0;
		const bool bGuardCorpse = Ledger->HasCorpse(FTCEntityId(FName(TEXT("NPC_DockGuard_01"))));
		const bool bHasClue = Ledger->GetFact(FName(TEXT("Clue_DockLedger"))) > 0;

		if (bGateOpen)
		{
			View.ObjectiveTitle = TEXT("任务完成 · 突破码头封锁");
			View.ObjectiveHint = TEXT("已开启「码头铁门」，可继续探索码头");
		}
		else if (bInCombat)
		{
			View.ObjectiveTitle = TEXT("遭遇战 · 码头守卫");
			View.ObjectiveHint = TEXT("左键敌人自动接近攻击 · 左键绿框格移动 · Space 结束回合");
		}
		else if (bHasKey)
		{
			View.ObjectiveTitle = TEXT("持有「码头铁门钥匙」");
			View.ObjectiveHint = TEXT("前往东北方点击「码头铁门 (Gate_Dock_01)」开门通关");
		}
		else if (bGuardCorpse)
		{
			View.ObjectiveTitle = TEXT("守卫已倒下");
			View.ObjectiveHint = TEXT("点击倒地的守卫搜刮「铁门钥匙」");
		}
		else if (bHasClue)
		{
			View.ObjectiveTitle = TEXT("账本线索已入手");
			View.ObjectiveHint = TEXT("与守卫交谈说服放行（白检定已解锁），或右键守卫开战");
		}
		else
		{
			View.ObjectiveTitle = TEXT("目标：突破码头门禁");
			View.ObjectiveHint = TEXT("左键地面寻路 · 点击守卫交谈/扒窃/开战 · 或调查补给箱与侧门");
		}
	}

	if (bInCombat)
	{
		View.bInCombat = true;
		View.Round = TurnManager->GetRoundNumber();
		View.ActiveEntity = TurnManager->GetActiveEntityId();
		View.ActivePlayerIndex = TurnManager->GetActivePlayerIndex();

		if (Registry)
		{
			if (const UTCAttributeSet* Attributes = Registry->FindAttributeSet(View.ActiveEntity))
			{
				View.MovementBudgetUnits = Attributes->GetMovementBudgetUnits();
				View.ActionPoints = Attributes->GetActionPoints();
			}
		}
	}

	if (Registry)
	{
		TArray<FTCEntityId> OrderedIds;
		if (bInCombat && TurnManager)
		{
			for (const FTCInitiativeEntry& Entry : TurnManager->GetInitiativeOrder())
			{
				OrderedIds.AddUnique(Entry.EntityId);
			}
		}
		for (const FTCEntityId& Id : Registry->GetAllEntityIds())
		{
			OrderedIds.AddUnique(Id);
		}

		for (const FTCEntityId& Id : OrderedIds)
		{
			const AActor* CharActor = Registry->FindCharacter(Id);
			const ITCCombatant* Combatant = Cast<ITCCombatant>(CharActor);
			const UTCAttributeSet* Attrs = Registry->FindAttributeSet(Id);
			if (!CharActor || !Combatant || !Attrs)
			{
				continue;
			}

			FTCCombatUnitHUDInfo Info;
			Info.EntityId = Id;
			Info.PlayerIndex = Combatant->GetAssignedPlayerIndex();
			Info.Health = Attrs->GetHealth();
			Info.MaxHealth = Attrs->GetMaxHealth();
			Info.ArmorClass = FMath::RoundToInt(Attrs->GetArmorClass());
			Info.bAlive = Combatant->IsCombatAlive();
			Info.bIsActiveTurn = bInCombat && (Id == View.ActiveEntity);
			View.Units.Add(Info);
		}
	}

	return View;
}
