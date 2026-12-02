// Copyright TheChiBaCity. All Rights Reserved.

#include "TCPartyCharacter.h"
#include "TCAbilitySystemComponent.h"
#include "TCCombatMovementComponent.h"
#include "TCExplorationMovementComponent.h"
#include "TCGameplayTags.h"
#include "TCLog.h"

ATCPartyCharacter::ATCPartyCharacter()
{
	FactionTag = TCTags::Faction::Player;
	AssignedPlayerIndex = 0;

	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);

	CreateDefaultSubobject<UTCExplorationMovementComponent>(TEXT("ExplorationMovement"));
	CreateDefaultSubobject<UTCCombatMovementComponent>(TEXT("CombatMovement"));
}

void ATCPartyCharacter::BeginPlay()
{
	Super::BeginPlay();

	if (AssignedPlayerIndex < 0)
	{
		AssignedPlayerIndex = DefaultPlayerIndex;
	}

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->ConfigureForPartyMember();
	}
}

void ATCPartyCharacter::AssignToPlayer(int32 NewPlayerIndex, APlayerController* NewOwnerController)
{
	if (!HasAuthority())
	{
		return;
	}

	AssignedPlayerIndex = NewPlayerIndex;
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->SetOwnerActor(NewOwnerController ? NewOwnerController : GetController());
	}

	UE_LOG(LogTCInteraction, Log, TEXT("[Party] %s 归属玩家 %d"), *EntityId.ToString(), NewPlayerIndex);
}
