// Copyright TheChiBaCity. All Rights Reserved.

#include "TCInteractableActor.h"
#include "TCCharacterBase.h"
#include "TCAttributeSet.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCSceneSetupSubsystem.h"
#include "TCServiceRegistry.h"
#include "TCDnDRuleLibrary.h"
#include "TCDeterministicRandom.h"
#include "TCSaveSubsystem.h"
#include "TCGameplayTags.h"
#include "TCLog.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Particles/ParticleSystem.h"
#include "Sound/SoundBase.h"

namespace
{
	static const FName VerbInspect(TEXT("Inspect"));
	static const FName VerbOpen(TEXT("Open"));
	static const FName VerbLoot(TEXT("Loot"));
	static const FName VerbLockpick(TEXT("Lockpick"));
	static const FName VerbForce(TEXT("Force"));
	static const FName VerbPickpocket(TEXT("Pickpocket"));
	static const FName VerbIgnite(TEXT("Ignite"));
}

ATCInteractableActor::ATCInteractableActor()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(MeshComponent);
	MeshComponent->SetCollisionProfileName(TEXT("BlockAll"));
	MeshComponent->SetCollisionResponseToChannel(ECC_GameTraceChannel2, ECR_Block);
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

				// 垂直切片初始补给箱物资（含线索道具 Clue_DockLedger 与药水/武器/指环）
				if (LootContainerId == FName(TEXT("Cont_Supply_01")))
				{
					Ledger->AddItemToContainer(LootContainerId, FName(TEXT("Clue_DockLedger")), 1);
					Ledger->AddItemToContainer(LootContainerId, FName(TEXT("Item_Gold")), 15);
					Ledger->AddItemToContainer(LootContainerId, FName(TEXT("Potion_Healing")), 1);
					Ledger->AddItemToContainer(LootContainerId, FName(TEXT("Weapon_Dagger")), 1);
					Ledger->AddItemToContainer(LootContainerId, FName(TEXT("Acc_RingOfProtection")), 1);
				}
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
	const bool bIsOilBarrel = (EntityId.Id == FName(TEXT("Prop_OilBarrel_01")));

	if (bIsOilBarrel && ObjectHP > 0)
	{
		FTCAffordanceOption Ignite;
		Ignite.VerbId = VerbIgnite;
		Ignite.DisplayLabel = NSLOCTEXT("TC", "VerbIgnite", "引爆油桶");
		Options.Add(Ignite);
	}

	FTCAffordanceOption Inspect;
	Inspect.VerbId = VerbInspect;
	Inspect.DisplayLabel = NSLOCTEXT("TC", "VerbInspect", "检视");
	Inspect.SkillTag = TCTags::Skill::Investigation;
	Inspect.DC = 10;
	Options.Add(Inspect);

	if (bIsLocked)
	{
		if (!RequiredKeyId.IsNone())
		{
			const UWorld* World = GetWorld();
			const UTCWorldLedgerSubsystem* Ledger = World ? World->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr;
			const bool bHasKey = Ledger && Ledger->GetItemCount(FName(TEXT("Player_Inventory")), RequiredKeyId) > 0;
			FTCAffordanceOption OpenWithKey;
			OpenWithKey.VerbId = VerbOpen;
			OpenWithKey.DisplayLabel = NSLOCTEXT("TC", "VerbUnlockWithKey", "用钥匙开启");
			OpenWithKey.RequiredToolOrKey = RequiredKeyId;
			OpenWithKey.bEnabled = bHasKey;
			if (!bHasKey)
			{
				OpenWithKey.DisabledReason = FText::Format(
					NSLOCTEXT("TC", "MissingKey", "需要钥匙：{0}"),
					FText::FromName(RequiredKeyId));
			}
			Options.Add(OpenWithKey);
		}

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
	else if (!bIsOilBarrel)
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

	if (VerbId == VerbIgnite)
	{
		if (ObjectHP <= 0)
		{
			return false;
		}
		DetonateBarrel(InteractorId);
		OnAffordanceExecuted(VerbId, true);
		return true;
	}

	if (VerbId == VerbInspect)
	{
		const bool bPassed = TryCheck(InteractorId, TCTags::Skill::Investigation, 10, FName(*ContextKey));
		if (UTCWorldLedgerSubsystem* Ledger = GetWorld() ? GetWorld()->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr)
		{
			if (bPassed && EntityId.Id == FName(TEXT("Cont_Supply_01")))
			{
				Ledger->SetFact(FName(TEXT("Clue_DockLedger")), 1);
			}
			FTCWorldEvent Event;
			Event.EventTag = bPassed ? TCTags::WorldEvent::CheckPassed : TCTags::WorldEvent::CheckFailed;
			Event.InstigatorId = InteractorId;
			Event.TargetId = EntityId;
			Event.PayloadName = VerbId;
			Event.PayloadInt = bPassed ? 1 : 0;
			Ledger->EmitWorldEvent(Event);
		}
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

		if (UTCWorldLedgerSubsystem* Ledger = GetWorld() ? GetWorld()->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr)
		{
			FTCWorldEvent FailEvent;
			FailEvent.EventTag = TCTags::WorldEvent::CheckFailed;
			FailEvent.InstigatorId = InteractorId;
			FailEvent.TargetId = EntityId;
			FailEvent.PayloadName = VerbId;
			Ledger->EmitWorldEvent(FailEvent);
		}
		OnAffordanceExecuted(VerbId, false);
		return false;
	}

	if (VerbId == VerbForce)
	{
		if (!bIsLocked && EntityId.Id != FName(TEXT("Prop_OilBarrel_01")))
		{
			return false;
		}

		ObjectHP -= FMath::Max(5, ObjectHP / 3);
		UE_LOG(LogTCInteraction, Log, TEXT("[Interact] %s 破坏 %s，剩余耐久 %d"),
			*InteractorId.ToString(), *EntityId.ToString(), ObjectHP);

		if (ObjectHP <= 0)
		{
			if (EntityId.Id == FName(TEXT("Prop_OilBarrel_01")))
			{
				DetonateBarrel(InteractorId);
				OnAffordanceExecuted(VerbId, true);
				return true;
			}
			return Unlock(InteractorId, VerbId);
		}

		OnAffordanceExecuted(VerbId, false);
		return false;
	}

	if (VerbId == VerbOpen)
	{
		if (bIsLocked)
		{
			if (!RequiredKeyId.IsNone())
			{
				if (UTCWorldLedgerSubsystem* Ledger = GetWorld() ? GetWorld()->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr)
				{
					if (Ledger->GetItemCount(FName(TEXT("Player_Inventory")), RequiredKeyId) > 0)
					{
						return Unlock(InteractorId, VerbId);
					}
				}
			}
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
				const int32 Moved = Ledger->LootAllItems(LootContainerId, FName(TEXT("Player_Inventory")));
				if (Moved > 0)
				{
					if (LootContainerId == FName(TEXT("Cont_Supply_01")))
					{
						Ledger->SetFact(FName(TEXT("Clue_DockLedger")), 1);
					}
					FTCWorldEvent LootEvent;
					LootEvent.EventTag = TCTags::WorldEvent::ItemMoved;
					LootEvent.InstigatorId = InteractorId;
					LootEvent.TargetId = EntityId;
					LootEvent.PayloadName = LootContainerId;
					LootEvent.PayloadInt = Moved;
					Ledger->EmitWorldEvent(LootEvent);
				}
				UE_LOG(LogTCInteraction, Log, TEXT("[Interact] %s 搜刮 %s：转移 %d 种物品"),
					*InteractorId.ToString(), *LootContainerId.ToString(), Moved);
			}
		}

		OnAffordanceExecuted(VerbId, true);
		return true;
	}

	UE_LOG(LogTCInteraction, Warning, TEXT("[Interact] 未知动词 %s"), *VerbId.ToString());
	return false;
}

void ATCInteractableActor::DetonateBarrel(const FTCEntityId& InstigatorId)
{
	if (!HasAuthority() || ObjectHP <= 0)
	{
		ObjectHP = 0;
	}
	ObjectHP = 0;

	if (MeshComponent)
	{
		MeshComponent->SetVisibility(false, true);
		MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const FVector ExplosionPos = GetActorLocation();
	if (!IsRunningDedicatedServer())
	{
		if (UParticleSystem* ExplosionFX = LoadObject<UParticleSystem>(nullptr, TEXT("/Game/StarterContent/Particles/P_Explosion.P_Explosion")))
		{
			UGameplayStatics::SpawnEmitterAtLocation(World, ExplosionFX, ExplosionPos, FRotator::ZeroRotator, FVector(1.5f), true);
		}
		if (USoundBase* ExplosionSfx = LoadObject<USoundBase>(nullptr, TEXT("/Game/StarterContent/Audio/Explosion_Cue.Explosion_Cue")))
		{
			UGameplayStatics::PlaySoundAtLocation(World, ExplosionSfx, ExplosionPos);
		}
	}

	int64 SaveSeed = 0;
	if (const UGameInstance* GI = World->GetGameInstance())
	{
		if (const UTCSaveSubsystem* SaveSys = GI->GetSubsystem<UTCSaveSubsystem>())
		{
			SaveSeed = SaveSys->GetSaveSeed();
		}
	}

	FTCDiceExpr FireDice;
	FireDice.Count = 2;
	FireDice.Sides = 6;
	FireDice.DamageTypeTag = TCTags::Damage::Fire;

	constexpr float BlastRadiusCm = 360.f;
	UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>();
	for (TActorIterator<ATCCharacterBase> It(World); It; ++It)
	{
		ATCCharacterBase* Char = *It;
		if (!Char || !Char->IsCombatAlive())
		{
			continue;
		}
		if (FVector::Dist2D(ExplosionPos, Char->GetActorLocation()) <= BlastRadiusCm)
		{
			if (UTCAttributeSet* Attrs = Char->GetAttributeSet())
			{
				const int64 Seed = FTCDeterministicRandom::MakeSeed(SaveSeed, Char->GetEntityId().DeterministicGuid, FName(TEXT("OilBarrelBlast")));
				const int32 Damage = FMath::Max(2, UTCDnDRuleLibrary::RollDiceExpr(FireDice, Seed));
				Attrs->ApplyDirectDamage(static_cast<float>(Damage), FGameplayEffectContextHandle());

				if (Ledger)
				{
					FTCWorldEvent BlastEvent;
					BlastEvent.EventTag = TCTags::Cue::CombatHit;
					BlastEvent.InstigatorId = EntityId;
					BlastEvent.TargetId = Char->GetEntityId();
					BlastEvent.PayloadInt = Damage;
					BlastEvent.PayloadName = FName(TEXT("Barrel_2d6_Fire"));
					Ledger->EmitWorldEvent(BlastEvent);
				}
			}
		}
	}

	UE_LOG(LogTCInteraction, Log, TEXT("[Interact] 油桶 %s 由 %s 引爆（半径 %.0fcm）"),
		*EntityId.ToString(), *InstigatorId.ToString(), BlastRadiusCm);
}
