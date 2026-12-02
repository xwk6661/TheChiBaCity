// Copyright TheChiBaCity. All Rights Reserved.

#include "TCNPCCharacter.h"
#include "TCAbilitySystemComponent.h"
#include "TCCombatMovementComponent.h"
#include "TCCombatAIComponent.h"
#include "TCExplorationMovementComponent.h"
#include "TCGameplayTags.h"

ATCNPCCharacter::ATCNPCCharacter()
{
	FactionTag = TCTags::Faction::Guard;
	AssignedPlayerIndex = -1;

	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Minimal);

	CreateDefaultSubobject<UTCExplorationMovementComponent>(TEXT("ExplorationMovement"));
	CreateDefaultSubobject<UTCCombatMovementComponent>(TEXT("CombatMovement"));
	CreateDefaultSubobject<UTCCombatAIComponent>(TEXT("CombatAI"));
}

void ATCNPCCharacter::BeginPlay()
{
	Super::BeginPlay();

	AlertTag = TCTags::Alert::Calm;

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->ConfigureForAI();
	}
}
