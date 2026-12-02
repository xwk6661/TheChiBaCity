// Copyright TheChiBaCity. All Rights Reserved.

#include "TCInteractableActor.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCSceneSetupSubsystem.h"
#include "TCServiceRegistry.h"
#include "TCGameplayTags.h"
#include "TCLog.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"

namespace
{
	static const FName VerbInspect(TEXT("Inspect"));
	static const FName VerbOpen(TEXT("Open"));
	static const FName VerbLoot(TEXT("Loot"));
	static const FName VerbLockpick(TEXT("Lockpick"));
	static const FName VerbForce(TEXT("Force"));
	static const FName VerbPickpocket(TEXT("Pickpocket"));
}

ATCInteractableActor::ATCInteractableActor()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(MeshComponent);
	MeshComponent->SetCollisionProfileName(TEXT("BlockAll"));
	MeshComponent->SetGenerateOverlapEvents(false);

	LockSkillTag = TCTags::Skill::SleightOfHand;
}

void ATCInteractableActor::BeginPlay()
{
	Super::BeginPlay();

	if (UWorld* World = GetWorld())
	{
		if (UTCSceneSetupSubsystem* SceneSetup = World->GetSubsystem<UTCSceneSetupSubsystem>())
		{
			SceneSetup->RegisterEntity(this, EntityId);
		}

		if (!LootContainerId.IsNone())
		{
			if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
			{
				FTCContainerRecord Record;
				Record.OwnerEntityId = EntityId;
				Ledger->RegisterContainer(LootContainerId, Record);
			}
		}
	}
}

void ATCInteractableActor::SetEntityIdFromString(const FString& InId)
{
	EntityId = FTCEntityId::FromString(InId);
}

void ATCInteractableActor::SetLockSkillByName(const FString& SkillTagName)
{
	LockSkillTag = FGameplayTag::RequestGameplayTag(FName(*SkillTagName), false);
}

TArray<FTCAffordanceOption> ATCInteractableActor::GetAffordanceOptions(const FTCEntityId& InteractorId) const
{
	TArray<FTCAffordanceOption> Options;

	FTCAffordanceOption Inspect;
	Inspect.VerbId = VerbInspect;
	Inspect.DisplayLabel = NSLOCTEXT("TC", "VerbInspect", "检视");
	Inspect.SkillTag = TCTags::Skill::Investigation;
	Inspect.DC = 10;
	Options.Add(Inspect);

	if (bIsLocked)
	{
		FTCAffordanceOption Lockpick;
		Lockpick.VerbId = VerbLockpick;
		Lockpick.DisplayLabel = NSLOCTEXT("TC", "VerbLockpick", "撬锁");
		Lockpick.SkillTag = LockSkillTag;
		Lockpick.DC = LockDC;
		Lockpick.bEnabled = bAllowLockpick;
		if (!bAllowLockpick)
		{
			Lockpick.DisabledReason = NSLOCTEXT("TC", "LockpickForbidden", "主线门禁：不可撬锁");
		}
		Options.Add(Lockpick);

		FTCAffordanceOption Force;
		Force.VerbId = VerbForce;
		Force.DisplayLabel = NSLOCTEXT("TC", "VerbForce", "强行破坏");
		Force.SkillTag = TCTags::Skill::Athletics;
		Force.DC = LockDC + 2;
		Options.Add(Force);
	}
	else
	{
		FTCAffordanceOption Open;
		Open.VerbId = VerbOpen;
		Open.DisplayLabel = NSLOCTEXT("TC", "VerbOpen", "开启");
		Options.Add(Open);
	}

	if (!LootContainerId.IsNone())
	{
		FTCAffordanceOption Loot;
		Loot.VerbId = VerbLoot;
		Loot.DisplayLabel = NSLOCTEXT("TC", "VerbLoot", "搜刮");
		Loot.bEnabled = !bIsLocked;
		if (bIsLocked)
		{
			Loot.DisabledReason = NSLOCTEXT("TC", "LootLocked", "容器已上锁");
		}
		Options.Add(Loot);
	}

	return Options;
}

bool ATCInteractableActor::TryCheck(const FTCEntityId& InteractorId, FGameplayTag SkillTag, int32 DC, FName ContextKey) const
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Client)
	{
		return false;
	}

	ITCRuleQueryService* Rules = TCGetRuleQueryService(this);
	if (!Rules)
	{
		return false;
	}

	FTCRollRequest Request;
	Request.RollerId = InteractorId;
	Request.CheckOrSkillTag = SkillTag;
	Request.DC = DC;
	Request.ContextSeedKey = ContextKey;

	const FTCRollResult Result = Rules->ExecuteDeterministicRoll(Request);
	return Result.bSuccess;
}

bool ATCInteractableActor::Unlock(const FTCEntityId& InteractorId, FName SourceVerb)
{
	if (!HasAuthority())
	{
		return false;
	}

	bIsLocked = false;

	if (UWorld* World = GetWorld())
	{
		if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
		{
			if (!UnlockFact.IsNone())
			{
				Ledger->SetFact(UnlockFact, 1);
			}

			FTCWorldEvent Event;
			Event.EventTag = TCTags::WorldEvent::DoorUnlocked;
			Event.InstigatorId = InteractorId;
			Event.TargetId = EntityId;
			Event.PayloadName = SourceVerb;
			Ledger->EmitWorldEvent(Event);
		}
	}

	UE_LOG(LogTCInteraction, Log, TEXT("[Interact] %s 由 %s 通过 %s 解锁"),
		*EntityId.ToString(), *InteractorId.ToString(), *SourceVerb.ToString());

	OnAffordanceExecuted(SourceVerb, true);
	return true;
}

bool ATCInteractableActor::Server_ExecuteAffordance(const FTCEntityId& InteractorId, FName VerbId)
{
	if (!HasAuthority())
	{
		return false;
	}

	const FString ContextKey = FString::Printf(TEXT("Interact:%s:%s"), *EntityId.ToString(), *VerbId.ToString());

	if (VerbId == VerbInspect)
	{
		const bool bPassed = TryCheck(InteractorId, TCTags::Skill::Investigation, 10, FName(*ContextKey));
		if (bPassed)
		{
			UE_LOG(LogTCInteraction, Log, TEXT("[Interact] %s 检视 %s 成功：%s"),
				*InteractorId.ToString(), *EntityId.ToString(), *DisplayName.ToString());
		}
		OnAffordanceExecuted(VerbId, bPassed);
		return bPassed;
	}

	if (VerbId == VerbLockpick)
	{
		if (!bAllowLockpick || !bIsLocked)
		{
			return false;
		}

		if (TryCheck(InteractorId, LockSkillTag, LockDC, FName(*ContextKey)))
		{
			return Unlock(InteractorId, VerbId);
		}

		OnAffordanceExecuted(VerbId, false);
		return false;
	}

	if (VerbId == VerbForce)
	{
		if (!bIsLocked)
		{
			return false;
		}

		ObjectHP -= FMath::Max(5, ObjectHP / 3);
		UE_LOG(LogTCInteraction, Log, TEXT("[Interact] %s 破坏 %s，剩余耐久 %d"),
			*InteractorId.ToString(), *EntityId.ToString(), ObjectHP);

		if (ObjectHP <= 0)
		{
			return Unlock(InteractorId, VerbId);
		}

		OnAffordanceExecuted(VerbId, false);
		return false;
	}

	if (VerbId == VerbOpen)
	{
		if (bIsLocked)
		{
			return false;
		}

		if (UWorld* World = GetWorld())
		{
			if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
			{
				if (!UnlockFact.IsNone())
				{
					Ledger->SetFact(UnlockFact, 1);
				}

				FTCWorldEvent Event;
				Event.EventTag = TCTags::WorldEvent::DoorUnlocked;
				Event.InstigatorId = InteractorId;
				Event.TargetId = EntityId;
				Event.PayloadName = VerbId;
				Ledger->EmitWorldEvent(Event);
			}
		}

		OnAffordanceExecuted(VerbId, true);
		return true;
	}

	if (VerbId == VerbLoot)
	{
		if (bIsLocked || LootContainerId.IsNone())
		{
			return false;
		}

		if (UWorld* World = GetWorld())
		{
			if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
			{
				const int32 Moved = Ledger->MoveItem(LootContainerId, FName(TEXT("Player_Inventory")), FName(TEXT("Item_Gold")), 1);
				UE_LOG(LogTCInteraction, Log, TEXT("[Interact] %s 搜刮 %s：%s"),
					*InteractorId.ToString(), *LootContainerId.ToString(), Moved ? TEXT("成功") : TEXT("无物可拿"));
			}
		}

		OnAffordanceExecuted(VerbId, true);
		return true;
	}

	UE_LOG(LogTCInteraction, Warning, TEXT("[Interact] 未知动词 %s"), *VerbId.ToString());
	return false;
}
