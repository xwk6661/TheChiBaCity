// Copyright TheChiBaCity. All Rights Reserved.

#include "TCDoorActor.h"
#include "TCLog.h"
#include "Net/UnrealNetwork.h"

ATCDoorActor::ATCDoorActor()
{
	bIsLocked = true;
	bAllowLockpick = true;
	LockSkillTag = FGameplayTag::RequestGameplayTag(FName(TEXT("Skill.SleightOfHand")), false);
}

void ATCDoorActor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATCDoorActor, bIsOpen);
}

bool ATCDoorActor::Server_ExecuteAffordance(const FTCEntityId& InteractorId, FName VerbId)
{
	if (ClosedRotation.IsZero() && MeshComponent)
	{
		ClosedRotation = MeshComponent->GetRelativeRotation();
	}

	const bool bSuccess = Super::Server_ExecuteAffordance(InteractorId, VerbId);

	if (bSuccess && !bIsOpen && !bIsLocked)
	{
		Multicast_SetOpen(true);
	}

	return bSuccess;
}

void ATCDoorActor::Multicast_SetOpen_Implementation(bool bOpen)
{
	bIsOpen = bOpen;

	if (MeshComponent)
	{
		const FRotator Target = bOpen
			? ClosedRotation + FRotator(0.f, OpenAngleDegrees, 0.f)
			: ClosedRotation;
		MeshComponent->SetRelativeRotation(Target);
	}

	UE_LOG(LogTCInteraction, Log, TEXT("[Door] %s 状态 -> %s"), *EntityId.ToString(), bOpen ? TEXT("Open") : TEXT("Closed"));
}

void ATCDoorActor::ResetDoorState(bool bInLocked, bool bInOpen)
{
	bIsLocked = bInLocked;
	Multicast_SetOpen(bInOpen);
}
