// Copyright TheChiBaCity. All Rights Reserved.

#include "TCEncounterSubsystem.h"
#include "TCTurnManagerSubsystem.h"
#include "TCServiceRegistry.h"
#include "TCLog.h"
#include "Engine/World.h"

bool UTCEncounterSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}

	const UWorld* World = Cast<UWorld>(Outer);
	return World != nullptr
		&& (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UTCEncounterSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	if (UTCServiceRegistry* Registry = GetWorld() ? GetWorld()->GetSubsystem<UTCServiceRegistry>() : nullptr)
	{
		Registry->RegisterService(TCServiceKeys::CombatTrigger, this);
	}

	UE_LOG(LogTCCombat, Log, TEXT("[Encounter] 初始化完成"));
}

void UTCEncounterSubsystem::Deinitialize()
{
	if (UTCServiceRegistry* Registry = GetWorld() ? GetWorld()->GetSubsystem<UTCServiceRegistry>() : nullptr)
	{
		Registry->UnregisterService(TCServiceKeys::CombatTrigger, this);
	}

	Super::Deinitialize();
}

void UTCEncounterSubsystem::TriggerEncounter(FName EncounterId, const FTCEntityId& InitiatorId, bool bIsAmbushSurprise)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Client)
	{
		return;
	}

	if (UTCTurnManagerSubsystem* TurnManager = World->GetSubsystem<UTCTurnManagerSubsystem>())
	{
		TurnManager->StartEncounter(EncounterId, InitiatorId, bIsAmbushSurprise);
	}
}

bool UTCEncounterSubsystem::IsEntityInCombat(const FTCEntityId& EntityId) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	if (const UTCTurnManagerSubsystem* TurnManager = World->GetSubsystem<UTCTurnManagerSubsystem>())
	{
		return TurnManager->IsEntityInCombat(EntityId);
	}

	return false;
}
