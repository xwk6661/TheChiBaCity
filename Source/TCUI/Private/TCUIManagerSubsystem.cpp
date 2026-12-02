// Copyright TheChiBaCity. All Rights Reserved.

#include "TCUIManagerSubsystem.h"
#include "TCDialogueManagerSubsystem.h"
#include "TCTurnManagerSubsystem.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCAttributeSet.h"
#include "TCLog.h"
#include "Engine/World.h"
#include "Engine/LocalPlayer.h"

void UTCUIManagerSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	UE_LOG(LogTCUI, Log, TEXT("[UI] 模态栈初始化（0-Tick，无头安全）"));
}

void UTCUIManagerSubsystem::Deinitialize()
{
	ModalStack.Reset();
	Super::Deinitialize();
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
	return true;
}

void UTCUIManagerSubsystem::CloseModal(ETCModalType Type)
{
	ModalStack.Remove(Type);
	OnModalStackChanged.Broadcast(GetTopModal());
}

void UTCUIManagerSubsystem::CloseAllModals()
{
	ModalStack.Reset();
	OnModalStackChanged.Broadcast(ETCModalType::None);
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
	if (const UWorld* World = GetWorld())
	{
		if (const UTCDialogueManagerSubsystem* DialogueManager = World->GetSubsystem<UTCDialogueManagerSubsystem>())
		{
			return DialogueManager->GetClientView();
		}
	}

	return FTCDialogueClientView();
}

FTCCombatHUDView UTCUIManagerSubsystem::BuildCombatHUDView() const
{
	FTCCombatHUDView View;

	const UWorld* World = GetWorld();
	if (!World)
	{
		return View;
	}

	const UTCTurnManagerSubsystem* TurnManager = World->GetSubsystem<UTCTurnManagerSubsystem>();
	if (!TurnManager || !TurnManager->IsInCombat())
	{
		return View;
	}

	View.bInCombat = true;
	View.Round = TurnManager->GetRoundNumber();
	View.ActiveEntity = TurnManager->GetActiveEntityId();
	View.ActivePlayerIndex = TurnManager->GetActivePlayerIndex();

	if (const UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>())
	{
		if (const UTCAttributeSet* Attributes = Registry->FindAttributeSet(View.ActiveEntity))
		{
			View.MovementBudgetUnits = Attributes->GetMovementBudgetUnits();
			View.ActionPoints = Attributes->GetActionPoints();
		}
	}

	return View;
}
