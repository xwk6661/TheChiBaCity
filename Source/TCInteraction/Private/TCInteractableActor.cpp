// Copyright TheChiBaCity. All Rights Reserved.

#include "TCInteractableActor.h"
#include "TCCharacterBase.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCGridSubsystem.h"
#include "TCTurnManagerSubsystem.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCSceneSetupSubsystem.h"
#include "TCServiceRegistry.h"
#include "TCDnDRuleLibrary.h"
#include "TCDeterministicRandom.h"
#include "TCSaveSubsystem.h"
#include "TCGameplayTags.h"
#include "TCLog.h"
#include "Components/StaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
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

		// 已获通行授权（如守卫放行）：直接可开，不需要钥匙
		if (HasAnyAdditionalUnlockFact())
		{
			FTCAffordanceOption OpenAuthorized;
			OpenAuthorized.VerbId = VerbOpen;
			OpenAuthorized.DisplayLabel = NSLOCTEXT("TC", "VerbOpenAuthorized", "开启（已获放行）");
			OpenAuthorized.bEnabled = true;
			Options.Add(OpenAuthorized);
		}

		// 撬锁需要盗贼工具（5e：无工具不能施放"开锁"熟练加值以外的操作）
		const bool bHasTools = InteractorHasItem(InteractorId, FName(TEXT("Tool_ThievesTools")));
		FTCAffordanceOption Lockpick;
		Lockpick.VerbId = VerbLockpick;
		Lockpick.DisplayLabel = NSLOCTEXT("TC", "VerbLockpick", "撬锁");
		Lockpick.SkillTag = LockSkillTag;
		Lockpick.DC = LockDC;
		Lockpick.RequiredToolOrKey = FName(TEXT("Tool_ThievesTools"));
		Lockpick.bEnabled = bAllowLockpick && bHasTools;
		if (!bAllowLockpick)
		{
			Lockpick.DisabledReason = NSLOCTEXT("TC", "LockpickForbidden", "主线门禁：不可撬锁");
		}
		else if (!bHasTools)
		{
			Lockpick.DisabledReason = NSLOCTEXT("TC", "LockpickNoTools", "需要盗贼工具");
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

bool ATCInteractableActor::IsInteractorInRange(const FTCEntityId& InteractorId) const
{
	UWorld* World = GetWorld();
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	AActor* Interactor = Registry ? Registry->FindCharacter(InteractorId) : nullptr;
	if (!Interactor)
	{
		return false;
	}

	if (FVector::Dist2D(GetActorLocation(), Interactor->GetActorLocation()) > InteractReachCm)
	{
		return false;
	}

	// 多层网格：水平距离达标但处在不同层（楼下 vs 高台）同样够不着
	const UTCGridSubsystem* Grid = World->GetSubsystem<UTCGridSubsystem>();
	if (Grid && Grid->GetCellCount() > 0)
	{
		const FVector SelfFoot = GetActorLocation();
		const FVector InteractorFoot = Interactor->GetActorLocation() - FVector(0.f, 0.f, 96.f);
		const FTCCellCoord SelfCell = Grid->WorldToCell(SelfFoot);
		const FTCCellCoord InteractorCell = Grid->WorldToCell(InteractorFoot);
		if (SelfCell.IsValid() && InteractorCell.IsValid() && SelfCell.Layer != InteractorCell.Layer)
		{
			return false;
		}
	}

	return true;
}

bool ATCInteractableActor::InteractorHasItem(const FTCEntityId& InteractorId, FName ItemId) const
{
	const UTCWorldLedgerSubsystem* Ledger = GetWorld() ? GetWorld()->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr;
	if (!Ledger || ItemId.IsNone())
	{
		return false;
	}

	// 小队共享背包优先；敌方/独立角色用自己的容器
	if (Ledger->GetItemCount(FName(TEXT("Player_Inventory")), ItemId) > 0)
	{
		return true;
	}
	const FName OwnContainer(*FString::Printf(TEXT("Container_%s"), *InteractorId.Id.ToString()));
	return Ledger->GetItemCount(OwnContainer, ItemId) > 0;
}

bool ATCInteractableActor::HasAnyAdditionalUnlockFact() const
{
	if (AdditionalUnlockFacts.Num() == 0)
	{
		return false;
	}

	const UTCWorldLedgerSubsystem* Ledger = GetWorld() ? GetWorld()->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr;
	if (!Ledger)
	{
		return false;
	}

	for (const FName& Fact : AdditionalUnlockFacts)
	{
		if (!Fact.IsNone() && Ledger->GetFact(Fact) > 0)
		{
			return true;
		}
	}
	return false;
}

bool ATCInteractableActor::TryConsumeCombatAction(const FTCEntityId& InteractorId, const FText& ActionLabel) const
{
	UWorld* World = GetWorld();
	UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
	if (!TurnManager || !TurnManager->IsInCombat())
	{
		return true; // 战外交互不受行动经济限制
	}

	UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	UTCAttributeSet* Attrs = Registry ? Registry->FindAttributeSet(InteractorId) : nullptr;

	FText BlockReason;
	if (TurnManager->GetActiveEntityId() != InteractorId)
	{
		BlockReason = FText::Format(NSLOCTEXT("TC", "InteractNotYourTurn", "战斗中{0}需要轮到该角色行动"),
			ActionLabel);
	}
	else if (!Attrs || Attrs->GetActionPoints() < 1.f)
	{
		BlockReason = FText::Format(NSLOCTEXT("TC", "InteractNoAction", "战斗中{0}需要主行动，当前主行动已用尽"),
			ActionLabel);
	}

	if (!BlockReason.IsEmpty())
	{
		UE_LOG(LogTCInteraction, Log, TEXT("[Interact] %s"), *BlockReason.ToString());
		if (ITCCombatFeedbackSink* Sink = TCGetCombatFeedbackSink(World))
		{
			Sink->PushCombatFeedback(BlockReason, true);
		}
		return false;
	}

	Attrs->SetActionPoints(0.f);
	return true;
}

bool ATCInteractableActor::Server_ExecuteAffordance(const FTCEntityId& InteractorId, FName VerbId)
{
	if (!HasAuthority())
	{
		return false;
	}

	// 服务端距离校验：所有动词都要求交互者在可达距离内（客户端只表达意图，不能隔空执行）
	if (!IsInteractorInRange(InteractorId))
	{
		UE_LOG(LogTCInteraction, Log, TEXT("[Interact] %s 距离 %s 过远，拒绝执行 %s"),
			*InteractorId.ToString(), *EntityId.ToString(), *VerbId.ToString());
		if (UWorld* FeedbackWorld = GetWorld())
		{
			if (ITCCombatFeedbackSink* Sink = TCGetCombatFeedbackSink(FeedbackWorld))
			{
				Sink->PushCombatFeedback(NSLOCTEXT("TC", "InteractOutOfRange", "距离太远，无法交互（需在 1 格内）"), true);
			}
		}
		return false;
	}

	const FString ContextKey = FString::Printf(TEXT("Interact:%s:%s"), *EntityId.ToString(), *VerbId.ToString());

	if (VerbId == VerbIgnite)
	{
		if (ObjectHP <= 0)
		{
			return false;
		}
		// 战斗中引爆是攻击性行为：消耗主行动且必须轮到交互者行动（战外免费）
		if (!TryConsumeCombatAction(InteractorId, NSLOCTEXT("TC", "IgniteLabel", "引爆")))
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

		// 撬锁必须有盗贼工具（与 GetAffordanceOptions 的禁用原因保持一致）
		if (!InteractorHasItem(InteractorId, FName(TEXT("Tool_ThievesTools"))))
		{
			UE_LOG(LogTCInteraction, Log, TEXT("[Interact] %s 没有盗贼工具，无法撬开 %s"),
				*InteractorId.ToString(), *EntityId.ToString());
			if (ITCCombatFeedbackSink* ToolSink = TCGetCombatFeedbackSink(this))
			{
				ToolSink->PushCombatFeedback(NSLOCTEXT("TC", "LockpickNoToolsServer", "需要盗贼工具才能撬锁"), true);
			}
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

		// 战斗中砸爆油桶同样消耗主行动
		if (EntityId.Id == FName(TEXT("Prop_OilBarrel_01"))
			&& !TryConsumeCombatAction(InteractorId, NSLOCTEXT("TC", "BreakBarrelLabel", "砸爆油桶")))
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

			// 社交路线：已获通行授权（AdditionalUnlockFacts）时无需钥匙
			if (HasAnyAdditionalUnlockFact())
			{
				return Unlock(InteractorId, VerbId);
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

bool ATCInteractableActor::ApplyEnvironmentalEffect(FName VerbId, const FTCEntityId& InstigatorId)
{
	// 目前只有"引燃油桶"支持被法术 / 环境效果触发；不做距离与行动经济校验（见 ITCInteractable 注释）
	if (!HasAuthority() || VerbId != VerbIgnite || ObjectHP <= 0)
	{
		return false;
	}
	if (EntityId.Id != FName(TEXT("Prop_OilBarrel_01")))
	{
		return false;
	}

	DetonateBarrel(InstigatorId);
	OnAffordanceExecuted(VerbId, true);
	return true;
}

void ATCInteractableActor::DetonateBarrel(const FTCEntityId& InstigatorId)
{
	if (!HasAuthority())
	{
		return;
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

	// 分层判定：爆炸只波及与油桶同层的单位（高台上的不会被楼下爆炸波及）
	const UTCGridSubsystem* BlastGrid = World->GetSubsystem<UTCGridSubsystem>();
	const FTCCellCoord BlastCell = BlastGrid ? BlastGrid->WorldToCell(ExplosionPos) : FTCCellCoord::Invalid();

	for (TActorIterator<ATCCharacterBase> It(World); It; ++It)
	{
		ATCCharacterBase* Char = *It;
		if (!Char || !Char->IsCombatAlive())
		{
			continue;
		}
		if (BlastGrid && BlastCell.IsValid())
		{
			const float CharHalfHeight = Char->GetCapsuleComponent() ? Char->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() : 96.f;
			const FTCCellCoord CharCell = BlastGrid->WorldToCell(Char->GetActorLocation() - FVector(0.f, 0.f, CharHalfHeight));
			if (CharCell.IsValid() && CharCell.Layer != BlastCell.Layer)
			{
				continue;
			}
		}
		if (FVector::Dist(ExplosionPos, Char->GetActorLocation()) <= BlastRadiusCm)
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
