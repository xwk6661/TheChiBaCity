// Copyright TheChiBaCity. All Rights Reserved.

#include "TCUIManagerSubsystem.h"
#include "TCInputGate.h"
#include "TCHUDOverlayWidget.h"
#include "TCUIStyle.h"
#include "TCDialogueManagerSubsystem.h"
#include "TCDialogueClientEvents.h"
#include "TCTurnManagerSubsystem.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCSaveSubsystem.h"
#include "TCQuestSubsystem.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCAttributeSet.h"
#include "TCAbilitySystemComponent.h"
#include "TCCombatActionCatalog.h"
#include "TCItemCatalog.h"
#include "TCProgressionSubsystem.h"
#include "TCDataAssets.h"
#include "TCRuleResolver.h"
#include "TCDnDRuleLibrary.h"
#include "TCInterfaces.h"
#include "TCGameplayTags.h"
#include "TCLog.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/DateTime.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Widgets/SWeakWidget.h"

namespace
{
	/** 存档头里的 ISO-8601 时间戳（FDateTime::Now 写入，已是本地时间）→ "MM-dd HH:mm"；解析不了就原样显示 */
	FString FormatSaveTimestamp(const FString& IsoTimestamp)
	{
		FDateTime Parsed;
		if (FDateTime::ParseIso8601(*IsoTimestamp, Parsed))
		{
			return Parsed.ToString(TEXT("%m-%d %H:%M"));
		}
		return IsoTimestamp;
	}

	FString FormatSaveSlotInfo(const FTCSaveSlotInfo& Info)
	{
		FString Text = FormatSaveTimestamp(Info.Timestamp);
		if (!Info.MapName.IsEmpty())
		{
			Text += TEXT(" · ") + FPaths::GetBaseFilename(Info.MapName);
		}
		return Text;
	}

	FString AbilityTagToAbbrev(const FGameplayTag& Tag)
	{
		if (Tag == TCTags::Ability::Strength) return TEXT("STR");
		if (Tag == TCTags::Ability::Dexterity) return TEXT("DEX");
		if (Tag == TCTags::Ability::Constitution) return TEXT("CON");
		if (Tag == TCTags::Ability::Intelligence) return TEXT("INT");
		if (Tag == TCTags::Ability::Wisdom) return TEXT("WIS");
		if (Tag == TCTags::Ability::Charisma) return TEXT("CHA");
		return TEXT("---");
	}

	TArray<FString> GatherConditionNames(const UTCAbilitySystemComponent* ASC, bool bIsCrouched)
	{
		TArray<FString> Out;
		if (bIsCrouched)
		{
			Out.Add(TEXT("潜行"));
		}
		if (!ASC)
		{
			return Out;
		}
		if (ASC->HasMatchingGameplayTag(TCTags::State::Bless)) Out.Add(TEXT("祝福+1d4"));
		if (ASC->HasMatchingGameplayTag(TCTags::State::Dodging)) Out.Add(TEXT("回避"));
		if (ASC->HasMatchingGameplayTag(TCTags::State::Disengaged)) Out.Add(TEXT("撤离"));
		if (ASC->HasMatchingGameplayTag(TCTags::State::Prone)) Out.Add(TEXT("倒地"));
		if (ASC->HasMatchingGameplayTag(TCTags::State::Burning)) Out.Add(TEXT("燃烧"));
		if (ASC->HasMatchingGameplayTag(TCTags::State::Poisoned)) Out.Add(TEXT("中毒"));
		if (ASC->HasMatchingGameplayTag(TCTags::State::Blinded)) Out.Add(TEXT("目盲"));
		if (ASC->HasMatchingGameplayTag(TCTags::State::Stunned)) Out.Add(TEXT("震慑"));
		if (ASC->HasMatchingGameplayTag(TCTags::State::Concentration)) Out.Add(TEXT("专注中"));
		return Out;
	}

	FString FormatConditionStatusId(FName StatusId)
	{
		return UTCCombatActionCatalog::GetStatusDescription(StatusId).ToString();
	}
}

void UTCUIManagerSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	FTCDialogueClientEvents::OnDialogueViewReceived.AddUObject(this, &UTCUIManagerSubsystem::SetReplicatedDialogueView);
	BindWorldEvents();
	SyncInputBlockers();

	UE_LOG(LogTCUI, Log, TEXT("[UI] 模态栈与全游戏界面 ViewModel 初始化（0-Tick，无头安全）"));
}

void UTCUIManagerSubsystem::BindWorldEvents()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (UTCTurnManagerSubsystem* TurnManager = World->GetSubsystem<UTCTurnManagerSubsystem>())
	{
		TurnManager->OnCombatPhaseChanged.RemoveAll(this);
		TurnManager->OnTurnStarted.RemoveAll(this);
		TurnManager->OnTurnEnded.RemoveAll(this);
		TurnManager->OnCombatFeedback.RemoveAll(this);
		TurnManager->OnHoverPreviewChanged.RemoveAll(this);
		TurnManager->OnReactionPrompt.RemoveAll(this);

		TurnManager->OnCombatPhaseChanged.AddWeakLambda(this, [this](ETCCombatPhase, ETCCombatPhase) { RefreshHUD(); });
		TurnManager->OnTurnStarted.AddWeakLambda(this, [this](FTCEntityId, int32) { RefreshHUD(); });
		TurnManager->OnTurnEnded.AddWeakLambda(this, [this](FTCEntityId) { RefreshHUD(); });
		TurnManager->OnHoverPreviewChanged.AddWeakLambda(this, [this]() { RefreshHUD(); });
		TurnManager->OnCombatFeedback.AddWeakLambda(this, [this](FText Message, FLinearColor Color, bool)
		{
			PushToast(Message, Color);
		});
		TurnManager->OnReactionPrompt.AddUObject(this, &UTCUIManagerSubsystem::HandleReactionPrompt);
	}

	if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
	{
		Ledger->OnWorldEventEmitted.RemoveAll(this);
		Ledger->OnInventoryChanged.RemoveAll(this);
		Ledger->OnEquipmentChanged.RemoveAll(this);

		Ledger->OnWorldEventEmitted.AddUObject(this, &UTCUIManagerSubsystem::HandleWorldEvent);
		Ledger->OnInventoryChanged.AddWeakLambda(this, [this]() { RefreshHUD(); });
		Ledger->OnEquipmentChanged.AddWeakLambda(this, [this](const FTCEntityId&) { RefreshHUD(); });
	}
}

void UTCUIManagerSubsystem::Deinitialize()
{
	DetachViewportHUD();
	FTCDialogueClientEvents::OnDialogueViewReceived.RemoveAll(this);
	ModalStack.Reset();
	if (UTCInputGateSubsystem* Gate = UTCInputGateSubsystem::Get(this))
	{
		Gate->ClearBlockers();
	}
	Super::Deinitialize();
}

void UTCUIManagerSubsystem::AttachViewportHUD()
{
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
		if (Event.PayloadInt == 0)
		{
			// 战斗非胜利结束：只有在小队确实全灭时才弹失败结算，避免把中止的战斗误判为败北
			MaybeOpenDefeat();
		}
	}

	const FString SrcName = TCUIStyle::FormatEntityDisplayName(Event.InstigatorId);
	const FString DstName = TCUIStyle::FormatEntityDisplayName(Event.TargetId);

	FString Entry;
	if (Event.EventTag == TCTags::WorldEvent::CombatStarted)
	{
		Entry = FString::Printf(TEXT("[战斗开始] 参战 %d 人 · 掷先攻"), Event.PayloadInt);
	}
	else if (Event.EventTag == TCTags::Cue::CombatHit)
	{
		Entry = FString::Printf(TEXT("[命中] %s → %s 造成 %d 点伤害"),
			*SrcName, *DstName, Event.PayloadInt);
	}
	else if (Event.EventTag == TCTags::Cue::CombatMiss)
	{
		Entry = FString::Printf(TEXT("[未命中] %s → %s"),
			*SrcName, *DstName);
	}
	else if (Event.EventTag == TCTags::Cue::CombatHeal)
	{
		Entry = FString::Printf(TEXT("[治疗] %s → %s 恢复 %d 点生命"),
			*SrcName, *DstName, Event.PayloadInt);
	}
	else if (Event.EventTag == TCTags::WorldEvent::CombatAction)
	{
		const FTCCombatActionDef* Def = UTCCombatActionCatalog::FindActionDef(Event.PayloadName);
		const FString ActionName = Def ? Def->DisplayName.ToString() : Event.PayloadName.ToString();
		Entry = Event.TargetId.IsValid()
			? FString::Printf(TEXT("[行动] %s 使用「%s」→ %s"), *SrcName, *ActionName, *DstName)
			: FString::Printf(TEXT("[行动] %s 使用「%s」"), *SrcName, *ActionName);
	}
	else if (Event.EventTag == TCTags::WorldEvent::StatusChanged)
	{
		Entry = FString::Printf(TEXT("[状态] %s %s"), *DstName,
			*(FormatStatusShortName(Event.PayloadName) + (Event.PayloadInt > 0 ? TEXT("（挂载）") : TEXT("（解除）"))));
	}
	else if (Event.EventTag == TCTags::WorldEvent::EntityDied)
	{
		Entry = FString::Printf(TEXT("[倒下] %s 已失去战斗力"), *DstName);
	}
	else if (Event.EventTag == TCTags::WorldEvent::DoorUnlocked)
	{
		Entry = FString::Printf(TEXT("[开启] %s 已开启"), *Event.TargetId.ToString());
	}
	else if (Event.EventTag == TCTags::WorldEvent::ItemMoved)
	{
		Entry = FString::Printf(TEXT("[物资] 获得 %s x%d"), *UTCItemCatalog::GetItemDisplayName(Event.PayloadName), Event.PayloadInt);
	}
	else if (Event.EventTag == TCTags::WorldEvent::CombatEnded)
	{
		Entry = Event.PayloadInt == 1 ? TEXT("[战斗胜利] 可搜刮敌人尸体获取钥匙与装备") : TEXT("[战斗失利] 小队全灭");
	}
	else if (Event.EventTag == TCTags::WorldEvent::LevelCompleted)
	{
		Entry = FString::Printf(TEXT("[通关] %s 穿过出口 %s，码头封锁已突破"), *SrcName, *Event.PayloadName.ToString());
	}
	else if (Event.EventTag == TCTags::WorldEvent::SaveLoaded)
	{
		Entry = TEXT("[读档] 进度已恢复");
		// 读档后清掉上一场的胜负横幅，并关掉可能残留的失败卡（读档即放弃上次全灭）
		LastCombatOutcome = -1;
		if (IsModalOpen(ETCModalType::Defeat))
		{
			CloseModal(ETCModalType::Defeat);
		}
	}
	else if (Event.EventTag == TCTags::WorldEvent::LevelUp)
	{
		Entry = FString::Printf(TEXT("[成长] 小队升至 Lv.%d：生命上限、熟练加值与法术位已提升"), Event.PayloadInt);
		PushToast(FText::FromString(FString::Printf(TEXT("等级提升 · Lv.%d"), Event.PayloadInt)),
			TCUIStyle::Palette::GoldTitle, 4.0f);
	}
	else if (Event.EventTag == TCTags::WorldEvent::ShortRest)
	{
		Entry = FString::Printf(TEXT("[休整] 小队短休，恢复 %d 点生命并回满一环法术位"), Event.PayloadInt);
		PushToast(FText::FromString(FString::Printf(TEXT("短休完成 · 恢复 %d 生命"), Event.PayloadInt)),
			TCUIStyle::Palette::Success, 3.2f);
	}
	else if (Event.EventTag == TCTags::WorldEvent::LongRest)
	{
		Entry = FString::Printf(TEXT("[长休] 小队在背风处扎营，恢复 %d 点生命，短休次数已重置"), Event.PayloadInt);
		PushToast(FText::FromString(TEXT("长休完成 · 全队回满")),
			TCUIStyle::Palette::GoldTitle, 3.6f);
	}
	else
	{
		Entry = FString::Printf(TEXT("[%s] %s (%d)"),
			*Event.EventTag.ToString(), *Event.PayloadName.ToString(), Event.PayloadInt);
	}

	// 通关结算卡：服务端只发一次 LevelCompleted，这里即时弹出
	if (Event.EventTag == TCTags::WorldEvent::LevelCompleted)
	{
		OpenLevelComplete(Event.PayloadName);
	}

	RecentEventLogs.Add(Entry);
	if (RecentEventLogs.Num() > 14)
	{
		RecentEventLogs.RemoveAt(0, RecentEventLogs.Num() - 14);
	}
	RefreshHUD();
}

void UTCUIManagerSubsystem::OpenVerbMenu(const FTCEntityId& TargetId, const FText& DisplayTitle, const TArray<FTCAffordanceOption>& Options)
{
	bVerbMenuOpen = true;
	VerbMenuTargetId = TargetId;
	VerbMenuTitle = DisplayTitle;
	VerbMenuOptions = Options;
	SyncInputBlockers();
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
	SyncInputBlockers();
	RefreshHUD();
}

void UTCUIManagerSubsystem::HandleReactionPrompt(bool bOpened, FText MoverName, int32 ReactorCount)
{
	if (bOpened)
	{
		// 模态窗口开着时不抢焦点：玩家本来看不到棋盘，抢过来反而更乱；服务端到期会自动按"放过"结算
		if (GetTopModal() != ETCModalType::None)
		{
			return;
		}

		TArray<FTCAffordanceOption> Options;
		{
			FTCAffordanceOption Attack;
			Attack.VerbId = FName(TEXT("Reaction_Attack"));
			Attack.DisplayLabel = FText::FromString(TEXT("借机攻击"));
			Attack.bEnabled = true;
			Options.Add(Attack);

			FTCAffordanceOption Pass;
			Pass.VerbId = FName(TEXT("Reaction_Pass"));
			Pass.DisplayLabel = FText::FromString(TEXT("放过（保留反应点）"));
			Pass.bEnabled = true;
			Options.Add(Pass);
		}

		const FText Title = FText::FromString(FString::Printf(
			TEXT("%s 正脱离威胁范围 — 用反应点截击？"), *MoverName.ToString()));

		OpenVerbMenu(FTCEntityId(), Title, Options);
		return;
	}

	// 只关闭"借机提示"这个伪菜单（目标 Id 为空），不误关真正的物体交互菜单
	if (IsVerbMenuOpen() && GetVerbMenuTargetId().Id.IsNone())
	{
		CloseVerbMenu();
	}

	(void)ReactorCount;
}

void UTCUIManagerSubsystem::RequestShortRest()
{
	if (const UWorld* World = GetWorld())
	{
		if (const UTCProgressionSubsystem* Progression = World->GetSubsystem<UTCProgressionSubsystem>())
		{
			FText Reason;
			if (!Progression->CanShortRest(Reason))
			{
				PushToast(Reason, TCUIStyle::Palette::Danger, 2.4f);
				return;
			}
		}
	}

	OnShortRestRequested.Broadcast();
}

void UTCUIManagerSubsystem::RequestLongRest()
{
	if (const UWorld* World = GetWorld())
	{
		if (const UTCProgressionSubsystem* Progression = World->GetSubsystem<UTCProgressionSubsystem>())
		{
			FText Reason;
			if (!Progression->CanLongRest(Reason))
			{
				PushToast(Reason, TCUIStyle::Palette::Danger, 2.4f);
				return;
			}
		}
	}

	OnLongRestRequested.Broadcast();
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
	if (View.bIsActive)
	{
		// 可见选项序（跳过 SUDS 的隐式"继续"边）：热键 1..N 与卡片上印的序号严格一致
		TArray<const FTCDialogueChoiceVM*> VisibleChoices;
		for (const FTCDialogueChoiceVM& Choice : View.Choices)
		{
			if (!Choice.bIsImplicitContinue)
			{
				VisibleChoices.Add(&Choice);
			}
		}

		if (VisibleChoices.IsValidIndex(Index) && !VisibleChoices[Index]->bIsLocked)
		{
			OnDialogueChoiceSelected.Broadcast(VisibleChoices[Index]->ChoiceIndex);
		}
	}
}

void UTCUIManagerSubsystem::HandleCombatHotbarHotkey(int32 SlotIndex)
{
	if (bVerbMenuOpen || GetTopModal() != ETCModalType::None)
	{
		return;
	}

	const FTCCombatHUDView View = BuildCombatHUDView();
	if (View.HotbarActions.IsValidIndex(SlotIndex))
	{
		OnCombatActionSelected.Broadcast(View.HotbarActions[SlotIndex].AbilityId);
	}
}

void UTCUIManagerSubsystem::ToggleInventoryDrawer()
{
	ToggleModal(ETCModalType::Inventory);
}

void UTCUIManagerSubsystem::ToggleModal(ETCModalType Type)
{
	if (IsModalOpen(Type))
	{
		CloseModal(Type);
	}
	else
	{
		OpenModal(Type);
	}
}

void UTCUIManagerSubsystem::HandleEscapePressed()
{
	if (bVerbMenuOpen)
	{
		CloseVerbMenu();
		return;
	}

	const ETCModalType Top = GetTopModal();
	if (Top == ETCModalType::Dialogue)
	{
		// 对话中按 Esc = 主动离开对话（不是打开暂停菜单，也不能静默无响应）
		OnDialogueExitRequested.Broadcast();
		return;
	}

	// 全灭结算卡是"游戏结束"级阻塞：只能用读档 / 重开按钮离开，避免 Esc 误关后卡死在探索态
	if (Top == ETCModalType::Defeat)
	{
		return;
	}

	if (Top != ETCModalType::None)
	{
		CloseModal(Top);
		return;
	}

	OpenModal(ETCModalType::Pause);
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
	if (!bEnabled && !SelectedCombatAbilityId.IsNone())
	{
		SelectedCombatAbilityId = NAME_None;
		RefreshHUD();
	}
	else if (bEnabled && SelectedCombatAbilityId.IsNone())
	{
		const FTCCombatHUDView View = BuildCombatHUDView();
		const UTCCharacterRegistrySubsystem* Registry = GetWorld()
			? GetWorld()->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
		const UTCAbilitySystemComponent* ActiveASC = Registry
			? Registry->FindAbilitySystem(View.ActiveEntity) : nullptr;
		const bool bPreferRanged = ActiveASC
			&& ActiveASC->HasMatchingGameplayTag(TCTags::Combat::Ranged);
		SelectedCombatAbilityId = UTCCombatActionCatalog::GetDefaultAttackActionId(
			this, View.ActiveEntity, bPreferRanged);
		RefreshHUD();
	}
}

void UTCUIManagerSubsystem::SetSelectedCombatAbility(FName AbilityId)
{
	if (SelectedCombatAbilityId != AbilityId)
	{
		SelectedCombatAbilityId = AbilityId;
		RefreshHUD();
	}
}

void UTCUIManagerSubsystem::SetInspectedCharacterId(const FTCEntityId& EntityId)
{
	if (!(InspectedCharacterId == EntityId))
	{
		InspectedCharacterId = EntityId;
		RefreshHUD();
	}
}

FTCEntityId UTCUIManagerSubsystem::GetInspectedCharacterId() const
{
	if (InspectedCharacterId.IsValid())
	{
		return InspectedCharacterId;
	}

	const FTCCombatHUDView Combat = BuildCombatHUDView();
	if (Combat.ControlledEntity.IsValid())
	{
		return Combat.ControlledEntity;
	}
	return FTCEntityId(FName(TEXT("Party_Investigator")));
}

void UTCUIManagerSubsystem::SetInventoryCategoryFilter(int32 FilterIndex)
{
	if (InventoryCategoryFilter != FilterIndex)
	{
		InventoryCategoryFilter = FilterIndex;
		RefreshHUD();
	}
}

void UTCUIManagerSubsystem::SetSelectedInventoryItem(FName ItemId)
{
	if (SelectedInventoryItemId != ItemId)
	{
		SelectedInventoryItemId = ItemId;
		RefreshHUD();
	}
}

void UTCUIManagerSubsystem::SetCharacterSheetTab(int32 TabIndex)
{
	if (CharacterSheetTab != TabIndex)
	{
		CharacterSheetTab = TabIndex;
		RefreshHUD();
	}
}

void UTCUIManagerSubsystem::OpenLootModal(FName ContainerId, const FText& Title)
{
	ActiveLootContainerId = ContainerId;
	ActiveLootTitle = Title;
	CloseVerbMenu();
	OpenModal(ETCModalType::Loot);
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
	else
	{
		// 全屏功能面板互斥切换（背包 / 角色卡 / 日志 / 搜刮 / 暂停之间无缝切换）
		ModalStack.Reset();
	}

	// 每次打开都从头开始：不继承上一次留下的覆盖 / 删除确认态
	CancelSaveSlotConfirm();
	CloseVerbMenu();
	ModalStack.Add(Type);
	OnModalStackChanged.Broadcast(GetTopModal());
	SyncInputBlockers();
	RefreshHUD();
	return true;
}

void UTCUIManagerSubsystem::CloseModal(ETCModalType Type)
{
	ModalStack.Remove(Type);
	CancelSaveSlotConfirm();
	OnModalStackChanged.Broadcast(GetTopModal());
	SyncInputBlockers();
	RefreshHUD();
}

void UTCUIManagerSubsystem::CloseAllModals()
{
	ModalStack.Reset();
	CancelSaveSlotConfirm();
	OnModalStackChanged.Broadcast(ETCModalType::None);
	SyncInputBlockers();
	RefreshHUD();
}

TArray<FTCSaveSlotVM> UTCUIManagerSubsystem::BuildSaveSlotViews() const
{
	TArray<FTCSaveSlotVM> Views;
	Views.Reserve(UTCSaveSubsystem::ManualSlotCount + UTCSaveSubsystem::AutoSlotCount);

	auto AddSlot = [&Views](int32 SlotIndex, bool bIsAuto, const FTCSaveSlotInfo& Info, const FText& Label)
	{
		FTCSaveSlotVM VM;
		VM.SlotIndex = SlotIndex;
		VM.bIsAuto = bIsAuto;
		VM.bExists = Info.bExists;
		VM.Label = Label;
		VM.InfoText = Info.bExists
			? FText::FromString(FormatSaveSlotInfo(Info))
			: FText::FromString(TEXT("— 空 —"));
		Views.Add(VM);
	};

	for (int32 SlotIndex = 0; SlotIndex < UTCSaveSubsystem::ManualSlotCount; ++SlotIndex)
	{
		AddSlot(SlotIndex, false, UTCSaveSubsystem::GetManualSlotInfo(SlotIndex),
			FText::Format(NSLOCTEXT("TC", "ManualSlotLabel", "存档位 {0}"), FText::AsNumber(SlotIndex + 1)));
	}
	for (int32 AutoIndex = 1; AutoIndex <= UTCSaveSubsystem::AutoSlotCount; ++AutoIndex)
	{
		AddSlot(AutoIndex - 1, true, UTCSaveSubsystem::GetAutoSlotInfo(AutoIndex),
			FText::Format(NSLOCTEXT("TC", "AutoSlotLabel", "自动存档 {0}"), FText::AsNumber(AutoIndex)));
	}

	for (FTCSaveSlotVM& VM : Views)
	{
		VM.bConfirmSave = !VM.bIsAuto && VM.SlotIndex == PendingSaveConfirmSlot;
		VM.bConfirmDelete = !VM.bIsAuto && VM.SlotIndex == PendingDeleteConfirmSlot;
	}
	return Views;
}

void UTCUIManagerSubsystem::RequestSaveToSlot(int32 SlotIndex)
{
	if (SlotIndex < 0 || SlotIndex >= UTCSaveSubsystem::ManualSlotCount)
	{
		return;
	}

	// 同一时间只保留一个确认态
	PendingDeleteConfirmSlot = INDEX_NONE;
	if (SlotIndex != PendingSaveConfirmSlot && UTCSaveSubsystem::GetManualSlotInfo(SlotIndex).bExists)
	{
		PendingSaveConfirmSlot = SlotIndex;
		RefreshHUD();
		return;
	}

	PendingSaveConfirmSlot = INDEX_NONE;
	OnSaveSlotRequested.Broadcast(SlotIndex);
	RefreshHUD();
}

void UTCUIManagerSubsystem::RequestLoadSlot(int32 SlotIndex)
{
	if (SlotIndex < 0 || SlotIndex >= UTCSaveSubsystem::ManualSlotCount
		|| !UTCSaveSubsystem::GetManualSlotInfo(SlotIndex).bExists)
	{
		return;
	}

	CancelSaveSlotConfirm();
	OnLoadSlotRequested.Broadcast(SlotIndex);
	RefreshHUD();
}

void UTCUIManagerSubsystem::RequestLoadAutoSlot(int32 AutoSlotIndex)
{
	if (AutoSlotIndex < 1 || AutoSlotIndex > UTCSaveSubsystem::AutoSlotCount
		|| !UTCSaveSubsystem::GetAutoSlotInfo(AutoSlotIndex).bExists)
	{
		return;
	}

	CancelSaveSlotConfirm();
	OnLoadAutoSlotRequested.Broadcast(AutoSlotIndex);
	RefreshHUD();
}

void UTCUIManagerSubsystem::RequestDeleteSlot(int32 SlotIndex)
{
	if (SlotIndex < 0 || SlotIndex >= UTCSaveSubsystem::ManualSlotCount)
	{
		return;
	}

	PendingSaveConfirmSlot = INDEX_NONE;
	if (SlotIndex != PendingDeleteConfirmSlot)
	{
		PendingDeleteConfirmSlot = SlotIndex;
		RefreshHUD();
		return;
	}

	PendingDeleteConfirmSlot = INDEX_NONE;
	OnDeleteSlotRequested.Broadcast(SlotIndex);
	RefreshHUD();
}

void UTCUIManagerSubsystem::SyncInputBlockers()
{
	// UI 打开时禁止世界输入：L2 的 PlayerController 只读查询这个闸门，
	// 避免点击被面板遮挡的地块仍然生效（"穿透 UI"）。
	UTCInputGateSubsystem* Gate = UTCInputGateSubsystem::Get(this);
	if (!Gate)
	{
		return;
	}

	const bool bDialogueActive = GetDialogueView().bIsActive;
	Gate->SetBlocker(FName(TEXT("TC.UI.Modal")), GetTopModal() != ETCModalType::None);
	Gate->SetBlocker(FName(TEXT("TC.UI.VerbMenu")), bVerbMenuOpen);
	Gate->SetBlocker(FName(TEXT("TC.UI.Dialogue")), bDialogueActive);
}

bool UTCUIManagerSubsystem::HasBlockingModal() const
{
	const ETCModalType Top = GetTopModal();
	return Top != ETCModalType::None && Top != ETCModalType::Dialogue;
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
	SyncInputBlockers();
	RefreshHUD();
}

FTCCombatHUDView UTCUIManagerSubsystem::BuildCombatHUDView() const
{
	FTCCombatHUDView View;
	View.LastCombatOutcome = LastCombatOutcome;
	View.SelectedCombatAbilityId = SelectedCombatAbilityId;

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
					const UCharacterMovementComponent* MoveComp = Char->GetCharacterMovement();
					View.bIsCrouched = MoveComp && MoveComp->IsCrouching();
				}
			}
		}
	}

	const UTCTurnManagerSubsystem* TurnManager = World->GetSubsystem<UTCTurnManagerSubsystem>();
	const UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	const UTCProgressionSubsystem* Progression = World->GetSubsystem<UTCProgressionSubsystem>();
	const bool bInCombat = TurnManager && TurnManager->IsInCombat();

	if (Progression)
	{
		View.PartyLevel = Progression->GetLevel();
		View.PartyXPIntoLevel = Progression->GetXPIntoLevel();
		View.PartyXPToNextLevel = Progression->GetXPToNextLevel();
		View.ShortRestCharges = Progression->GetShortRestCharges();
		View.MaxShortRestCharges = UTCProgressionSubsystem::MaxShortRestCharges;
	}

	if (const UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
	{
		View.PartyGoldGP = Ledger->GetItemCount(FName(TEXT("Player_Inventory")), FName(TEXT("Item_Gold")));

		if (const FTCContainerRecord* Inv = Ledger->GetContainer(FName(TEXT("Player_Inventory"))))
		{
			for (const TPair<FName, int32>& Pair : Inv->Items)
			{
				if (Pair.Value > 0)
				{
					View.InventoryItems.Add(FString::Printf(TEXT("%s x%d"),
						*UTCItemCatalog::GetItemDisplayName(Pair.Key), Pair.Value));
				}
			}
		}

		const bool bCleared = Ledger->GetFact(FName(TEXT("VS_DockGate_Cleared"))) > 0;
		const bool bGateOpen = Ledger->GetFact(FName(TEXT("DockGate_Open"))) > 0;
		const bool bGuardPassed = Ledger->GetFact(FName(TEXT("DockGate_Passed"))) > 0;
		const bool bHasKey = Ledger->GetItemCount(FName(TEXT("Player_Inventory")), FName(TEXT("Key_DockGate"))) > 0;
		const bool bGuardCorpse = Ledger->HasCorpse(FTCEntityId(FName(TEXT("NPC_DockGuard_01"))));
		const bool bHasClue = Ledger->GetFact(FName(TEXT("Clue_DockLedger"))) > 0;

		if (bCleared)
		{
			View.ObjectiveTitle = TEXT("任务完成 · 已突破码头封锁");
			View.ObjectiveHint = TEXT("小队已穿过码头铁门；可继续自由探索码头");
		}
		else if (bGateOpen)
		{
			View.ObjectiveTitle = TEXT("铁门已开启");
			View.ObjectiveHint = TEXT("穿过东北角铁门后的闸口，离开码头");
		}
		else if (bInCombat)
		{
			View.ObjectiveTitle = TEXT("遭遇战 · 码头警岗");
			View.ObjectiveHint = TEXT("悬停敌人/地面可预览命中率与路径 · [1-9] 选用技能 · [Space] 结束回合");
		}
		else if (bGuardPassed)
		{
			View.ObjectiveTitle = TEXT("守卫已放行");
			View.ObjectiveHint = TEXT("前往东北角点击「码头铁门」开启并通行");
		}
		else if (bHasKey)
		{
			View.ObjectiveTitle = TEXT("持有「码头铁门钥匙」");
			View.ObjectiveHint = TEXT("前往东北角点击「码头铁门」开门通行");
		}
		else if (bGuardCorpse)
		{
			View.ObjectiveTitle = TEXT("守卫已倒下");
			View.ObjectiveHint = TEXT("点击倒地的守卫搜刮「码头铁门钥匙」");
		}
		else if (bHasClue)
		{
			View.ObjectiveTitle = TEXT("账本线索已入手");
			View.ObjectiveHint = TEXT("与守卫交谈说服放行（白检定已解锁），或 [C] 潜行 / 扒窃另辟蹊径");
		}
		else
		{
			View.ObjectiveTitle = TEXT("目标：突破码头门禁");
			View.ObjectiveHint = TEXT("点地寻路 · 点击守卫交谈/扒窃 · [C] 潜行 · [I] 背包 · [K] 角色属性");
		}
	}

	const FTCEntityId ActionOwnerId = (bInCombat && TurnManager) ? TurnManager->GetActiveEntityId() : View.ControlledEntity;
	if (ActionOwnerId.IsValid())
	{
		View.HotbarActions = UTCCombatActionCatalog::GetActionsForEntity(World, ActionOwnerId);
	}

	if (bInCombat && TurnManager)
	{
		View.bInCombat = true;
		View.Round = TurnManager->GetRoundNumber();
		View.ActiveEntity = TurnManager->GetActiveEntityId();
		View.ActivePlayerIndex = TurnManager->GetActivePlayerIndex();
		View.HoverPreview = TurnManager->GetCurrentHoverPreview();

		if (Registry)
		{
			if (const UTCAttributeSet* Attributes = Registry->FindAttributeSet(View.ActiveEntity))
			{
				View.MovementBudgetUnits = Attributes->GetMovementBudgetUnits();
				View.MaxMovementUnits = FMath::Max(1.f, Attributes->GetMaxMovementUnits());
				View.ActionPoints = Attributes->GetActionPoints();
				View.BonusActionPoints = Attributes->GetBonusActionPoints();
				View.ReactionPoints = Attributes->GetReactionPoints();
				View.SpellSlotLv1 = FMath::RoundToInt(Attributes->GetSpellSlot_Lv1());
				View.MaxSpellSlotLv1 = FMath::RoundToInt(Attributes->GetMaxSpellSlot_Lv1());
			}
			if (const UTCAbilitySystemComponent* ActiveASC = Registry->FindAbilitySystem(View.ActiveEntity))
			{
				View.bActiveConcentrating = ActiveASC->HasMatchingGameplayTag(TCTags::State::Concentration);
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
			const UTCAbilitySystemComponent* ASC = Registry->FindAbilitySystem(Id);
			if (!CharActor || !Combatant || !Attrs)
			{
				continue;
			}

			const FTCCharacterProfile Profile = UTCItemCatalog::GetCharacterProfile(Id);
			const ACharacter* UEChar = Cast<ACharacter>(CharActor);
			const bool bCrouched = UEChar && UEChar->GetCharacterMovement() && UEChar->GetCharacterMovement()->IsCrouching();

			FTCCombatUnitHUDInfo Info;
			Info.EntityId = Id;
			Info.PlayerIndex = Combatant->GetAssignedPlayerIndex();
			Info.DisplayName = Profile.DisplayName;
			Info.ClassName = Profile.ClassName;
			Info.Level = Progression ? Progression->GetLevelForEntity(Id) : 1;
			if (Progression && Combatant->GetAssignedPlayerIndex() >= 0)
			{
				Info.XPIntoLevel = Progression->GetXPIntoLevel();
				Info.XPToNextLevel = Progression->GetXPToNextLevel();
			}
			Info.Health = Attrs->GetHealth();
			Info.MaxHealth = Attrs->GetMaxHealth();
			Info.TempHealth = Attrs->GetTempHealth();
			Info.ArmorClass = FMath::RoundToInt(Attrs->GetArmorClass());
			Info.ActionPoints = Attrs->GetActionPoints();
			Info.BonusActionPoints = Attrs->GetBonusActionPoints();
			Info.ReactionPoints = Attrs->GetReactionPoints();
			Info.SpellSlotLv1 = FMath::RoundToInt(Attrs->GetSpellSlot_Lv1());
			Info.MaxSpellSlotLv1 = FMath::RoundToInt(Attrs->GetMaxSpellSlot_Lv1());
			Info.bAlive = Combatant->IsCombatAlive();
			Info.bDowned = Combatant->IsDowned();
			Info.bIsActiveTurn = bInCombat && (Id == View.ActiveEntity);
			Info.bIsCrouched = bCrouched;
			Info.bIsConcentrating = ASC && ASC->HasMatchingGameplayTag(TCTags::State::Concentration);
			Info.ActiveConditions = GatherConditionNames(ASC, bCrouched);
			View.Units.Add(Info);
		}
	}

	return View;
}

FTCInventoryEntryVM UTCUIManagerSubsystem::MakeItemVM(FName ItemId, int32 Count) const
{
	FTCInventoryEntryVM VM;
	VM.ItemId = ItemId;
	VM.Count = Count;

	if (const FTCItemDef* Def = UTCItemCatalog::FindItem(ItemId))
	{
		VM.DisplayName = Def->DisplayName;
		VM.Description = Def->Description;
		VM.IconBadge = Def->IconBadge;
		VM.Category = Def->Category;
		VM.EquipSlot = Def->EquipSlot;
		VM.WeightLb = Def->WeightLb;
		VM.ValueGP = Def->ValueGP;
		VM.bConsumable = Def->bConsumable;

		if (Def->Category == ETCItemCategory::Weapon)
		{
			VM.StatsSummary = FString::Printf(TEXT("伤害 %dd%d · 射程 %d 格%s"),
				Def->WeaponDice.Count, Def->WeaponDice.Sides, Def->RangeCells,
				Def->bFinesse ? TEXT(" · 灵巧") : TEXT(""));
		}
		else if (Def->Category == ETCItemCategory::Armor)
		{
			if (Def->ArmorBaseAC > 0)
			{
				VM.StatsSummary = (Def->MaxDexCap >= 0)
					? FString::Printf(TEXT("AC %d + 敏(上限+%d)"), Def->ArmorBaseAC, Def->MaxDexCap)
					: FString::Printf(TEXT("AC %d + 敏"), Def->ArmorBaseAC);
			}
			else
			{
				VM.StatsSummary = FString::Printf(TEXT("AC +%d"), Def->ACBonus);
			}
		}
		else if (Def->bConsumable)
		{
			VM.StatsSummary = Def->HealDice.Sides > 0
				? FString::Printf(TEXT("恢复 %dd%d+%d 生命"), Def->HealDice.Count, Def->HealDice.Sides, Def->HealDice.FlatBonus)
				: TEXT("可投掷 AoE 道具");
		}
		else
		{
			VM.StatsSummary = TCUIStyle::FormatItemCategoryName(Def->Category);
		}
	}
	else
	{
		VM.DisplayName = ItemId.ToString();
		VM.IconBadge = TEXT("物");
		VM.Description = TEXT("战利品或线索物品。");
		VM.StatsSummary = TEXT("杂项");
	}
	return VM;
}

FTCInventoryPanelView UTCUIManagerSubsystem::BuildInventoryView() const
{
	FTCInventoryPanelView View;
	View.ActiveCharacterId = GetInspectedCharacterId();

	const UWorld* World = GetWorld();
	if (!World)
	{
		return View;
	}

	const UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	const UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>();

	if (Registry)
	{
		for (const FTCEntityId& Id : Registry->GetAllEntityIds())
		{
			if (const AActor* Actor = Registry->FindCharacter(Id))
			{
				if (const ITCCombatant* C = Cast<ITCCombatant>(Actor); C && C->GetAssignedPlayerIndex() >= 0)
				{
					View.PartyMembers.Add(Id);
				}
			}
		}
	}
	if (View.PartyMembers.Num() > 0 && !View.PartyMembers.Contains(View.ActiveCharacterId))
	{
		View.ActiveCharacterId = View.PartyMembers[0];
	}

	const FTCCharacterProfile Profile = UTCItemCatalog::GetCharacterProfile(View.ActiveCharacterId);
	View.CharacterName = Profile.DisplayName;
	View.ClassName = Profile.ClassName;

	if (Registry)
	{
		if (const UTCAttributeSet* Attrs = Registry->FindAttributeSet(View.ActiveCharacterId))
		{
			View.Health = Attrs->GetHealth();
			View.MaxHealth = Attrs->GetMaxHealth();
			View.ArmorClass = FMath::RoundToInt(Attrs->GetArmorClass());
			View.MaxWeightLb = FMath::Max(60.f, Attrs->GetStrength() * 15.f);
		}
	}

	FTCDiceExpr WpnDice;
	int32 Range = 1;
	bool bFin = false;
	bool bRng = false;
	FString WpnName;
	UTCItemCatalog::ResolveWeaponProfile(World, View.ActiveCharacterId, false, WpnDice, Range, bFin, bRng, WpnName);
	View.WeaponSummary = FString::Printf(TEXT("%s (%dd%d · %d格)"), *WpnName, WpnDice.Count, WpnDice.Sides, Range);

	if (Ledger)
	{
		View.GoldGP = Ledger->GetItemCount(FName(TEXT("Player_Inventory")), FName(TEXT("Item_Gold")));
		View.EquippedMainHand = Ledger->GetEquippedItem(View.ActiveCharacterId, ETCEquipSlot::MainHand);
		View.EquippedOffHand = Ledger->GetEquippedItem(View.ActiveCharacterId, ETCEquipSlot::OffHand);
		View.EquippedArmor = Ledger->GetEquippedItem(View.ActiveCharacterId, ETCEquipSlot::Armor);
		View.EquippedAccessory = Ledger->GetEquippedItem(View.ActiveCharacterId, ETCEquipSlot::Accessory);

		if (const FTCContainerRecord* Bag = Ledger->GetContainer(FName(TEXT("Player_Inventory"))))
		{
			for (const TPair<FName, int32>& Pair : Bag->Items)
			{
				if (Pair.Value <= 0)
				{
					continue;
				}
				FTCInventoryEntryVM Entry = MakeItemVM(Pair.Key, Pair.Value);
				View.CurrentWeightLb += Entry.WeightLb * static_cast<float>(Pair.Value);
				++View.TotalItemCount;
				Entry.bEquipped = (Pair.Key == View.EquippedMainHand
					|| Pair.Key == View.EquippedOffHand
					|| Pair.Key == View.EquippedArmor
					|| Pair.Key == View.EquippedAccessory);

				// 分类过滤：0=全部, 1=武器与防具, 2=消耗品, 3=任务与工具
				bool bMatch = (InventoryCategoryFilter == 0);
				if (InventoryCategoryFilter == 1)
				{
					bMatch = (Entry.Category == ETCItemCategory::Weapon || Entry.Category == ETCItemCategory::Armor);
				}
				else if (InventoryCategoryFilter == 2)
				{
					bMatch = (Entry.Category == ETCItemCategory::Consumable);
				}
				else if (InventoryCategoryFilter == 3)
				{
					bMatch = (Entry.Category == ETCItemCategory::Quest || Entry.Category == ETCItemCategory::Tool || Entry.Category == ETCItemCategory::Currency);
				}

				if (bMatch)
				{
					View.Items.Add(Entry);
				}
			}
		}
	}

	View.Items.Sort([](const FTCInventoryEntryVM& A, const FTCInventoryEntryVM& B)
	{
		if (A.Category != B.Category)
		{
			return static_cast<uint8>(A.Category) < static_cast<uint8>(B.Category);
		}
		return A.DisplayName < B.DisplayName;
	});

	if (!SelectedInventoryItemId.IsNone())
	{
		for (const FTCInventoryEntryVM& Item : View.Items)
		{
			if (Item.ItemId == SelectedInventoryItemId)
			{
				View.SelectedItem = Item;
				View.bHasSelectedItem = true;
				break;
			}
		}
		// 也可能选中了身上已装备的物品
		if (!View.bHasSelectedItem)
		{
			if (SelectedInventoryItemId == View.EquippedMainHand
				|| SelectedInventoryItemId == View.EquippedOffHand
				|| SelectedInventoryItemId == View.EquippedArmor
				|| SelectedInventoryItemId == View.EquippedAccessory)
			{
				View.SelectedItem = MakeItemVM(SelectedInventoryItemId, 1);
				View.SelectedItem.bEquipped = true;
				View.bHasSelectedItem = true;
			}
		}
	}
	if (!View.bHasSelectedItem && View.Items.Num() > 0)
	{
		View.SelectedItem = View.Items[0];
		View.bHasSelectedItem = true;
	}

	return View;
}

FTCCharacterSheetView UTCUIManagerSubsystem::BuildCharacterSheetView() const
{
	FTCCharacterSheetView View;
	View.EntityId = GetInspectedCharacterId();

	const UWorld* World = GetWorld();
	if (!World)
	{
		return View;
	}

	const UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	if (Registry)
	{
		for (const FTCEntityId& Id : Registry->GetAllEntityIds())
		{
			if (const AActor* Actor = Registry->FindCharacter(Id))
			{
				if (const ITCCombatant* C = Cast<ITCCombatant>(Actor); C && C->GetAssignedPlayerIndex() >= 0)
				{
					View.PartyMembers.Add(Id);
				}
			}
		}
	}
	if (View.PartyMembers.Num() > 0 && !View.PartyMembers.Contains(View.EntityId))
	{
		View.EntityId = View.PartyMembers[0];
	}

	const FTCCharacterProfile Profile = UTCItemCatalog::GetCharacterProfile(View.EntityId);
	View.DisplayName = Profile.DisplayName;
	View.ClassName = Profile.ClassName;
	if (const UTCProgressionSubsystem* Progression = World->GetSubsystem<UTCProgressionSubsystem>())
	{
		View.Level = Progression->GetLevelForEntity(View.EntityId);
		View.XPIntoLevel = Progression->GetXPIntoLevel();
		View.XPToNextLevel = Progression->GetXPToNextLevel();
		View.TotalXP = Progression->GetTotalXP();
	}
	else
	{
		View.Level = Profile.Level;
	}
	View.BackgroundName = Profile.BackgroundName;
	View.Summary = Profile.Summary;
	View.KnownActions = UTCCombatActionCatalog::GetActionsForEntity(World, View.EntityId);

	const UTCAttributeSet* Attrs = Registry ? Registry->FindAttributeSet(View.EntityId) : nullptr;
	const UTCAbilitySystemComponent* ASC = Registry ? Registry->FindAbilitySystem(View.EntityId) : nullptr;

	if (Attrs)
	{
		View.Strength = FMath::RoundToInt(Attrs->GetStrength());
		View.Dexterity = FMath::RoundToInt(Attrs->GetDexterity());
		View.Constitution = FMath::RoundToInt(Attrs->GetConstitution());
		View.Intelligence = FMath::RoundToInt(Attrs->GetIntelligence());
		View.Wisdom = FMath::RoundToInt(Attrs->GetWisdom());
		View.Charisma = FMath::RoundToInt(Attrs->GetCharisma());

		View.Health = Attrs->GetHealth();
		View.MaxHealth = Attrs->GetMaxHealth();
		View.TempHealth = Attrs->GetTempHealth();
		View.ProficiencyBonus = FMath::RoundToInt(Attrs->GetProficiencyBonus());
		View.InitiativeBonus = UTCDnDRuleLibrary::GetAbilityModifier(View.Dexterity) + FMath::RoundToInt(Attrs->GetInitiativeBonus());
		View.SpeedFt = FMath::RoundToInt(Attrs->GetMaxMovementUnits() * 0.5f);
		View.SpellSlotLv1 = FMath::RoundToInt(Attrs->GetSpellSlot_Lv1());
		View.MaxSpellSlotLv1 = FMath::RoundToInt(Attrs->GetMaxSpellSlot_Lv1());

		const int32 DexMod = UTCDnDRuleLibrary::GetAbilityModifier(View.Dexterity);
		View.ArmorClass = UTCItemCatalog::ComputeArmorClassWithEquipment(
			World, View.EntityId, DexMod, INDEX_NONE, ETCCoverLevel::None, &View.ACBreakdown);
	}

	FTCDiceExpr WpnDice;
	int32 Range = 1;
	bool bFin = false;
	bool bRng = false;
	FString WpnName;
	UTCItemCatalog::ResolveWeaponProfile(World, View.EntityId, false, WpnDice, Range, bFin, bRng, WpnName);
	View.WeaponSummary = FString::Printf(TEXT("%s (%dd%d · 射程 %d 格)"), *WpnName, WpnDice.Count, WpnDice.Sides, Range);

	if (ASC)
	{
		for (const FTCRegisteredTurnEffect& Eff : ASC->GetTurnEffects())
		{
			FTCActiveEffectVM EffVM;
			EffVM.StatusId = Eff.Spec.StatusId;
			EffVM.DisplayName = FormatConditionStatusId(Eff.Spec.StatusId);
			EffVM.RemainingRounds = Eff.Spec.RemainingRounds;
			EffVM.bIsConcentration = Eff.Spec.bIsConcentration;
			View.ActiveEffects.Add(EffVM);
		}
	}

	// 读取 DT_Skills 填充全部 18 项 D&D 5e 技能（含极乐迪斯科风格内心声音名与色彩）
	static const TArray<FGameplayTag> AllSkillTags = {
		TCTags::Skill::Athletics, TCTags::Skill::Acrobatics, TCTags::Skill::SleightOfHand, TCTags::Skill::Stealth,
		TCTags::Skill::Arcana, TCTags::Skill::History, TCTags::Skill::Investigation, TCTags::Skill::Nature, TCTags::Skill::Religion,
		TCTags::Skill::AnimalHandling, TCTags::Skill::Insight, TCTags::Skill::Medicine, TCTags::Skill::Perception, TCTags::Skill::Survival,
		TCTags::Skill::Deception, TCTags::Skill::Intimidation, TCTags::Skill::Performance, TCTags::Skill::Persuasion
	};

	const UDataTable* SkillTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DT_Skills.DT_Skills"));
	for (const FGameplayTag& SkillTag : AllSkillTags)
	{
		FString RowKey = SkillTag.GetTagName().ToString();
		RowKey.RemoveFromStart(TEXT("Skill."));

		FTCSkillEntryVM SkillVM;
		SkillVM.SkillId = FName(*RowKey);
		SkillVM.DisplayName = TCUIStyle::FormatSkillName(SkillTag.GetTagName().ToString());
		SkillVM.AbilityAbbrev = AbilityTagToAbbrev(UTCDnDRuleLibrary::GetAbilityTagForSkill(SkillTag));
		SkillVM.bProficient = ASC && ASC->IsProficient(SkillTag);
		SkillVM.Modifier = UTCRuleResolver::GetSkillModifierFromASC(ASC, SkillTag, nullptr);
		SkillVM.PassiveScore = 10 + SkillVM.Modifier;

		if (SkillTable)
		{
			if (const FTCDTSkillRow* Row = SkillTable->FindRow<FTCDTSkillRow>(SkillVM.SkillId, TEXT("CharSheet"), false))
			{
				if (!Row->DisplayName.IsEmpty())
				{
					SkillVM.DisplayName = Row->DisplayName.ToString();
				}
				SkillVM.InnerVoiceName = Row->InnerVoiceName.ToString();
				SkillVM.PersonalityColor = Row->SkillPersonalityColor;
			}
		}

		View.Skills.Add(SkillVM);
	}

	return View;
}

FTCJournalPanelView UTCUIManagerSubsystem::BuildJournalView() const
{
	FTCJournalPanelView View;
	const FTCCombatHUDView Combat = BuildCombatHUDView();
	View.CurrentObjectiveTitle = Combat.ObjectiveTitle;
	View.CurrentObjectiveHint = Combat.ObjectiveHint;

	const UWorld* World = GetWorld();
	const UTCWorldLedgerSubsystem* Ledger = World ? World->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr;
	if (!Ledger)
	{
		return View;
	}

	const bool bHasClue = Ledger->GetFact(FName(TEXT("Clue_DockLedger"))) > 0;
	const bool bSideDoor = Ledger->GetFact(FName(TEXT("DockSideDoor_Open"))) > 0;
	const bool bGatePassed = Ledger->GetFact(FName(TEXT("DockGate_Passed"))) > 0;
	const bool bHasKey = Ledger->GetItemCount(FName(TEXT("Player_Inventory")), FName(TEXT("Key_DockGate"))) > 0;

	// 任务条目来自任务子系统（阶段机 + 入档），这里只负责排版
	if (UTCQuestSubsystem* QuestSubsystem = World->GetSubsystem<UTCQuestSubsystem>())
	{
		// 打开日志时按账本事实对一次账：事实变化本身不发事件，别让任务进度落后于玩家实际做到的事
		QuestSubsystem->ReconcileWithLedger();

		TArray<FTCQuestState> QuestStates;
		QuestSubsystem->GetQuestStates(QuestStates);
		for (const FTCQuestState& QuestState : QuestStates)
		{
			FTCJournalFactVM QuestEntry;
			QuestEntry.Title = FString::Printf(TEXT("%s：%s"),
				QuestState.bIsMainQuest ? TEXT("主线") : TEXT("支线"), *QuestState.Title.ToString());
			QuestEntry.Detail = QuestState.Description.ToString();
			QuestEntry.bCompleted = QuestState.bCompleted;
			View.Quests.Add(QuestEntry);
		}
	}

	if (bHasClue)
	{
		View.Clues.Add({ TEXT("夜班账房凭证"), TEXT("盖有港务核销印章，可证明夜班账房仍在结算，说服守卫放行。"), true });
	}
	if (bSideDoor)
	{
		View.Clues.Add({ TEXT("码头侧门已开启"), TEXT("西北侧的木门已被撬开，门后堆着守卫换班用的杂物。"), true });
	}
	if (bGatePassed)
	{
		View.Clues.Add({ TEXT("哨卡口头放行"), TEXT("守卫队长已被你的交涉或威吓折服——可直接开启码头铁门，无需钥匙。"), true });
	}
	if (bHasKey)
	{
		View.Clues.Add({ TEXT("持有「码头铁门钥匙」"), TEXT("可直接前往东北角开启「码头铁门」。"), true });
	}
	if (View.Clues.Num() == 0)
	{
		View.Clues.Add({ TEXT("尚未发现关键物证"), TEXT("探索码头、检视补给箱或与 NPC 对话以积累线索。"), false });
	}

	const TArray<FTCEntityId> NPCs = {
		FTCEntityId(FName(TEXT("NPC_DockGuard_01"))),
		FTCEntityId(FName(TEXT("NPC_DockGuard_02")))
	};
	for (const FTCEntityId& NpcId : NPCs)
	{
		const ETCAlertLevel Alert = Ledger->GetNPCAlertLevel(NpcId);
		const bool bDead = Ledger->HasCorpse(NpcId);
		FString StateText = TEXT("平静（可交谈）");
		if (bDead)
		{
			StateText = TEXT("已阵亡（可搜刮尸体）");
		}
		else if (Alert == ETCAlertLevel::Suspicious)
		{
			StateText = TEXT("可疑（警惕提升，交涉 DC 提高）");
		}
		else if (Alert == ETCAlertLevel::Hostile)
		{
			StateText = TEXT("敌对（进入战斗即刻交火）");
		}
		View.NPCRelations.Add({ TCUIStyle::FormatEntityDisplayName(NpcId), StateText, false });
	}

	return View;
}

FTCLootPanelView UTCUIManagerSubsystem::BuildLootView() const
{
	FTCLootPanelView View;
	View.ContainerId = ActiveLootContainerId;
	View.Title = ActiveLootTitle;

	const UWorld* World = GetWorld();
	const UTCWorldLedgerSubsystem* Ledger = World ? World->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr;
	if (Ledger && !ActiveLootContainerId.IsNone())
	{
		if (const FTCContainerRecord* Record = Ledger->GetContainer(ActiveLootContainerId))
		{
			for (const TPair<FName, int32>& Pair : Record->Items)
			{
				if (Pair.Value > 0)
				{
					View.Items.Add(MakeItemVM(Pair.Key, Pair.Value));
				}
			}
		}
	}

	return View;
}

FString UTCUIManagerSubsystem::FormatStatusShortName(FName StatusId)
{
	return UTCCombatActionCatalog::GetStatusDisplayName(StatusId).ToString();
}

bool UTCUIManagerSubsystem::OpenUnitInspect(const FTCEntityId& TargetId)
{
	if (!TargetId.IsValid())
	{
		return false;
	}

	UnitInspectView = BuildUnitInspectView(TargetId);
	return OpenModal(ETCModalType::UnitInspect);
}

bool UTCUIManagerSubsystem::OpenCharacterCreation()
{
	return OpenModal(ETCModalType::CharacterCreation);
}

void UTCUIManagerSubsystem::ConfirmCharacterCreation(const FTCCharacterCard& Card)
{
	// 先广播（GameMode 会应用角色卡并补初始化），再关面板——关面板会触发 HUD 重建，
	// 顺序反过来会先按旧动作集刷一次技能栏，画面停在"还是战士"的状态。
	OnCharacterCreationConfirmed.Broadcast(Card);
	CloseModal(ETCModalType::CharacterCreation);
}

void UTCUIManagerSubsystem::SkipCharacterCreation()
{
	OnCharacterCreationSkipped.Broadcast();
	CloseModal(ETCModalType::CharacterCreation);
}

bool UTCUIManagerSubsystem::OpenLevelComplete(FName ExitId)
{
	FTCLevelCompleteView View;
	View.ExitId = ExitId;
	View.Title = TEXT("码头警岗 · 已通过");
	View.Subtitle = TEXT("赤巴港夜班码头——税关封锁被突破，小队从铁门后的闸口离开。");

	const UWorld* World = GetWorld();
	const UTCWorldLedgerSubsystem* Ledger = World ? World->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr;
	if (Ledger)
	{
		const bool bGuardPassed = Ledger->GetFact(FName(TEXT("DockGate_Passed"))) > 0;
		const bool bGuardCorpse = Ledger->HasCorpse(FTCEntityId(FName(TEXT("NPC_DockGuard_01"))));
		const bool bCrossbowCorpse = Ledger->HasCorpse(FTCEntityId(FName(TEXT("NPC_DockGuard_02"))));
		const bool bHasKey = Ledger->GetItemCount(FName(TEXT("Player_Inventory")), FName(TEXT("Key_DockGate"))) > 0;
		const bool bHasClue = Ledger->GetFact(FName(TEXT("Clue_DockLedger"))) > 0;
		const bool bSideDoor = Ledger->GetFact(FName(TEXT("DockSideDoor_Open"))) > 0;

		// 主路线：按实际发生的关键事实归纳（社交 > 战斗 > 潜行巧手）
		if (bGuardPassed)
		{
			View.RouteLine = TEXT("社交路线：说服 / 威吓守卫队长，获得口头放行后直接通行");
		}
		else if (bGuardCorpse)
		{
			View.RouteLine = TEXT("战斗路线：击败守卫队长，从尸体上取得铁门钥匙");
		}
		else if (bHasKey)
		{
			View.RouteLine = TEXT("潜行巧手路线：未经交战取得铁门钥匙（扒窃或搜刮）");
		}
		else
		{
			View.RouteLine = TEXT("其他路线：铁门已开，小队通过");
		}

		if (bHasClue)
		{
			View.BranchLines.Add(TEXT("找到了「夜班账房凭证」，白色游说检定解锁"));
		}
		if (bSideDoor)
		{
			View.BranchLines.Add(TEXT("撬开了西北侧的码头侧门"));
		}
		if (bCrossbowCorpse)
		{
			View.BranchLines.Add(TEXT("高台弩手一并被解决"));
		}

		int32 AliveCount = 0;
		if (const UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>())
		{
			for (const FTCEntityId& MemberId : Registry->GetAllEntityIds())
			{
				if (const ITCCombatant* Combatant = Cast<ITCCombatant>(Registry->FindCharacter(MemberId)))
				{
					if (Combatant->GetAssignedPlayerIndex() >= 0 && Combatant->IsCombatAlive())
					{
						++AliveCount;
					}
				}
			}
		}
		View.StatLines.Add(FString::Printf(TEXT("小队存活：%d / 2"), AliveCount));
		View.StatLines.Add(FString::Printf(TEXT("持有金币：%d GP"), Ledger->GetItemCount(FName(TEXT("Player_Inventory")), FName(TEXT("Item_Gold")))));
		View.StatLines.Add(FString::Printf(TEXT("铁门钥匙：%s"), bHasKey ? TEXT("已持有") : TEXT("未持有")));
	}

	View.FooterHint = TEXT("[Esc] 继续探索（通关进度已自动存档）");
	LevelCompleteView = View;
	return OpenModal(ETCModalType::LevelComplete);
}

bool UTCUIManagerSubsystem::MaybeOpenDefeat()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	// 已有失败卡就不再重复打开（同一次战斗可能多次触发结束判定）
	if (IsModalOpen(ETCModalType::Defeat))
	{
		return true;
	}

	const UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	if (!Registry)
	{
		return false;
	}

	int32 TrackedParty = 0;
	int32 AliveParty = 0;
	for (const FTCEntityId& Id : Registry->GetAllEntityIds())
	{
		if (const ITCCombatant* Combatant = Cast<ITCCombatant>(Registry->FindCharacter(Id)))
		{
			if (Combatant->GetAssignedPlayerIndex() >= 0)
			{
				++TrackedParty;
				if (Combatant->IsCombatAlive())
				{
					++AliveParty;
				}
			}
		}
	}

	// 只有确实有小队成员且全部失去战斗力时才判定为败北，避免把中止的战斗误判
	if (TrackedParty <= 0 || AliveParty > 0)
	{
		return false;
	}

	return OpenDefeat();
}

bool UTCUIManagerSubsystem::OpenDefeat()
{
	FTCDefeatView View;
	View.Title = TEXT("小队全灭");
	View.Subtitle = TEXT("赤巴港夜班码头——最后一盏提灯熄灭，码头重归守卫之手。");
	View.ReasonLine = TEXT("全员失去战斗力，无法再战。读取最近的存档重整旗鼓，或重新开始这一关。");

	const UWorld* World = GetWorld();
	const UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	const UTCWorldLedgerSubsystem* Ledger = World ? World->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr;
	const UTCProgressionSubsystem* Progression = World ? World->GetSubsystem<UTCProgressionSubsystem>() : nullptr;

	int32 TotalParty = 0;
	int32 DeadParty = 0;
	if (Registry)
	{
		for (const FTCEntityId& Id : Registry->GetAllEntityIds())
		{
			if (const ITCCombatant* Combatant = Cast<ITCCombatant>(Registry->FindCharacter(Id)))
			{
				if (Combatant->GetAssignedPlayerIndex() >= 0)
				{
					++TotalParty;
					if (!Combatant->IsCombatAlive())
					{
						++DeadParty;
					}
				}
			}
		}
	}

	View.StatLines.Add(FString::Printf(TEXT("阵亡队员：%d / %d"), DeadParty, FMath::Max(TotalParty, 1)));
	if (Progression)
	{
		View.StatLines.Add(FString::Printf(TEXT("小队等级：Lv.%d（XP %d / %d）"),
			Progression->GetLevel(), Progression->GetXPIntoLevel(), Progression->GetXPToNextLevel()));
	}
	if (Ledger)
	{
		View.StatLines.Add(FString::Printf(TEXT("持有金币：%d GP"),
			Ledger->GetItemCount(FName(TEXT("Player_Inventory")), FName(TEXT("Item_Gold")))));
	}

	// 最近一次自动存档：时间戳最新者为"最近"
	int32 BestSlot = 0;
	FString BestStamp;
	for (int32 AutoIndex = 1; AutoIndex <= UTCSaveSubsystem::AutoSlotCount; ++AutoIndex)
	{
		const FTCSaveSlotInfo Info = UTCSaveSubsystem::GetAutoSlotInfo(AutoIndex);
		if (Info.bExists && (BestSlot == 0 || Info.Timestamp > BestStamp))
		{
			BestSlot = AutoIndex;
			BestStamp = Info.Timestamp;
		}
	}
	View.LatestAutoSlot = BestSlot;
	if (BestSlot > 0)
	{
		View.LatestAutoSummary = FString::Printf(TEXT("自动存档 %d · %s"), BestSlot,
			*FormatSaveSlotInfo(UTCSaveSubsystem::GetAutoSlotInfo(BestSlot)));
		View.StatLines.Add(FString::Printf(TEXT("最近自动存档：%s"), *View.LatestAutoSummary));
	}
	else
	{
		View.StatLines.Add(TEXT("最近自动存档：无（尚无自动存档）"));
	}

	View.FooterHint = TEXT("读取最近自动存档会回到上一处安全检查点；重新开始本关将重置本关进度。");
	DefeatView = View;
	return OpenModal(ETCModalType::Defeat);
}

FTCUnitInspectView UTCUIManagerSubsystem::BuildUnitInspectView(const FTCEntityId& TargetId) const
{
	FTCUnitInspectView View;
	View.EntityId = TargetId;

	UWorld* World = GetWorld();
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	UTCWorldLedgerSubsystem* Ledger = World ? World->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr;

	const FTCCharacterProfile Profile = UTCItemCatalog::GetCharacterProfile(TargetId);
	View.DisplayName = Profile.DisplayName;
	View.ClassName = Profile.ClassName;
	View.Summary = Profile.Summary;

	const AActor* Actor = Registry ? Registry->FindCharacter(TargetId) : nullptr;
	const ITCCombatant* Combatant = Cast<ITCCombatant>(Actor);

	if (Combatant)
	{
		View.bAlive = Combatant->IsCombatAlive();
		const FGameplayTag Faction = Combatant->GetFactionTag();
		View.bHostile = (Faction == TCTags::Faction::Guard) || (Faction == TCTags::Faction::Hostile);
		View.FactionLabel = View.bHostile ? TEXT("敌对") : (Faction == TCTags::Faction::Player ? TEXT("友方") : TEXT("中立"));
	}

	if (const UTCAttributeSet* Attrs = Registry ? Registry->FindAttributeSet(TargetId) : nullptr)
	{
		View.Health = Attrs->GetHealth();
		View.MaxHealth = Attrs->GetMaxHealth();
		View.TempHealth = Attrs->GetTempHealth();
		View.ArmorClass = FMath::RoundToInt(Attrs->GetArmorClass());

		const int32 Str = FMath::RoundToInt(Attrs->GetStrength());
		const int32 Dex = FMath::RoundToInt(Attrs->GetDexterity());
		const int32 Con = FMath::RoundToInt(Attrs->GetConstitution());
		const int32 Int = FMath::RoundToInt(Attrs->GetIntelligence());
		const int32 Wis = FMath::RoundToInt(Attrs->GetWisdom());
		const int32 Cha = FMath::RoundToInt(Attrs->GetCharisma());
		auto Mod = [](int32 Value) { return FMath::FloorToInt((Value - 10) / 2.f); };
		View.AbilityLines.Add(FString::Printf(TEXT("力量 %d (%+d)"), Str, Mod(Str)));
		View.AbilityLines.Add(FString::Printf(TEXT("敏捷 %d (%+d)"), Dex, Mod(Dex)));
		View.AbilityLines.Add(FString::Printf(TEXT("体质 %d (%+d)"), Con, Mod(Con)));
		View.AbilityLines.Add(FString::Printf(TEXT("智力 %d (%+d)"), Int, Mod(Int)));
		View.AbilityLines.Add(FString::Printf(TEXT("感知 %d (%+d)"), Wis, Mod(Wis)));
		View.AbilityLines.Add(FString::Printf(TEXT("魅力 %d (%+d)"), Cha, Mod(Cha)));
	}

	// 状态效果：回合 GE 登记表 + 关键标签（含剩余轮数），与小队卡片同源
	if (const UTCAbilitySystemComponent* ASC = Registry ? Registry->FindAbilitySystem(TargetId) : nullptr)
	{
		for (const FTCRegisteredTurnEffect& Registered : ASC->GetTurnEffects())
		{
			View.StatusLines.Add(FString::Printf(TEXT("%s · 剩余 %d 轮"),
				*FormatStatusShortName(Registered.Spec.StatusId), Registered.Spec.RemainingRounds));
		}

		auto AddTagStatus = [&View, ASC](const FGameplayTag& Tag, const TCHAR* Label)
		{
			if (!ASC->HasMatchingGameplayTag(Tag))
			{
				return;
			}
			const FString Line(Label);
			if (!View.StatusLines.ContainsByPredicate([&Line](const FString& Existing) { return Existing.StartsWith(Line); }))
			{
				View.StatusLines.Add(Line);
			}
		};
		AddTagStatus(TCTags::State::Concentration, TEXT("专注 · 受伤需体质豁免"));
		AddTagStatus(TCTags::State::Prone, TEXT("倒地 · 近战受击有优势"));
		AddTagStatus(TCTags::State::Bless, TEXT("祝福 · 攻击 +1d4"));
		AddTagStatus(TCTags::State::Burning, TEXT("燃烧 · 回合开始 1d4 火焰"));
		AddTagStatus(TCTags::State::Poisoned, TEXT("中毒 · 攻击与检定劣势"));
		AddTagStatus(TCTags::State::Dodging, TEXT("回避 · 攻击方劣势"));
		AddTagStatus(TCTags::State::Disengaged, TEXT("撤离 · 不触发借机攻击"));

		if (View.StatusLines.Num() == 0)
		{
			View.StatusLines.Add(TEXT("无"));
		}
	}

	// 装备与物资：与背包面板同一份 WorldLedger 数据，敌人也有，不是特化实体
	if (Ledger)
	{
		const FTCEquipmentLoadout Loadout = Ledger->GetEquipmentLoadout(TargetId);
		for (const TPair<ETCEquipSlot, FName>& Slot : Loadout.Slots)
		{
			if (!Slot.Value.IsNone())
			{
				View.EquipmentLines.Add(FString::Printf(TEXT("%s：%s"),
					*TCUIStyle::FormatEquipSlotName(Slot.Key), *UTCItemCatalog::GetItemDisplayName(Slot.Value)));
			}
		}
		if (View.EquipmentLines.Num() == 0)
		{
			View.EquipmentLines.Add(TEXT("赤手空拳"));
		}

		FName ContainerId = FName(TEXT("Player_Inventory"));
		if (View.bHostile)
		{
			ContainerId = FName(*FString::Printf(TEXT("Container_%s"), *TargetId.Id.ToString()));
		}
		if (const FTCContainerRecord* Container = Ledger->GetContainer(ContainerId))
		{
			for (const TPair<FName, int32>& Item : Container->Items)
			{
				View.InventoryLines.Add(FString::Printf(TEXT("%s × %d"),
					*UTCItemCatalog::GetItemDisplayName(Item.Key), Item.Value));
			}
		}
		if (View.InventoryLines.Num() == 0)
		{
			View.InventoryLines.Add(TEXT("（空）"));
		}
	}

	return View;
}
