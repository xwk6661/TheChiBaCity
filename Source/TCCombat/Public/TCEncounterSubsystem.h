// Copyright TheChiBaCity. All Rights Reserved.
// ITCCombatTriggerService 实现：解耦 TCDialogue/TCInteraction 与 TCCombat 的直接依赖。

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TCCoreTypes.h"
#include "TCInterfaces.h"
#include "TCEncounterSubsystem.generated.h"

UCLASS()
class TCCOMBAT_API UTCEncounterSubsystem : public UWorldSubsystem, public ITCCombatTriggerService
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	virtual void Deinitialize() override;

	virtual void TriggerEncounter(FName EncounterId, const FTCEntityId& InitiatorId, bool bIsAmbushSurprise) override;

	virtual bool IsEntityInCombat(const FTCEntityId& EntityId) const override;
};
