// Copyright TheChiBaCity. All Rights Reserved.

#include "TCTurnManagerSubsystem.h"
#include "TCCombatEffectActor.h"
#include "TCFloatingCombatText.h"
#include "TCCombatMovementComponent.h"
#include "TCCombatAIComponent.h"
#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCGridSubsystem.h"
#include "TCRuleResolver.h"
#include "TCGameplayAbility_Attack.h"
#include "TCCombatActionCatalog.h"
#include "TCItemCatalog.h"
#include "TCStatusEffects.h"
#include "TCDnDRuleLibrary.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCSaveSubsystem.h"
#include "TCServiceRegistry.h"
#include "TCGameplayTags.h"
#include "TCDeterministicRandom.h"
#include "TCLog.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Components/CapsuleComponent.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "TimerManager.h"
#include "AbilitySystemInterface.h"

namespace
{
	constexpr float EncounterPullRadiusCm = 2400.f;
	constexpr float SnapTransitionSeconds = 0.3f;
	constexpr int32 InitiativeSurprisedPenalty = -100;

	FTCCellCoord ResolveCellWithFallback(const ITCGridQueryService* Grid, const FVector& FootPos)
	{
		FTCCellCoord Cell = Grid ? Grid->WorldToCell(FootPos) : FTCCellCoord::Invalid();
		if (!Cell.IsValid())
		{
			Cell = FTCCellCoord(
				FMath::FloorToInt(FootPos.X / 150.f),
				FMath::FloorToInt(FootPos.Y / 150.f),
				FootPos.Z > 100.f ? 1 : 0);
		}
		return Cell;
	}
}

bool UTCTurnManagerSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}

	const UWorld* World = Cast<UWorld>(Outer);
	return World != nullptr
		&& (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UTCTurnManagerSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	if (UTCServiceRegistry* Registry = GetWorld() ? GetWorld()->GetSubsystem<UTCServiceRegistry>() : nullptr)
	{
		Registry->RegisterService(TCServiceKeys::CombatFeedback, this);
	}

	// 命中/治疗等世界事件 → 表现层占位特效（TCRPG 不允许依赖 TCCombat，故走事件总线解耦）
	if (UTCWorldLedgerSubsystem* Ledger = GetWorld() ? GetWorld()->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr)
	{
		Ledger->OnWorldEventEmitted.AddUObject(this, &UTCTurnManagerSubsystem::HandleWorldEventFeedback);
		// 阵亡等事件的战斗逻辑侧处理（存活标记同步 / 当前行动者阵亡后推进回合），无头下同样生效
		Ledger->OnWorldEventEmitted.AddUObject(this, &UTCTurnManagerSubsystem::HandleWorldEventCombat);
	}

	UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] 初始化完成"));
}

void UTCTurnManagerSubsystem::Deinitialize()
{
	if (UTCServiceRegistry* Registry = GetWorld() ? GetWorld()->GetSubsystem<UTCServiceRegistry>() : nullptr)
	{
		Registry->UnregisterService(TCServiceKeys::CombatFeedback, this);
	}

	if (UTCWorldLedgerSubsystem* Ledger = GetWorld() ? GetWorld()->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr)
	{
		Ledger->OnWorldEventEmitted.RemoveAll(this);
	}

	InitiativeOrder.Reset();
	CombatantIds.Reset();
	ActiveHoverPreview = FTCCombatHoverPreview();
	ActiveHoverPath.Reset();
	ActiveHoverAoECells.Reset();
	ActiveIndex = INDEX_NONE;
	Phase = ETCCombatPhase::Exploration;
	Super::Deinitialize();
}

namespace
{
	FVector GetActorFootWorldPos(const AActor* Actor)
	{
		if (!Actor)
		{
			return FVector::ZeroVector;
		}
		float HalfHeight = 96.f;
		if (const ACharacter* Char = Cast<ACharacter>(Actor))
		{
			if (const UCapsuleComponent* Cap = Char->GetCapsuleComponent())
			{
				HalfHeight = Cap->GetUnscaledCapsuleHalfHeight();
			}
		}
		return Actor->GetActorLocation() - FVector(0.f, 0.f, HalfHeight);
	}

	int32 GetGridChebyshev(const FTCCellCoord& A, const FTCCellCoord& B)
	{
		return FMath::Max(FMath::Abs(A.X - B.X), FMath::Abs(A.Y - B.Y));
	}
}

void UTCTurnManagerSubsystem::PushCombatFeedback(const FText& Message, bool bIsError)
{
	EmitFeedback(Message, bIsError);
}

void UTCTurnManagerSubsystem::EmitFeedback(const FText& Message, bool bIsError)
{
	const FLinearColor Color = bIsError
		? FLinearColor(0.95f, 0.42f, 0.32f, 1.f)
		: FLinearColor(0.96f, 0.84f, 0.48f, 1.f);

	OnCombatFeedback.Broadcast(Message, Color, bIsError);
	UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] 反馈：%s"), *Message.ToString());
}

bool UTCTurnManagerSubsystem::CanPlayerAct(int32 PlayerIndex) const
{
	if (!InitiativeOrder.IsValidIndex(ActiveIndex))
	{
		return false;
	}

	const FTCInitiativeEntry& Entry = InitiativeOrder[ActiveIndex];
	if (Entry.PlayerIndex == PlayerIndex)
	{
		return true;
	}

	// 单人 Standalone：允许 P0 代控全队（与服务端校验口径一致）
	const UWorld* World = GetWorld();
	return World && World->GetNetMode() == NM_Standalone && PlayerIndex == 0 && Entry.PlayerIndex >= 0;
}

void UTCTurnManagerSubsystem::SetPhase(ETCCombatPhase NewPhase)
{
	if (Phase == NewPhase)
	{
		return;
	}

	const ETCCombatPhase OldPhase = Phase;
	Phase = NewPhase;
	UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] 阶段 %d -> %d"), static_cast<int32>(OldPhase), static_cast<int32>(NewPhase));
	OnCombatPhaseChanged.Broadcast(OldPhase, NewPhase);
}

bool UTCTurnManagerSubsystem::StartEncounter(FName EncounterId, const FTCEntityId& InitiatorId, bool bIsAmbushSurprise)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Client)
	{
		return false;
	}

	if (IsInCombat())
	{
		UE_LOG(LogTCCombat, Warning, TEXT("[TurnManager] 已在战斗中，忽略遭遇 %s"), *EncounterId.ToString());
		return false;
	}

	CurrentEncounterId = EncounterId;
	SetPhase(ETCCombatPhase::TransitioningToCombat);

	GatherAndSnap(InitiatorId, bIsAmbushSurprise);
	RollInitiative(InitiatorId, bIsAmbushSurprise);

	RoundNumber = 1;
	SetPhase(ETCCombatPhase::Combat);

	if (InitiativeOrder.Num() == 0)
	{
		UE_LOG(LogTCCombat, Warning, TEXT("[TurnManager] 遭遇 %s 无参战者，直接退出"), *EncounterId.ToString());
		EndCombat();
		return false;
	}

	BeginTurnAtIndex(0);

	if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
	{
		FTCWorldEvent StartEvent;
		StartEvent.EventTag = TCTags::WorldEvent::CombatStarted;
		StartEvent.InstigatorId = InitiatorId;
		StartEvent.PayloadName = EncounterId;
		StartEvent.PayloadInt = InitiativeOrder.Num();
		Ledger->EmitWorldEvent(StartEvent);
	}

	EmitFeedback(FText::Format(NSLOCTEXT("TC", "CombatStart", "遭遇战开始：{0} 名参战者，第 1 轮"),
		FText::AsNumber(InitiativeOrder.Num())), false);

	UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] 遭遇 %s 开始：%d 名参战者"), *EncounterId.ToString(), InitiativeOrder.Num());
	return true;
}

void UTCTurnManagerSubsystem::GatherAndSnap(const FTCEntityId& InitiatorId, bool bIsAmbushSurprise)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	AActor* Initiator = Registry ? Registry->FindCharacter(InitiatorId) : nullptr;
	if (!Initiator)
	{
		UE_LOG(LogTCCombat, Error, TEXT("[TurnManager] 找不到遭遇发起者 %s"), *InitiatorId.ToString());
		return;
	}

	ITCCombatant* InitiatorCombatant = Cast<ITCCombatant>(Initiator);
	const FGameplayTag InitiatorFaction = InitiatorCombatant ? InitiatorCombatant->GetFactionTag() : TCTags::Faction::Player;
	const FVector Origin = Initiator->GetActorLocation();

	TArray<AActor*> Participants;
	TArray<AActor*> Allies;
	TArray<AActor*> Hostiles;

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (!IsValid(Actor) || !Actor->Implements<UTCCombatant>())
		{
			continue;
		}

		ITCCombatant* Combatant = Cast<ITCCombatant>(Actor);
		if (!Combatant || !Combatant->IsCombatAlive())
		{
			continue;
		}

		if (FVector::Dist(Actor->GetActorLocation(), Origin) > EncounterPullRadiusCm)
		{
			continue;
		}

		Participants.Add(Actor);
		if (Actor == Initiator)
		{
			continue;
		}

		if (Combatant->GetFactionTag() == InitiatorFaction)
		{
			Allies.Add(Actor);
		}
		else
		{
			Hostiles.Add(Actor);
		}
	}

	if (!Participants.Contains(Initiator))
	{
		Participants.Add(Initiator);
	}

	auto SortByDistance = [Origin](const AActor& A, const AActor& B)
	{
		return FVector::DistSquared(A.GetActorLocation(), Origin) < FVector::DistSquared(B.GetActorLocation(), Origin);
	};

	Allies.Sort(SortByDistance);
	Hostiles.Sort(SortByDistance);

	// 确定性顺序：发起者 -> 友军（距离升序）-> 敌方（距离升序）
	TArray<AActor*> OrderedParticipants;
	OrderedParticipants.Add(Initiator);
	OrderedParticipants.Append(Allies);
	OrderedParticipants.Append(Hostiles);

	TArray<FTCSnapCandidate> Candidates;
	Candidates.Reserve(OrderedParticipants.Num());
	for (AActor* Actor : OrderedParticipants)
	{
		ITCCombatant* Combatant = Cast<ITCCombatant>(Actor);
		if (!Combatant)
		{
			continue;
		}

		// 进战前强制起身并恢复行走：蹲伏半高会让吸格 Z 少算 36cm，角色会陷进地面
		if (ACharacter* Character = Cast<ACharacter>(Actor))
		{
			if (Character->bIsCrouched)
			{
				Character->UnCrouch();
			}
			if (UCharacterMovementComponent* MoveComp = Character->GetCharacterMovement())
			{
				if (MoveComp->MovementMode == MOVE_None)
				{
					MoveComp->SetMovementMode(MOVE_Walking);
				}
				MoveComp->StopMovementImmediately();
			}
		}

		FTCSnapCandidate Candidate;
		Candidate.EntityId = Combatant->GetEntityId();
		Candidate.WorldLocation = Actor->GetActorLocation();
		Candidate.OwnerActor = Actor;

		if (const ACharacter* Character = Cast<ACharacter>(Actor))
		{
			const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
			// 用未缩放的胶囊半高：蹲伏中的胶囊是缩小的，按它算会把角色放进地板
			Candidate.CapsuleHalfHeight = Capsule ? Capsule->GetUnscaledCapsuleHalfHeight() : 96.f;
			Candidate.CapsuleRadius = Capsule ? Capsule->GetScaledCapsuleRadius() : 42.f;
		}

		Candidate.FootZ = Candidate.WorldLocation.Z - Candidate.CapsuleHalfHeight;
		Candidates.Add(Candidate);
	}

	CombatantIds.Reset();
	for (const FTCSnapCandidate& Candidate : Candidates)
	{
		CombatantIds.AddUnique(Candidate.EntityId);
	}

	ITCGridQueryService* Grid = TCGetGridQueryService(this);
	if (!Grid)
	{
		UE_LOG(LogTCCombat, Error, TEXT("[TurnManager] 网格服务缺失，无法吸格"));
		return;
	}

	FBox EncounterBounds(Origin - FVector(EncounterPullRadiusCm), Origin + FVector(EncounterPullRadiusCm));
	EncounterBounds += FVector(0.f, 0.f, 500.f);
	Grid->RefreshDynamicObstacles(EncounterBounds);

	const TMap<FTCEntityId, FTCGridSnapResult> SnapResults = Grid->AllocateCombatSnapCells(Candidates);

	const bool bHeadless = FParse::Param(FCommandLine::Get(), TEXT("nullrhi"));

	for (const TPair<FTCEntityId, FTCGridSnapResult>& Pair : SnapResults)
	{
		AActor* Actor = Registry ? Registry->FindCharacter(Pair.Key) : nullptr;
		if (!Actor)
		{
			continue;
		}

		float HalfHeight = 96.f;
		if (const ACharacter* Character = Cast<ACharacter>(Actor))
		{
			HalfHeight = Character->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
		}

		const FVector TargetLocation = Pair.Value.TargetWorldPos + FVector(0.f, 0.f, HalfHeight);

		if (UTCCombatMovementComponent* Movement = Actor->FindComponentByClass<UTCCombatMovementComponent>())
		{
			Movement->StartSnapTo(TargetLocation, bHeadless ? 0.f : SnapTransitionSeconds);
		}
		else
		{
			Actor->SetActorLocation(TargetLocation, false, nullptr, ETeleportType::TeleportPhysics);
		}

		// 进战即停用 NavMesh 连续移动，避免与沿格位移互搏
		if (ACharacter* Character = Cast<ACharacter>(Actor))
		{
			if (UCharacterMovementComponent* CharacterMovement = Character->GetCharacterMovement())
			{
				CharacterMovement->StopMovementImmediately();
			}
		}

		UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] 吸格 %s -> %s（fallback=%d）"),
			*Pair.Key.ToString(), *Pair.Value.AssignedCell.ToString(), Pair.Value.bUsedFallback ? 1 : 0);
	}

	(void)bIsAmbushSurprise;
}

void UTCTurnManagerSubsystem::RollInitiative(const FTCEntityId& InitiatorId, bool bIsAmbushSurprise)
{
	InitiativeOrder.Reset();

	UWorld* World = GetWorld();
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	if (!Registry)
	{
		return;
	}

	int64 SaveSeed = 0;
	if (const UGameInstance* GameInstance = World->GetGameInstance())
	{
		if (const UTCSaveSubsystem* SaveSubsystem = GameInstance->GetSubsystem<UTCSaveSubsystem>())
		{
			SaveSeed = SaveSubsystem->GetSaveSeed();
		}
	}

	// 奇袭判定需要知道发起者属于哪一方（小队 PlayerIndex >= 0，敌方 < 0）
	const ITCCombatant* InitiatorCombatant = Cast<ITCCombatant>(Registry->FindCharacter(InitiatorId));
	const bool bInitiatorKnown = InitiatorCombatant != nullptr;
	const bool bInitiatorIsParty = InitiatorCombatant && InitiatorCombatant->GetAssignedPlayerIndex() >= 0;

	for (const FTCEntityId& EntityId : CombatantIds)
	{
		AActor* Actor = Registry->FindCharacter(EntityId);
		ITCCombatant* Combatant = Cast<ITCCombatant>(Actor);
		if (!Combatant)
		{
			continue;
		}

		const UTCAbilitySystemComponent* ASC = Registry->FindAbilitySystem(EntityId);
		const int32 DexMod = UTCRuleResolver::GetAbilityModifierFromASC(ASC, TCTags::Ability::Dexterity);
		const int32 InitBonus = ASC ? FMath::RoundToInt(ASC->GetNumericAttribute(UTCAttributeSet::GetInitiativeBonusAttribute())) : 0;

		const int64 Seed = FTCDeterministicRandom::DeriveSubSeed(
			FTCDeterministicRandom::MakeSeed(SaveSeed, EntityId.DeterministicGuid, FName(TEXT("Initiative"))),
			EntityId.Id);

		const int32 Roll = FTCDeterministicRandom::RollDie(20, Seed);

		FTCInitiativeEntry Entry;
		Entry.EntityId = EntityId;
		Entry.Initiative = Roll + DexMod + InitBonus;
		Entry.PlayerIndex = Combatant->GetAssignedPlayerIndex();
		Entry.bAlive = Combatant->IsCombatAlive();

		// 偷袭（5e Surprised）：只有「与发起者敌对的一方」首轮受惊并后置先攻。
		// 发起者的队友（同阵营）与发起者本人不受影响；发起者未知时不判任何一方受惊。
		const bool bSameSideAsInitiator = bInitiatorKnown && ((Entry.PlayerIndex >= 0) == bInitiatorIsParty);
		if (bIsAmbushSurprise && bInitiatorKnown && !(EntityId == InitiatorId) && !bSameSideAsInitiator)
		{
			Entry.bSurprised = true;
			Entry.Initiative += InitiativeSurprisedPenalty;
		}

		InitiativeOrder.Add(Entry);
	}

	InitiativeOrder.Sort([](const FTCInitiativeEntry& A, const FTCInitiativeEntry& B)
	{
		if (A.Initiative != B.Initiative)
		{
			return A.Initiative > B.Initiative;
		}
		return A.EntityId.Id.LexicalLess(B.EntityId.Id);
	});

	for (const FTCInitiativeEntry& Entry : InitiativeOrder)
	{
		UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] 先攻 %s = %d（受惊=%d，玩家=%d）"),
			*Entry.EntityId.ToString(), Entry.Initiative, Entry.bSurprised ? 1 : 0, Entry.PlayerIndex);
	}
}

int32 UTCTurnManagerSubsystem::FindEntryIndex(const FTCEntityId& EntityId) const
{
	for (int32 Index = 0; Index < InitiativeOrder.Num(); ++Index)
	{
		if (InitiativeOrder[Index].EntityId == EntityId)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

FTCEntityId UTCTurnManagerSubsystem::GetActiveEntityId() const
{
	return InitiativeOrder.IsValidIndex(ActiveIndex) ? InitiativeOrder[ActiveIndex].EntityId : FTCEntityId();
}

int32 UTCTurnManagerSubsystem::GetActivePlayerIndex() const
{
	return InitiativeOrder.IsValidIndex(ActiveIndex) ? InitiativeOrder[ActiveIndex].PlayerIndex : -1;
}

void UTCTurnManagerSubsystem::TickTurnEffects(ETCTurnTickPhase TickPhase, const FTCEntityId& EntityId)
{
	UWorld* World = GetWorld();
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	if (!Registry)
	{
		return;
	}

	for (const FTCInitiativeEntry& Entry : InitiativeOrder)
	{
		if (UTCAbilitySystemComponent* ASC = Registry->FindAbilitySystem(Entry.EntityId))
		{
			ASC->TickTurnEffects(TickPhase, EntityId);
		}
	}
}

void UTCTurnManagerSubsystem::BeginTurnAtIndex(int32 Index)
{
	if (!InitiativeOrder.IsValidIndex(Index))
	{
		return;
	}

	ActiveIndex = Index;
	FTCInitiativeEntry& Entry = InitiativeOrder[Index];

	// 新行动者：动作序号归零，保证每回合首动作的骰面可复现
	TurnActionSequence = 0;

	// 换装配额按回合重置；顺手清掉上一名行动者残留的移动/反应状态
	EquipInteractionsThisTurn.Reset();
	bActiveMoveInProgress = false;
	if (UWorld* BeginWorld = GetWorld())
	{
		BeginWorld->GetTimerManager().ClearTimer(DeadActiveTurnTimer);
	}
	if (bReactionPromptActive)
	{
		bReactionPromptActive = false;
		ReactionMoverId = FTCEntityId();
		ReactionReactors.Reset();
		OnReactionPrompt.Broadcast(false, FText::GetEmpty(), 0);
	}

	UWorld* World = GetWorld();
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;

	// 以实时存活状态为准：阵亡标记可能在本回合中途才同步（也被击杀、读档回滚等）
	if (Registry)
	{
		if (const AActor* AliveActor = Registry->FindCharacter(Entry.EntityId))
		{
			const ITCCombatant* AliveCombatant = Cast<ITCCombatant>(AliveActor);
			if (!AliveCombatant || !AliveCombatant->IsCombatAlive())
			{
				Entry.bAlive = false;
			}
		}
	}

	// 首轮受惊者跳过行动
	if (Entry.bSurprised && RoundNumber == 1)
	{
		UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] %s 受惊，跳过首轮"), *Entry.EntityId.ToString());
		AdvanceTurnLocked();
		return;
	}

	if (!Entry.bAlive)
	{
		UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] %s 已阵亡，跳过其回合"), *Entry.EntityId.ToString());
		AdvanceTurnLocked();
		return;
	}

	if (Registry)
	{
		if (UTCAbilitySystemComponent* ASC = Registry->FindAbilitySystem(Entry.EntityId))
		{
			ASC->RefreshTurnResources(false);
		}
	}

	TickTurnEffects(ETCTurnTickPhase::OnSourceTurnStart, Entry.EntityId);
	// 目标自己的回合开始也要结算：以 OnTargetTurnStart 登记的短时状态（如"直到自己下次行动"）在这里到期
	TickTurnEffects(ETCTurnTickPhase::OnTargetTurnStart, Entry.EntityId);
	ProcessStartOfTurnStatusEffects(Entry.EntityId);

	// 燃烧持续伤害可能让当前单位倒地/阵亡
	if (Registry)
	{
		if (const AActor* Actor = Registry->FindCharacter(Entry.EntityId))
		{
			const ITCCombatant* Combatant = Cast<ITCCombatant>(Actor);
			if (Combatant && !Combatant->IsCombatAlive())
			{
				Entry.bAlive = false;
				if (UTCGridSubsystem* Grid = World->GetSubsystem<UTCGridSubsystem>())
				{
					Grid->ClearOccupant(Entry.EntityId);
				}
				if (AreAllHostilesDefeated() || AreAllPartyDefeated())
				{
					EndCombat();
					return;
				}
				AdvanceTurnLocked();
				return;
			}
		}
	}

	ClearHoverPreview();

	UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] 第 %d 轮，%s 开始行动"), RoundNumber, *Entry.EntityId.ToString());
	OnTurnStarted.Broadcast(Entry.EntityId, RoundNumber);

	// 单人测试模式：自动将操控权切换到当前行动的己方角色，避免因小队编号不同卡死
	if (World && World->GetNetMode() == NM_Standalone && Entry.PlayerIndex >= 0 && Registry)
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			if (APawn* ActivePawn = Cast<APawn>(Registry->FindCharacter(Entry.EntityId)))
			{
				if (PC->GetPawn() != ActivePawn)
				{
					PC->Possess(ActivePawn);
				}
			}
		}
	}

	RefreshCombatGridVisuals();

	// 诊断（仅在 -TCTurnDiag 命令行开关下启用）：打印"当前所在格 + 可达规模 + 8 向邻格可用性 + 阻挡来源"，
	// 用于区分"移动范围被地形烘焙判死"与"占格/预算逻辑"两类问题（HUD 只显示绿格，无法自证）。
	if (Entry.PlayerIndex >= 0 && Registry && FParse::Param(FCommandLine::Get(), TEXT("TCTurnDiag")))
	{
		if (UTCGridSubsystem* Grid = World->GetSubsystem<UTCGridSubsystem>())
		{
			if (const AActor* Actor = Registry->FindCharacter(Entry.EntityId))
			{
				const FTCCellCoord SelfCell = Grid->WorldToCell(GetActorFootWorldPos(Actor));
				const UTCAttributeSet* Attrs = Registry->FindAttributeSet(Entry.EntityId);
				const int32 Budget = Attrs ? FMath::RoundToInt(Attrs->GetMovementBudgetUnits()) : 0;
				FTCGridPathFilter Filter;
				Filter.IgnoredEntities.Add(Entry.EntityId);
				const TArray<FTCReachableCellInfo> Reachable = Grid->QueryReachableCells(SelfCell, Budget, Filter);

				UE_LOG(LogTCCombat, Log, TEXT("[TurnDiag] %s 位于 %s，预算 %d，可达 %d 格（含自身）"),
					*Entry.EntityId.ToString(), *SelfCell.ToString(), Budget, Reachable.Num());

				TArray<FTCGridNeighbor> Neighbors;
				Grid->GetNeighbors(SelfCell, Neighbors);
				for (const FTCGridNeighbor& Neighbor : Neighbors)
				{
					const FTCGridCellData* Cell = Grid->GetCell(Neighbor.Coord);
					UE_LOG(LogTCCombat, Log, TEXT("[TurnDiag]   邻格 %s walkable=%d occupant=%s 代价=%d"),
						*Neighbor.Coord.ToString(),
						(Cell && Cell->bWalkable) ? 1 : 0,
						(Cell && Cell->OccupantId.IsValid()) ? *Cell->OccupantId.ToString() : TEXT("无"),
						Neighbor.CostUnits + Neighbor.ClimbBonus);

					// 不可走且无占格 → 说明是烘焙期 IsCellBlockedByObstacle 判死的，这里反查到底是哪个 Actor
					if (Cell && !Cell->bWalkable)
					{
						TArray<FOverlapResult> Overlaps;
						FCollisionQueryParams ProbeParams(SCENE_QUERY_STAT(TCDiagCellBlock), false);
						const FCollisionShape ProbeShape = FCollisionShape::MakeBox(FVector(
							TCGridConstants::CellSizeCm * 0.4f,
							TCGridConstants::CellSizeCm * 0.4f,
							90.f));
						World->OverlapMultiByChannel(Overlaps, Cell->Center + FVector(0.f, 0.f, 95.f),
							FQuat::Identity, ECC_WorldStatic, ProbeShape, ProbeParams);

						TArray<FString> ActorNames;
						for (const FOverlapResult& Overlap : Overlaps)
						{
							if (const AActor* Blocker = Overlap.GetActor())
							{
								ActorNames.AddUnique(GetNameSafe(Blocker));
							}
						}
						UE_LOG(LogTCCombat, Log, TEXT("[TurnDiag]     阻挡来源(%d)：%s"),
							Overlaps.Num(), *FString::Join(ActorNames, TEXT(", ")));
					}
				}
			}
		}
	}

	// AI 回合：交给 AI 组件自行结束回合
	if (Entry.PlayerIndex < 0 && Registry)
	{
		if (AActor* Actor = Registry->FindCharacter(Entry.EntityId))
		{
			if (UTCCombatAIComponent* AIComponent = Actor->FindComponentByClass<UTCCombatAIComponent>())
			{
				AIComponent->BeginAITurn(Entry.EntityId);
			}
		}
	}
}

void UTCTurnManagerSubsystem::AdvanceTurn()
{
	// 防重入：AI 结束回合与玩家/调试推进可能同帧触发，重复推进会让"剩余轮数"被多扣一次。
	// 跳过受惊/阵亡单位需要在外层持锁期间继续推进，故走无锁的 AdvanceTurnLocked。
	if (bAdvancingTurn)
	{
		return;
	}

	TGuardValue<bool> TurnGuard(bAdvancingTurn, true);
	if (UWorld* GuardWorld = GetWorld())
	{
		// 正在推进：取消"当前行动者阵亡后下一帧推进"的兜底，避免同一回合被推进两次
		GuardWorld->GetTimerManager().ClearTimer(DeadActiveTurnTimer);
	}
	AdvanceTurnLocked();
}

void UTCTurnManagerSubsystem::AdvanceTurnLocked()
{
	if (!IsInCombat() || !InitiativeOrder.IsValidIndex(ActiveIndex))
	{
		return;
	}

	const FTCEntityId EndingEntity = InitiativeOrder[ActiveIndex].EntityId;
	TickTurnEffects(ETCTurnTickPhase::OnSourceTurnEnd, EndingEntity);
	// 关键补漏：Shove/Prone 等以 OnTargetTurnEnd 登记，旧实现从不分发该相位，导致倒地永久挂载
	TickTurnEffects(ETCTurnTickPhase::OnTargetTurnEnd, EndingEntity);
	OnTurnEnded.Broadcast(EndingEntity);

	if (AreAllHostilesDefeated() || AreAllPartyDefeated())
	{
		EndCombat();
		return;
	}

	int32 NextIndex = ActiveIndex + 1;
	if (NextIndex >= InitiativeOrder.Num())
	{
		NextIndex = 0;
		RoundNumber += 1;
		TickTurnEffects(ETCTurnTickPhase::OnRoundStart, FTCEntityId());
	}

	BeginTurnAtIndex(NextIndex);
}

void UTCTurnManagerSubsystem::ForceEndActiveTurn()
{
	AdvanceTurn();
}

void UTCTurnManagerSubsystem::AbortCombat()
{
	if (!IsInCombat())
	{
		return;
	}

	UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] 中止当前战斗（先攻队列与回合内状态全部清空）"));
	EndCombat();
}

void UTCTurnManagerSubsystem::HandleWorldEventCombat(const FTCWorldEvent& Event)
{
	if (Event.EventTag == TCTags::WorldEvent::EntityDied)
	{
		SyncCombatantAlive(Event.TargetId.IsValid() ? Event.TargetId : Event.InstigatorId);
	}
}

void UTCTurnManagerSubsystem::SyncCombatantAlive(const FTCEntityId& EntityId)
{
	if (!IsInCombat() || !EntityId.IsValid())
	{
		return;
	}

	const int32 Index = FindEntryIndex(EntityId);
	if (Index == INDEX_NONE)
	{
		return;
	}

	UWorld* World = GetWorld();
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	if (!World || !Registry)
	{
		return;
	}

	const ITCCombatant* Combatant = Cast<ITCCombatant>(Registry->FindCharacter(EntityId));
	const bool bAliveNow = Combatant && Combatant->IsCombatAlive();
	if (InitiativeOrder[Index].bAlive == bAliveNow)
	{
		return;
	}

	InitiativeOrder[Index].bAlive = bAliveNow;
	UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] 参战单位 %s 存活标记同步为 %d"),
		*EntityId.ToString(), bAliveNow ? 1 : 0);

	if (bAliveNow)
	{
		return; // 复活/读档回滚：不需要推进回合
	}

	if (UTCGridSubsystem* Grid = World->GetSubsystem<UTCGridSubsystem>())
	{
		Grid->ClearOccupant(EntityId);
	}

	// 阵亡事件统一延后一帧处理：等当前伤害结算栈退出后，再判断战斗是否结束 / 是否需要推进回合。
	// 移动在途（被借机攻击打死）的情况交给 ResumeMoverAfterReaction，避免双重推进。
	if (Index == ActiveIndex && bActiveMoveInProgress)
	{
		return;
	}
	World->GetTimerManager().SetTimer(DeadActiveTurnTimer, this, &UTCTurnManagerSubsystem::OnCombatantDeathDeferred, 0.f, false);
}

void UTCTurnManagerSubsystem::OnCombatantDeathDeferred()
{
	if (!IsInCombat())
	{
		return;
	}

	// 非当前行动者阵亡也可能直接终结战斗（油桶爆炸 / 燃烧等来源没有统一的"动作结束"收尾）
	if (AreAllHostilesDefeated() || AreAllPartyDefeated())
	{
		EndCombat();
		return;
	}

	// 当前行动者阵亡：结束其回合（若回合已在此之前被推进，这里不会命中）
	if (InitiativeOrder.IsValidIndex(ActiveIndex) && !InitiativeOrder[ActiveIndex].bAlive)
	{
		AdvanceTurn();
	}
}

bool UTCTurnManagerSubsystem::TryConsumeEquipInteraction(const FTCEntityId& EntityId)
{
	if (!IsInCombat())
	{
		return true; // 战外换装不受限
	}

	int32& Used = EquipInteractionsThisTurn.FindOrAdd(EntityId.Id);
	if (Used >= 1)
	{
		EmitFeedback(NSLOCTEXT("TC", "EquipInteractionUsed", "本回合的换装次数已用完（每回合 1 次）"), true);
		return false;
	}

	++Used;
	return true;
}

bool UTCTurnManagerSubsystem::CancelActiveMove(int32 CallerPlayerIndex)
{
	UWorld* World = GetWorld();
	if (!World || !IsInCombat() || !InitiativeOrder.IsValidIndex(ActiveIndex))
	{
		return false;
	}

	const FTCInitiativeEntry& Entry = InitiativeOrder[ActiveIndex];
	if (Entry.PlayerIndex >= 0 && Entry.PlayerIndex != CallerPlayerIndex
		&& !(World->GetNetMode() == NM_Standalone && CallerPlayerIndex == 0))
	{
		return false;
	}

	UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	UTCGridSubsystem* Grid = World->GetSubsystem<UTCGridSubsystem>();
	AActor* Actor = Registry ? Registry->FindCharacter(Entry.EntityId) : nullptr;
	UTCAttributeSet* Attrs = Registry ? Registry->FindAttributeSet(Entry.EntityId) : nullptr;
	UTCCombatMovementComponent* Movement = Actor ? Actor->FindComponentByClass<UTCCombatMovementComponent>() : nullptr;
	if (!Actor || !Attrs || !Grid || !Movement || !Movement->IsBusy())
	{
		return false;
	}

	float HalfHeight = 96.f;
	if (const ACharacter* Character = Cast<ACharacter>(Actor))
	{
		HalfHeight = Character->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	}

	const FTCCellCoord ToCell = ActiveMoveToCell;
	const FTCCellCoord FromCell = ActiveMoveFromCell;

	Movement->StopMovement();
	bActiveMoveInProgress = false;

	const FVector Foot = Actor->GetActorLocation() - FVector(0.f, 0.f, HalfHeight);
	const FTCCellCoord CurrentCell = Grid->WorldToCell(Foot);

	// 占格从"原目标格"退回到实际所在格，避免角色停在半路却锁着终点格
	if (ToCell.IsValid() && CurrentCell.IsValid() && !(ToCell == CurrentCell))
	{
		Grid->MoveOccupant(Entry.EntityId, ToCell, CurrentCell);
	}

	// 退还"没走完"的预算：从当前格到原目标格的路径代价
	if (CurrentCell.IsValid() && ToCell.IsValid() && !(CurrentCell == ToCell))
	{
		FTCGridPathFilter Filter;
		Filter.IgnoredEntities.Add(Entry.EntityId);
		const FTCGridPathResult Remain = Grid->FindPath(CurrentCell, ToCell, 0, Filter);
		if (Remain.bSuccess && Remain.TotalCostUnits > 0)
		{
			Attrs->SetMovementBudgetUnits(Attrs->GetMovementBudgetUnits() + static_cast<float>(Remain.TotalCostUnits));
		}
	}

	// 精确落回格心：否则会停在两格之间，下一次移动的起点判定会漂
	if (CurrentCell.IsValid())
	{
		Movement->StartSnapTo(Grid->CellToWorld(CurrentCell) + FVector(0.f, 0.f, HalfHeight), 0.12f);
	}

	UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] %s 移动被打断：%s -> %s（退回预算），当前格 %s"),
		*Entry.EntityId.ToString(), *FromCell.ToString(), *ToCell.ToString(), *CurrentCell.ToString());

	EmitFeedback(NSLOCTEXT("TC", "MoveCancelled", "已停下，未走完的移动力已退回"), false);
	RefreshCombatGridVisuals();
	return true;
}

bool UTCTurnManagerSubsystem::RequestEndTurn(int32 CallerPlayerIndex)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Client)
	{
		return false;
	}

	if (!InitiativeOrder.IsValidIndex(ActiveIndex))
	{
		return false;
	}

	const FTCInitiativeEntry& ActiveEntry = InitiativeOrder[ActiveIndex];
	const bool bStandalonePartyControl = (World->GetNetMode() == NM_Standalone && CallerPlayerIndex == 0 && ActiveEntry.PlayerIndex >= 0);
	if (ActiveEntry.PlayerIndex != CallerPlayerIndex && !bStandalonePartyControl)
	{
		UE_LOG(LogTCCombat, Warning, TEXT("[TurnManager] 越权结束回合：玩家 %d 非当前行动者"), CallerPlayerIndex);
		return false;
	}

	AdvanceTurn();
	return true;
}

FName UTCTurnManagerSubsystem::MakeTurnActionContext(FName AbilityId)
{
	++TurnActionSequence;
	return FName(*FString::Printf(TEXT("R%d:S%d:%s"), RoundNumber, TurnActionSequence, *AbilityId.ToString()));
}

void UTCTurnManagerSubsystem::HandleWorldEventFeedback(const FTCWorldEvent& Event)
{
	// 表现层是纯客户端产物：无头/探针/服务端专用世界直接跳过，避免无谓 Actor 生成
	if (!TCCombatVFX::IsEnabled(this))
	{
		return;
	}

	const bool bHit = (Event.EventTag == TCTags::Cue::CombatHit);
	const bool bMiss = (Event.EventTag == TCTags::Cue::CombatMiss);
	const bool bHeal = (Event.EventTag == TCTags::Cue::CombatHeal);
	if (!bHit && !bMiss && !bHeal)
	{
		return;
	}

	// 烈火瓶的命中由落点爆炸统一表现，避免同点叠两层
	if (bHit && Event.PayloadName == FName(TEXT("AlchemistFire_1d6")))
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	AActor* TargetActor = Registry ? Registry->FindCharacter(Event.TargetId) : nullptr;
	AActor* SourceActor = Registry ? Registry->FindCharacter(Event.InstigatorId) : nullptr;
	if (!TargetActor)
	{
		return;
	}

	// 命中点：目标胸腹、略偏向来袭方向，避免火花正好长在胶囊轴心上
	const FVector TargetLoc = TargetActor->GetActorLocation();
	FVector HitPoint = TargetLoc + FVector(0.f, 0.f, 20.f);
	FVector AwayFromSource = TargetLoc - (SourceActor ? SourceActor->GetActorLocation() : TargetLoc);
	AwayFromSource.Z = 0.f;
	if (!AwayFromSource.IsNearlyZero())
	{
		HitPoint += AwayFromSource.GetSafeNormal() * 26.f;
	}

	const bool bCritical = Event.PayloadName.ToString().StartsWith(TEXT("CRIT_"));
	const int32 Amount = Event.PayloadInt;

	// 表现三段式的第二段：挥击动画先走 0.16s，再把"打到"的结果放出来
	TWeakObjectPtr<UTCTurnManagerSubsystem> WeakThis(this);
	TWeakObjectPtr<AActor> WeakTarget(TargetActor);
	TWeakObjectPtr<AActor> WeakSource(SourceActor);

	FTimerHandle ImpactTimer;
	World->GetTimerManager().SetTimer(ImpactTimer,
		[WeakThis, WeakTarget, WeakSource, HitPoint, bHit, bMiss, bHeal, bCritical, Amount]()
		{
			UTCTurnManagerSubsystem* Self = WeakThis.Get();
			AActor* Target = WeakTarget.Get();
			AActor* Source = WeakSource.Get();
			if (!Self || !Target)
			{
				return;
			}

			if (bHeal)
			{
				TCCombatVFX::PlayHeal(Self, HitPoint);
				ATCFloatingCombatText::Spawn(Self, HitPoint + FVector(0.f, 0.f, 78.f),
					FText::FromString(FString::Printf(TEXT("+%d"), Amount)),
					FLinearColor(0.42f, 1.f, 0.58f, 1.f), 30, 1.0f);
				Self->OnCombatImpact.Broadcast(HitPoint, false, true);
				return;
			}

			if (bMiss)
			{
				TCCombatVFX::PlayMiss(Self, HitPoint);
				ATCFloatingCombatText::Spawn(Self, HitPoint + FVector(0.f, 0.f, 78.f),
					NSLOCTEXT("TC", "FloatMiss", "未命中"),
					FLinearColor(0.62f, 0.66f, 0.74f, 1.f), 26, 0.85f);
				Self->OnCombatImpact.Broadcast(HitPoint, false, false);
				return;
			}

			TCCombatVFX::PlayMeleeImpact(Self, HitPoint, bCritical);
			ATCFloatingCombatText::Spawn(Self, HitPoint + FVector(0.f, 0.f, 78.f),
				FText::FromString(bCritical
					? FString::Printf(TEXT("★ -%d"), Amount)
					: FString::Printf(TEXT("-%d"), Amount)),
				bCritical ? FLinearColor(1.f, 0.55f, 0.16f, 1.f) : FLinearColor(1.f, 0.88f, 0.72f, 1.f),
				bCritical ? 46 : 32, bCritical ? 1.1f : 0.9f);

			Self->OnCombatImpact.Broadcast(HitPoint, bCritical, false);

			// 局部顿帧：只压攻守双方的 CustomTimeDilation，不动全局时间与 HUD 计时
			AActor* Victims[] = { Source, Target };
			for (AActor* Victim : Victims)
			{
				if (Victim)
				{
					Victim->CustomTimeDilation = 0.06f;
				}
			}
			if (UWorld* W = Self->GetWorld())
			{
				TWeakObjectPtr<AActor> WeakA(Source);
				TWeakObjectPtr<AActor> WeakB(Target);
				FTimerHandle RestoreTimer;
				W->GetTimerManager().SetTimer(RestoreTimer, [WeakA, WeakB]()
				{
					if (AActor* A = WeakA.Get())
					{
						A->CustomTimeDilation = 1.f;
					}
					if (AActor* B = WeakB.Get())
					{
						B->CustomTimeDilation = 1.f;
					}
				}, bCritical ? 0.09f : 0.06f, false);
			}
		}, 0.16f, false);
}

bool UTCTurnManagerSubsystem::TryHandleMoveProposal(const FTCCombatActionProposal& Proposal, const FTCInitiativeEntry& Entry)
{
	UWorld* World = GetWorld();
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	ITCGridQueryService* Grid = TCGetGridQueryService(this);
	if (!Registry || !Grid)
	{
		return false;
	}

	AActor* Actor = Registry->FindCharacter(Entry.EntityId);
	UTCAbilitySystemComponent* ASC = Registry->FindAbilitySystem(Entry.EntityId);
	UTCAttributeSet* Attributes = Registry->FindAttributeSet(Entry.EntityId);
	if (!Actor || !Attributes)
	{
		return false;
	}

	float HalfHeight = 96.f;
	if (const ACharacter* Character = Cast<ACharacter>(Actor))
	{
		HalfHeight = Character->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	}

	const FVector FootLocation = Actor->GetActorLocation() - FVector(0.f, 0.f, HalfHeight);
	const FTCCellCoord FromCell = Grid->WorldToCell(FootLocation);
	if (!FromCell.IsValid())
	{
		UE_LOG(LogTCCombat, Warning, TEXT("[TurnManager] %s 不在网格内，无法移动"), *Entry.EntityId.ToString());
		return false;
	}

	const int32 Budget = FMath::RoundToInt(Attributes->GetMovementBudgetUnits());

	FTCGridPathFilter Filter;
	Filter.IgnoredEntities.Add(Entry.EntityId);

	const FTCGridPathResult PathResult = Grid->FindPath(FromCell, Proposal.TargetCell, Budget, Filter);
	if (!PathResult.bSuccess || PathResult.Path.Num() < 2)
	{
		const bool bOutOfBudget = (Budget <= 0);
		EmitFeedback(bOutOfBudget
			? NSLOCTEXT("TC", "NoMoveBudget", "移动力已用尽，结束回合后恢复")
			: NSLOCTEXT("TC", "NoPath", "目标格超出移动范围或被阻挡"), true);
		UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] 移动提案被拒：%s -> %s 无合法路径（预算 %d）"),
			*FromCell.ToString(), *Proposal.TargetCell.ToString(), Budget);

		// 诊断：区分"格不存在 / 不可行走 / 被实体占格 / 预算不足 / 真的绕不过去"，
		// 否则前端只能看到笼统的"被阻挡"，无法定位是地形烘焙还是占格逻辑的问题。
		if (UTCGridSubsystem* GridSubsystem = World->GetSubsystem<UTCGridSubsystem>())
		{
			if (const FTCGridCellData* TargetData = GridSubsystem->GetCell(Proposal.TargetCell))
			{
				UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] 目标格诊断：walkable=%d difficult=%d occupant=%s floorZ=%.1f"),
					TargetData->bWalkable ? 1 : 0, TargetData->bDifficultTerrain ? 1 : 0,
					*TargetData->OccupantId.ToString(), TargetData->FloorZ);
			}
			else
			{
				UE_LOG(LogTCCombat, Warning, TEXT("[TurnManager] 目标格诊断：网格中不存在该单元（坐标越界或未烘焙）"));
			}

			FTCGridPathFilter ProbeFilter = Filter;
			const TArray<FTCReachableCellInfo> Reachable = Grid->QueryReachableCells(FromCell, Budget, ProbeFilter);
			UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] 可达诊断：从 %s 起 Budget=%d 共 %d 格可达（含起点）"),
				*FromCell.ToString(), Budget, Reachable.Num());

			const FTCGridPathResult ProbePath = Grid->FindPath(FromCell, Proposal.TargetCell, 0, ProbeFilter);
			UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] 无预算上限寻路：%s（路径段数 %d，代价 %d）"),
				ProbePath.bSuccess ? TEXT("通") : TEXT("不通"), ProbePath.Path.Num(), ProbePath.TotalCostUnits);
		}
		return false;
	}

	TArray<FVector> Waypoints;
	TArray<FTCCellCoord> PathCells;
	for (int32 Index = 1; Index < PathResult.Path.Num(); ++Index)
	{
		PathCells.Add(PathResult.Path[Index]);
		Waypoints.Add(Grid->CellToWorld(PathResult.Path[Index]) + FVector(0.f, 0.f, HalfHeight));
	}

	TArray<FTCCellCoord> OpportunityCells = FindThreateningCellsForPath(Entry.EntityId, Actor, PathResult.Path);

	UTCCombatMovementComponent* Movement = Actor->FindComponentByClass<UTCCombatMovementComponent>();
	if (!Movement)
	{
		return false;
	}

	Movement->OnReactionWindow.RemoveAll(this);
	Movement->OnReactionWindow.AddUObject(this, &UTCTurnManagerSubsystem::HandleReactionWindow, Entry.EntityId);

	Movement->OnPathFinished.RemoveAll(this);
	Movement->OnPathFinished.AddWeakLambda(this, [this](bool /*bCompleted*/)
	{
		bActiveMoveInProgress = false;
		// 移动力已扣减：刷新可达范围/所在格高亮，避免走完后仍显示移动前的绿格
		RefreshCombatGridVisuals();
	});

	// 我方移动时反应者是 AI，照旧 0.35s 自动结算；敌方移动时反应者是我方，给足 1.4s 决策窗
	Movement->ReactionWindowSeconds = (Entry.PlayerIndex >= 0) ? 0.35f : 1.4f;

	const float SpeedCmPerSec = 300.f;
	Movement->StartPathMove(PathResult.Path, OpportunityCells, Waypoints, SpeedCmPerSec);

	bActiveMoveInProgress = true;
	ActiveMoveEntity = Entry.EntityId;
	ActiveMoveFromCell = FromCell;
	ActiveMoveToCell = Proposal.TargetCell;

	if (UTCGridSubsystem* GridSubsystem = World->GetSubsystem<UTCGridSubsystem>())
	{
		GridSubsystem->MoveOccupant(Entry.EntityId, FromCell, Proposal.TargetCell);
	}

	Attributes->SetMovementBudgetUnits(FMath::Max(0.f, static_cast<float>(Budget - PathResult.TotalCostUnits)));
	ClearHoverPreview();

	UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] %s 移动 %s -> %s（%d 段，消耗 %d）"),
		*Entry.EntityId.ToString(), *FromCell.ToString(), *Proposal.TargetCell.ToString(),
		PathCells.Num(), PathResult.TotalCostUnits);

	(void)ASC;
	return true;
}

TArray<FTCCellCoord> UTCTurnManagerSubsystem::FindThreateningCellsForPath(const FTCEntityId& MoverId, const AActor* MoverActor, const TArray<FTCCellCoord>& Path) const
{
	TArray<FTCCellCoord> OpportunityCells;
	if (!MoverActor || Path.Num() < 2)
	{
		return OpportunityCells;
	}

	UWorld* World = GetWorld();
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	ITCGridQueryService* Grid = TCGetGridQueryService(this);
	if (!Registry || !Grid)
	{
		return OpportunityCells;
	}

	const UTCAbilitySystemComponent* ASC = Registry->FindAbilitySystem(MoverId);
	if (ASC && (ASC->HasMatchingGameplayTag(TCTags::Action::Disengage) || ASC->HasMatchingGameplayTag(TCTags::State::Disengaged)))
	{
		return OpportunityCells;
	}

	const ITCCombatant* SelfCombatant = Cast<ITCCombatant>(MoverActor);
	if (!SelfCombatant)
	{
		return OpportunityCells;
	}

	for (const FTCInitiativeEntry& Other : InitiativeOrder)
	{
		if (Other.EntityId == MoverId || !Other.bAlive)
		{
			continue;
		}

		AActor* OtherActor = Registry->FindCharacter(Other.EntityId);
		const ITCCombatant* OtherCombatant = Cast<ITCCombatant>(OtherActor);
		const UTCAbilitySystemComponent* OtherASC = Registry->FindAbilitySystem(Other.EntityId);
		const UTCAttributeSet* OtherAttrs = Registry->FindAttributeSet(Other.EntityId);
		if (!OtherActor || !OtherCombatant || OtherCombatant->GetFactionTag() == SelfCombatant->GetFactionTag())
		{
			continue;
		}

		if (!OtherCombatant->IsCombatAlive() || !OtherAttrs || OtherAttrs->GetReactionPoints() < 1.f)
		{
			continue;
		}

		if (OtherASC && (OtherASC->HasMatchingGameplayTag(TCTags::State::Incapacitated) || OtherASC->HasMatchingGameplayTag(TCTags::State::Stunned)))
		{
			continue;
		}

		const FTCCellCoord ThreatCell = Grid->WorldToCell(GetActorFootWorldPos(OtherActor));
		for (int32 StepIdx = 1; StepIdx < Path.Num(); ++StepIdx)
		{
			const FTCCellCoord& PrevCell = Path[StepIdx - 1];
			const FTCCellCoord& NextCell = Path[StepIdx];
			const int32 PrevCheb = GetGridChebyshev(PrevCell, ThreatCell);
			const int32 NextCheb = GetGridChebyshev(NextCell, ThreatCell);
			if (PrevCheb <= 1 && NextCheb > 1 && !OpportunityCells.Contains(NextCell))
			{
				OpportunityCells.Add(NextCell);
			}
		}
	}

	return OpportunityCells;
}

bool UTCTurnManagerSubsystem::TryHandleAttackProposal(const FTCCombatActionProposal& Proposal, const FTCInitiativeEntry& Entry)
{
	UWorld* World = GetWorld();
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	if (!Registry)
	{
		return false;
	}

	UTCAbilitySystemComponent* ASC = Registry->FindAbilitySystem(Entry.EntityId);
	UTCAttributeSet* Attributes = Registry->FindAttributeSet(Entry.EntityId);
	AActor* SourceActor = Registry->FindCharacter(Entry.EntityId);
	if (!ASC || !Attributes || !SourceActor)
	{
		return false;
	}

	if (Attributes->GetActionPoints() < 1.f)
	{
		EmitFeedback(NSLOCTEXT("TC", "NoActionPoint", "行动点已用尽，结束回合后恢复"), true);
		UE_LOG(LogTCCombat, Warning, TEXT("[TurnManager] 攻击被拒：%s 行动已耗尽"), *Entry.EntityId.ToString());
		return false;
	}

	if (!Proposal.TargetEntityId.IsValid())
	{
		EmitFeedback(NSLOCTEXT("TC", "NoAttackTarget", "没有选中攻击目标"), true);
		UE_LOG(LogTCCombat, Warning, TEXT("[TurnManager] 攻击被拒：未指定目标"));
		return false;
	}

	// 预先按统一规则校验触及与 LOS，避免能力中止后白白扣掉行动点
	const FTCCombatHoverPreview Check = PreviewCombatTarget(Entry.EntityId, Proposal.AbilityId, Proposal.TargetEntityId, Proposal.TargetCell);
	if (!Check.bExecutable)
	{
		EmitFeedback(Check.BlockedReason.IsEmpty() ? NSLOCTEXT("TC", "AttackIllegal", "无法攻击该目标") : Check.BlockedReason, true);
		return false;
	}

	// 服务端权威：把目标与技能 ID 塞进 ASC，由 ServerOnly 能力走 ExecCalc 结算
	ASC->SetPendingCombatTarget(Proposal.TargetEntityId);
	ASC->SetPendingCombatAbilityId(Proposal.AbilityId);
	// 确定性上下文：本回合第 N 次动作 + 技能名，替代时间派生（docs/03 §5）
	ASC->SetPendingActionContext(MakeTurnActionContext(Proposal.AbilityId));
	const bool bActivated = ASC->TryActivateAbilityByClass(UTCGameplayAbility_Attack::StaticClass());
	ASC->ClearPendingCombatTarget();

	if (!bActivated)
	{
		UE_LOG(LogTCCombat, Warning, TEXT("[TurnManager] 攻击能力激活失败：%s -> %s"),
			*Entry.EntityId.ToString(), *Proposal.TargetEntityId.ToString());
		return false;
	}

	Attributes->SetActionPoints(0.f);
	UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] %s 使用 %s 攻击 %s（行动已消耗）"),
		*Entry.EntityId.ToString(), *Proposal.AbilityId.ToString(), *Proposal.TargetEntityId.ToString());

	if (AActor* TargetActor = Registry->FindCharacter(Proposal.TargetEntityId))
	{
		// 近战不再画调试连线（火花落在命中帧）；远程补一支可见的弩矢，飞行 0.12s 后命中
		if (Proposal.AbilityId == FName(TEXT("RangedAttack")))
		{
			TCCombatVFX::PlayRangedBolt(this,
				SourceActor->GetActorLocation() + FVector(0.f, 0.f, 60.f),
				TargetActor->GetActorLocation() + FVector(0.f, 0.f, 20.f), false);
		}

		const ITCCombatant* TargetCombatant = Cast<ITCCombatant>(TargetActor);
		if (TargetCombatant && !TargetCombatant->IsCombatAlive())
		{
			if (UTCGridSubsystem* GridSubsystem = World->GetSubsystem<UTCGridSubsystem>())
			{
				GridSubsystem->ClearOccupant(Proposal.TargetEntityId);
			}
		}
	}

	ClearHoverPreview();

	if (AreAllHostilesDefeated() || AreAllPartyDefeated())
	{
		EndCombat();
	}
	return true;
}

bool UTCTurnManagerSubsystem::TryHandleSpellOrUtilityProposal(const FTCCombatActionProposal& Proposal, const FTCInitiativeEntry& Entry)
{
	UWorld* World = GetWorld();
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	UTCWorldLedgerSubsystem* Ledger = World ? World->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr;
	ITCGridQueryService* Grid = TCGetGridQueryService(this);
	if (!World || !Registry)
	{
		return false;
	}

	AActor* SourceActor = Registry->FindCharacter(Entry.EntityId);
	UTCAbilitySystemComponent* SourceASC = Registry->FindAbilitySystem(Entry.EntityId);
	UTCAttributeSet* SourceAttrs = Registry->FindAttributeSet(Entry.EntityId);
	const FTCCombatActionDef* ActionDef = UTCCombatActionCatalog::FindActionDef(Proposal.AbilityId);
	if (!SourceActor || !SourceASC || !SourceAttrs || !ActionDef)
	{
		EmitFeedback(NSLOCTEXT("TC", "UnknownSkill", "未知的战斗动作"), true);
		return false;
	}

	// 1) 资源校验
	if (ActionDef->CostType == ETCActionCostType::Action && SourceAttrs->GetActionPoints() < 1.f)
	{
		EmitFeedback(NSLOCTEXT("TC", "NoActionPoint", "主行动点已用尽，结束回合后恢复"), true);
		return false;
	}
	if (ActionDef->CostType == ETCActionCostType::BonusAction && SourceAttrs->GetBonusActionPoints() < 1.f)
	{
		EmitFeedback(NSLOCTEXT("TC", "NoBonusActionPoint", "附赠动作已用尽，结束回合后恢复"), true);
		return false;
	}
	if (ActionDef->SpellLevel == 1 && SourceAttrs->GetSpellSlot_Lv1() < 1.f)
	{
		EmitFeedback(NSLOCTEXT("TC", "NoSpellSlot1", "一环法术位已耗尽"), true);
		return false;
	}
	if (!ActionDef->RequiredItemId.IsNone())
	{
		const int32 Count = Ledger ? Ledger->GetItemCount(FName(TEXT("Player_Inventory")), ActionDef->RequiredItemId) : 0;
		if (Count <= 0)
		{
			EmitFeedback(FText::Format(NSLOCTEXT("TC", "MissingConsumable", "背包中没有足够的 {0}"),
				FText::FromString(UTCItemCatalog::GetItemDisplayName(ActionDef->RequiredItemId))), true);
			return false;
		}
	}

	auto ConsumeActionCost = [SourceAttrs, ActionDef, Ledger]()
	{
		if (ActionDef->CostType == ETCActionCostType::Action)
		{
			SourceAttrs->SetActionPoints(0.f);
		}
		else if (ActionDef->CostType == ETCActionCostType::BonusAction)
		{
			SourceAttrs->SetBonusActionPoints(0.f);
		}
		if (ActionDef->SpellLevel == 1)
		{
			SourceAttrs->SetSpellSlot_Lv1(FMath::Max(0.f, SourceAttrs->GetSpellSlot_Lv1() - 1.f));
		}
		if (!ActionDef->RequiredItemId.IsNone() && Ledger)
		{
			Ledger->ConsumeItem(FName(TEXT("Player_Inventory")), ActionDef->RequiredItemId, 1);
		}
	};

	int64 SaveSeed = 0;
	if (const UGameInstance* GI = World->GetGameInstance())
	{
		if (const UTCSaveSubsystem* SaveSub = GI->GetSubsystem<UTCSaveSubsystem>())
		{
			SaveSeed = SaveSub->GetSaveSeed();
		}
	}
	// 确定性口径：种子只吃「存档种子 + 回合 + 本回合动作序号 + 技能」，不再混入 TimeSeconds，
	// 否则同档同回合重复读档会得到不同骰面，反 S/L 承诺失效（docs/03 §5）。
	// 动作序号只在提案**通过全部校验、真正开始结算**时才推进：被拒绝的提案（超程 / 无目标 / 越权）
	// 不得改变后续动作的骰面，否则读档后先提交一个必被拒的法术就能免费重掷。
	int64 ResolvedActionSeed = 0;
	auto ResolveActionSeed = [&]()
	{
		if (ResolvedActionSeed == 0)
		{
			const FName ActionContext = MakeTurnActionContext(Proposal.AbilityId);
			ResolvedActionSeed = FTCDeterministicRandom::MakeSeed(
				SaveSeed, Entry.EntityId.DeterministicGuid, ActionContext);
			if (ResolvedActionSeed == 0)
			{
				ResolvedActionSeed = 1; // 哈希恰为 0 时也要保持"已解析"标记有效
			}
		}
		return ResolvedActionSeed;
	};

	// 2) 自我辅助动作：Dash / Disengage / Dodge / UsePotion
	if (Proposal.AbilityId == FName(TEXT("Dash")))
	{
		ConsumeActionCost();
		const float ExtraMove = FMath::Max(30.f, SourceAttrs->GetMaxMovementUnits());
		SourceAttrs->SetMovementBudgetUnits(SourceAttrs->GetMovementBudgetUnits() + ExtraMove);
		EmitFeedback(NSLOCTEXT("TC", "DashSuccess", "疾走：本回合移动力已增加 +30ft"), false);
		RefreshCombatGridVisuals();
		return true;
	}

	if (Proposal.AbilityId == FName(TEXT("Disengage")))
	{
		ConsumeActionCost();
		const FGameplayEffectContextHandle Ctx = SourceASC->MakeEffectContext();
		const FActiveGameplayEffectHandle Handle = SourceASC->ApplyGameplayEffectToSelf(
			UTCGE_Action_Disengage::StaticClass()->GetDefaultObject<UGameplayEffect>(), 1.f, Ctx);
		if (Handle.IsValid())
		{
			FTCTurnEffectSpec Spec;
			Spec.InstanceId = FGuid::NewGuid();
			Spec.StatusId = FName(TEXT("Disengaged"));
			Spec.ConditionTag = TCTags::State::Disengaged;
			Spec.SourceId = Entry.EntityId;
			Spec.TargetId = Entry.EntityId;
			Spec.RemainingRounds = 1;
			Spec.TickPhase = ETCTurnTickPhase::OnSourceTurnStart;
			SourceASC->RegisterTurnEffect(Spec, Handle);
		}
		EmitFeedback(NSLOCTEXT("TC", "DisengageSuccess", "撤离：本回合移动不会触发借机攻击"), false);
		RefreshCombatGridVisuals();
		return true;
	}

	if (Proposal.AbilityId == FName(TEXT("Dodge")))
	{
		ConsumeActionCost();
		const FGameplayEffectContextHandle Ctx = SourceASC->MakeEffectContext();
		const FActiveGameplayEffectHandle Handle = SourceASC->ApplyGameplayEffectToSelf(
			UTCGE_Action_Dodge::StaticClass()->GetDefaultObject<UGameplayEffect>(), 1.f, Ctx);
		if (Handle.IsValid())
		{
			FTCTurnEffectSpec Spec;
			Spec.InstanceId = FGuid::NewGuid();
			Spec.StatusId = FName(TEXT("Dodging"));
			Spec.ConditionTag = TCTags::State::Dodging;
			Spec.SourceId = Entry.EntityId;
			Spec.TargetId = Entry.EntityId;
			Spec.RemainingRounds = 1;
			Spec.TickPhase = ETCTurnTickPhase::OnSourceTurnStart;
			SourceASC->RegisterTurnEffect(Spec, Handle);
		}
		EmitFeedback(NSLOCTEXT("TC", "DodgeSuccess", "回避：直到下回合前受击处于劣势"), false);
		RefreshCombatGridVisuals();
		return true;
	}

	if (Proposal.AbilityId == FName(TEXT("UsePotion")))
	{
		ConsumeActionCost();
		FTCDiceExpr HealDice;
		HealDice.Count = 2;
		HealDice.Sides = 4;
		HealDice.FlatBonus = 2;
		const int32 HealAmount = FMath::Max(4, UTCDnDRuleLibrary::RollDiceExpr(HealDice, ResolveActionSeed()));
		UTCCombatActionCatalog::ApplyGasHealing(SourceASC, SourceASC, static_cast<float>(HealAmount));
		if (Ledger)
		{
			FTCWorldEvent HealEvent;
			HealEvent.EventTag = TCTags::Cue::CombatHeal;
			HealEvent.InstigatorId = Entry.EntityId;
			HealEvent.TargetId = Entry.EntityId;
			HealEvent.PayloadInt = HealAmount;
			HealEvent.PayloadName = FName(TEXT("Potion_Healing"));
			Ledger->EmitWorldEvent(HealEvent);
		}
		EmitFeedback(FText::Format(NSLOCTEXT("TC", "DrinkPotion", "饮用治疗药水，恢复 {0} 点生命"), FText::AsNumber(HealAmount)), false);
		RefreshCombatGridVisuals();
		return true;
	}

	// 3) 范围投掷：FireBomb
	if (Proposal.AbilityId == FName(TEXT("FireBomb")))
	{
		if (!Grid)
		{
			return false;
		}
		const FTCCellCoord SourceCell = ResolveCellWithFallback(Grid, GetActorFootWorldPos(SourceActor));
		FTCCellCoord CenterCell = Proposal.TargetCell;
		if (!CenterCell.IsValid() && Proposal.TargetEntityId.IsValid())
		{
			if (const AActor* TargetActor = Registry->FindCharacter(Proposal.TargetEntityId))
			{
				CenterCell = ResolveCellWithFallback(Grid, GetActorFootWorldPos(TargetActor));
			}
		}
		if (!SourceCell.IsValid() || !CenterCell.IsValid() || GetGridChebyshev(SourceCell, CenterCell) > ActionDef->RangeCells)
		{
			EmitFeedback(NSLOCTEXT("TC", "BombOutOfRange", "投掷点超出 6 格射程"), true);
			return false;
		}

		ConsumeActionCost();
		const int64 ActionSeed = ResolveActionSeed();
		const TArray<FTCCellCoord> BlastCells = Grid->QueryAoECells(SourceCell, CenterCell, ETCAoEShape::Sphere, ActionDef->AoERadiusCells);
		const FVector CenterWorld = Grid->CellToWorld(CenterCell);
		// 表现层：真正"扔出去一瓶东西"，落点再炸开（伤害仍在服务端即时结算，动画只负责读得懂）
		TCCombatVFX::PlayFireBombThrow(this, SourceActor->GetActorLocation(), CenterWorld);

		FTCDiceExpr FireDice;
		FireDice.Count = 1;
		FireDice.Sides = 6;
		FireDice.DamageTypeTag = TCTags::Damage::Fire;

		int32 HitCount = 0;
		for (const FTCInitiativeEntry& Other : InitiativeOrder)
		{
			if (!Other.bAlive)
			{
				continue;
			}
			AActor* UnitActor = Registry->FindCharacter(Other.EntityId);
			if (!UnitActor)
			{
				continue;
			}
			// 只按格子判定：BlastCells 已限定在落点所在层，楼下的爆炸不会波及高台上的单位。
			// 不能再用 2D 距离兜底——它会把头顶另一层的单位也算进范围。
			const FTCCellCoord UnitCell = ResolveCellWithFallback(Grid, GetActorFootWorldPos(UnitActor));
			if (BlastCells.Contains(UnitCell))
			{
				UTCAbilitySystemComponent* TargetASC = Registry->FindAbilitySystem(Other.EntityId);
				if (TargetASC)
				{
					const int32 Dmg = FMath::Max(1, UTCDnDRuleLibrary::RollDiceExpr(FireDice, FTCDeterministicRandom::DeriveSubSeed(ActionSeed, Other.EntityId.Id)));
					UTCCombatActionCatalog::ApplyGasDamage(SourceASC, TargetASC, static_cast<float>(Dmg));
					++HitCount;

					if (const ITCCombatant* C = Cast<ITCCombatant>(UnitActor); C && C->IsCombatAlive())
					{
						const FGameplayEffectContextHandle BurnCtx = SourceASC->MakeEffectContext();
						const FActiveGameplayEffectHandle BurnHandle = SourceASC->ApplyGameplayEffectToTarget(
							UTCGE_Status_Burning::StaticClass()->GetDefaultObject<UGameplayEffect>(), TargetASC, 1.f, BurnCtx);
						if (BurnHandle.IsValid())
						{
							FTCTurnEffectSpec Spec;
							Spec.InstanceId = FGuid::NewGuid();
							Spec.StatusId = FName(TEXT("Burning"));
							Spec.ConditionTag = TCTags::State::Burning;
							Spec.SourceId = Entry.EntityId;
							Spec.TargetId = Other.EntityId;
							Spec.RemainingRounds = 2;
							Spec.TickPhase = ETCTurnTickPhase::OnTargetTurnStart;
							TargetASC->RegisterTurnEffect(Spec, BurnHandle);
						}
					}
					else if (UTCGridSubsystem* GridSub = World->GetSubsystem<UTCGridSubsystem>())
					{
						GridSub->ClearOccupant(Other.EntityId);
					}

					if (Ledger)
					{
						FTCWorldEvent HitEv;
						HitEv.EventTag = TCTags::Cue::CombatHit;
						HitEv.InstigatorId = Entry.EntityId;
						HitEv.TargetId = Other.EntityId;
						HitEv.PayloadInt = Dmg;
						HitEv.PayloadName = FName(TEXT("AlchemistFire_1d6"));
						Ledger->EmitWorldEvent(HitEv);
					}
				}
			}
		}

		// 若爆炸范围内有可引爆油桶，通过 L0 ITCInteractable 解耦引爆。
		// 走 ApplyEnvironmentalEffect：法术引燃不做交互距离 / 行动经济校验（投掷者已为法术付出行动）。
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* Prop = *It;
			if (!Prop || !Prop->Implements<UTCInteractable>())
			{
				continue;
			}
			if (FVector::Dist2D(Prop->GetActorLocation(), CenterWorld) <= 260.f
				&& ResolveCellWithFallback(Grid, Prop->GetActorLocation()).Layer == CenterCell.Layer)
			{
				if (ITCInteractable* Inter = Cast<ITCInteractable>(Prop))
				{
					Inter->ApplyEnvironmentalEffect(FName(TEXT("Ignite")), Entry.EntityId);
				}
			}
		}

		EmitFeedback(FText::Format(NSLOCTEXT("TC", "FireBombHit", "投掷炼金烈火瓶，引燃并波及 {0} 名单位！"), FText::AsNumber(HitCount)), false);
		ClearHoverPreview();
		if (AreAllHostilesDefeated() || AreAllPartyDefeated())
		{
			EndCombat();
		}
		return true;
	}

	// 3b) 范围投掷：PoisonBomb（毒瓶）
	// 中毒状态（State.Condition.Poisoned）此前只有 GE 定义、仅回归用例施加，实机没有任何来源；
	// 这里补上玩家可主动制造的一条：DC 13 体质豁免，失败 1d4 毒素伤害 + 中毒 2 轮。
	if (Proposal.AbilityId == FName(TEXT("PoisonBomb")))
	{
		if (!Grid)
		{
			return false;
		}
		const FTCCellCoord SourceCell = ResolveCellWithFallback(Grid, GetActorFootWorldPos(SourceActor));
		FTCCellCoord CenterCell = Proposal.TargetCell;
		if (!CenterCell.IsValid() && Proposal.TargetEntityId.IsValid())
		{
			if (const AActor* TargetActor = Registry->FindCharacter(Proposal.TargetEntityId))
			{
				CenterCell = ResolveCellWithFallback(Grid, GetActorFootWorldPos(TargetActor));
			}
		}
		if (!SourceCell.IsValid() || !CenterCell.IsValid() || GetGridChebyshev(SourceCell, CenterCell) > ActionDef->RangeCells)
		{
			EmitFeedback(NSLOCTEXT("TC", "PoisonOutOfRange", "投掷点超出 6 格射程"), true);
			return false;
		}

		ConsumeActionCost();
		const int64 ActionSeed = ResolveActionSeed();
		const TArray<FTCCellCoord> BlastCells = Grid->QueryAoECells(SourceCell, CenterCell, ETCAoEShape::Sphere, ActionDef->AoERadiusCells);
		const FVector CenterWorld = Grid->CellToWorld(CenterCell);
		TCCombatVFX::PlayPoisonVialThrow(this, SourceActor->GetActorLocation(), CenterWorld);

		// 基础毒物固定 DC：毒瓶的强度来自物品本身，不吃施法者属性，避免"高感知牧师扔毒更毒"的怪口径
		constexpr int32 PoisonSaveDC = 13;

		FTCDiceExpr PoisonDice;
		PoisonDice.Count = 1;
		PoisonDice.Sides = 4;
		PoisonDice.DamageTypeTag = TCTags::Damage::Poison;

		int32 AffectedCount = 0;
		int32 PoisonedCount = 0;

		for (const FTCInitiativeEntry& Other : InitiativeOrder)
		{
			if (!Other.bAlive)
			{
				continue;
			}
			AActor* UnitActor = Registry->FindCharacter(Other.EntityId);
			if (!UnitActor)
			{
				continue;
			}
			const FTCCellCoord UnitCell = ResolveCellWithFallback(Grid, GetActorFootWorldPos(UnitActor));
			if (!BlastCells.Contains(UnitCell))
			{
				continue;
			}

			UTCAbilitySystemComponent* TargetASC = Registry->FindAbilitySystem(Other.EntityId);
			if (!TargetASC)
			{
				continue;
			}
			++AffectedCount;

			// 确定性口径：目标级子种子再分 Save / Dmg 两路，同档同回合的重投必然同一结果
			const int64 TargetSeed = FTCDeterministicRandom::DeriveSubSeed(ActionSeed, Other.EntityId.Id);
			const int32 ConMod = UTCRuleResolver::GetAbilityModifierFromASC(TargetASC, TCTags::Ability::Constitution);
			const int32 SaveTotal = FTCDeterministicRandom::RollDie(20,
				FTCDeterministicRandom::DeriveSubSeed(TargetSeed, FName(TEXT("Save")))) + ConMod;

			if (SaveTotal >= PoisonSaveDC)
			{
				if (Ledger)
				{
					FTCWorldEvent SavedEv;
					SavedEv.EventTag = TCTags::Cue::CombatMiss;
					SavedEv.InstigatorId = Entry.EntityId;
					SavedEv.TargetId = Other.EntityId;
					SavedEv.PayloadName = FName(TEXT("PoisonVial_Saved"));
					Ledger->EmitWorldEvent(SavedEv);
				}
				continue;
			}

			const int32 Dmg = FMath::Max(1, UTCDnDRuleLibrary::RollDiceExpr(PoisonDice,
				FTCDeterministicRandom::DeriveSubSeed(TargetSeed, FName(TEXT("Dmg")))));
			UTCCombatActionCatalog::ApplyGasDamage(SourceASC, TargetASC, static_cast<float>(Dmg));

			if (const ITCCombatant* C = Cast<ITCCombatant>(UnitActor); C && C->IsCombatAlive())
			{
				// GE 负责挂 State.Condition.Poisoned（攻击与属性检定劣势），回合效果表负责 2 轮后摘除
				const FGameplayEffectContextHandle PoisonCtx = SourceASC->MakeEffectContext();
				const FActiveGameplayEffectHandle PoisonHandle = SourceASC->ApplyGameplayEffectToTarget(
					UTCGE_Status_Poisoned::StaticClass()->GetDefaultObject<UGameplayEffect>(), TargetASC, 1.f, PoisonCtx);
				if (PoisonHandle.IsValid())
				{
					FTCTurnEffectSpec Spec;
					Spec.InstanceId = FGuid::NewGuid();
					Spec.StatusId = FName(TEXT("Poisoned"));
					Spec.ConditionTag = TCTags::State::Poisoned;
					Spec.SourceId = Entry.EntityId;
					Spec.TargetId = Other.EntityId;
					Spec.RemainingRounds = 2;
					Spec.TickPhase = ETCTurnTickPhase::OnTargetTurnEnd;
					TargetASC->RegisterTurnEffect(Spec, PoisonHandle);
					++PoisonedCount;
				}
			}
			else if (UTCGridSubsystem* GridSub = World->GetSubsystem<UTCGridSubsystem>())
			{
				GridSub->ClearOccupant(Other.EntityId);
			}

			if (Ledger)
			{
				FTCWorldEvent HitEv;
				HitEv.EventTag = TCTags::Cue::CombatHit;
				HitEv.InstigatorId = Entry.EntityId;
				HitEv.TargetId = Other.EntityId;
				HitEv.PayloadInt = Dmg;
				HitEv.PayloadName = FName(TEXT("PoisonVial_1d4"));
				Ledger->EmitWorldEvent(HitEv);

				FTCWorldEvent StatusEv;
				StatusEv.EventTag = TCTags::WorldEvent::StatusChanged;
				StatusEv.InstigatorId = Entry.EntityId;
				StatusEv.TargetId = Other.EntityId;
				StatusEv.PayloadName = FName(TEXT("Poisoned"));
				StatusEv.PayloadInt = 2;
				Ledger->EmitWorldEvent(StatusEv);
			}
		}

		EmitFeedback(FText::Format(NSLOCTEXT("TC", "PoisonBombHit", "投掷蛇涎毒瓶：波及 {0} 名单位，其中 {1} 名中毒！"),
			FText::AsNumber(AffectedCount), FText::AsNumber(PoisonedCount)), false);
		ClearHoverPreview();
		if (AreAllHostilesDefeated() || AreAllPartyDefeated())
		{
			EndCombat();
		}
		return true;
	}

	// 4) 单体目标法术/技能：Shove / SacredFlame / CureWounds / HealingWord / Bless
	const FTCEntityId EffectiveTargetId = Proposal.TargetEntityId.IsValid()
		? Proposal.TargetEntityId
		: (ActionDef->TargetMode == ETCCombatTargetMode::Ally ? Entry.EntityId : FTCEntityId());

	if (!EffectiveTargetId.IsValid())
	{
		EmitFeedback(NSLOCTEXT("TC", "NeedTarget", "请选择一个有效目标"), true);
		return false;
	}

	const FTCCombatHoverPreview Check = PreviewCombatTarget(Entry.EntityId, Proposal.AbilityId, EffectiveTargetId, Proposal.TargetCell);
	if (!Check.bExecutable)
	{
		EmitFeedback(Check.BlockedReason.IsEmpty() ? NSLOCTEXT("TC", "SkillBlocked", "无法对该目标施放") : Check.BlockedReason, true);
		return false;
	}

	AActor* TargetActor = Registry->FindCharacter(EffectiveTargetId);
	UTCAbilitySystemComponent* TargetASC = Registry->FindAbilitySystem(EffectiveTargetId);
	if (!TargetActor || !TargetASC)
	{
		return false;
	}

	// 转向目标
	const FVector AimDir(TargetActor->GetActorLocation().X - SourceActor->GetActorLocation().X,
		TargetActor->GetActorLocation().Y - SourceActor->GetActorLocation().Y, 0.f);
	if (!AimDir.IsNearlyZero())
	{
		SourceActor->SetActorRotation(AimDir.Rotation());
	}

	if (Proposal.AbilityId == FName(TEXT("Shove")))
	{
		ConsumeActionCost();
		const int64 ActionSeed = ResolveActionSeed();
		const int32 AtkAth = UTCRuleResolver::GetSkillModifierFromASC(SourceASC, TCTags::Skill::Athletics, nullptr);
		const int32 DefAth = UTCRuleResolver::GetSkillModifierFromASC(TargetASC, TCTags::Skill::Athletics, nullptr);
		const int32 DefAcr = UTCRuleResolver::GetSkillModifierFromASC(TargetASC, TCTags::Skill::Acrobatics, nullptr);
		const int32 RollAtk = FTCDeterministicRandom::RollDie(20, ActionSeed) + AtkAth;
		const int32 RollDef = FTCDeterministicRandom::RollDie(20, FTCDeterministicRandom::DeriveSubSeed(ActionSeed, FName(TEXT("Def")))) + FMath::Max(DefAth, DefAcr);

		if (RollAtk >= RollDef)
		{
			const FGameplayEffectContextHandle ProneCtx = SourceASC->MakeEffectContext();
			const FActiveGameplayEffectHandle Handle = SourceASC->ApplyGameplayEffectToTarget(
				UTCGE_Status_Prone::StaticClass()->GetDefaultObject<UGameplayEffect>(), TargetASC, 1.f, ProneCtx);
			if (Handle.IsValid())
			{
				FTCTurnEffectSpec Spec;
				Spec.InstanceId = FGuid::NewGuid();
				Spec.StatusId = FName(TEXT("Prone"));
				Spec.ConditionTag = TCTags::State::Prone;
				Spec.SourceId = Entry.EntityId;
				Spec.TargetId = EffectiveTargetId;
				Spec.RemainingRounds = 1;
				Spec.TickPhase = ETCTurnTickPhase::OnTargetTurnEnd;
				TargetASC->RegisterTurnEffect(Spec, Handle);
			}
			EmitFeedback(FText::Format(NSLOCTEXT("TC", "ShoveSuccess", "推撞成功（{0} vs {1}）：目标倒地！近战攻击获得优势"),
				FText::AsNumber(RollAtk), FText::AsNumber(RollDef)), false);

			// 战况与状态条：让"倒地"在日志与 UI 上都可见（姿态由 State.Prone 标签在角色侧驱动）
			if (Ledger)
			{
				FTCWorldEvent StatusEv;
				StatusEv.EventTag = TCTags::WorldEvent::StatusChanged;
				StatusEv.InstigatorId = Entry.EntityId;
				StatusEv.TargetId = EffectiveTargetId;
				StatusEv.PayloadName = FName(TEXT("Prone"));
				StatusEv.PayloadInt = 1;
				Ledger->EmitWorldEvent(StatusEv);
			}
		}
		else
		{
			EmitFeedback(FText::Format(NSLOCTEXT("TC", "ShoveFail", "推撞被格挡（{0} ＜ {1}）"),
				FText::AsNumber(RollAtk), FText::AsNumber(RollDef)), false);
		}
		ClearHoverPreview();
		return true;
	}

	if (Proposal.AbilityId == FName(TEXT("SacredFlame")))
	{
		ConsumeActionCost();
		const int64 ActionSeed = ResolveActionSeed();
		const int32 WisMod = UTCRuleResolver::GetAbilityModifierFromASC(SourceASC, TCTags::Ability::Wisdom);
		const int32 Prof = FMath::RoundToInt(SourceASC->GetNumericAttribute(UTCAttributeSet::GetProficiencyBonusAttribute()));
		const int32 SaveDC = 8 + Prof + WisMod;
		const int32 TargetDexMod = UTCRuleResolver::GetAbilityModifierFromASC(TargetASC, TCTags::Ability::Dexterity);
		const int32 SaveRoll = FTCDeterministicRandom::RollDie(20, ActionSeed);
		const int32 SaveTotal = SaveRoll + TargetDexMod;

		DrawActionTracer(SourceActor->GetActorLocation() + FVector(0.f, 0.f, 70.f),
			TargetActor->GetActorLocation() + FVector(0.f, 0.f, 50.f), FColor(255, 235, 110));

		if (SaveTotal >= SaveDC)
		{
			if (Ledger)
			{
				FTCWorldEvent Ev;
				Ev.EventTag = TCTags::Cue::CombatMiss;
				Ev.InstigatorId = Entry.EntityId;
				Ev.TargetId = EffectiveTargetId;
				Ev.PayloadName = FName(TEXT("SacredFlame_Saved"));
				Ledger->EmitWorldEvent(Ev);
			}
			EmitFeedback(FText::Format(NSLOCTEXT("TC", "SacredFlameSaved", "圣火术被目标敏捷豁免（{0} >= DC {1}）"),
				FText::AsNumber(SaveTotal), FText::AsNumber(SaveDC)), false);
		}
		else
		{
			FTCDiceExpr RadiantDice;
			RadiantDice.Count = 1;
			RadiantDice.Sides = 8;
			RadiantDice.DamageTypeTag = TCTags::Damage::Radiant;
			const int32 Dmg = FMath::Max(1, UTCDnDRuleLibrary::RollDiceExpr(RadiantDice, FTCDeterministicRandom::DeriveSubSeed(ActionSeed, FName(TEXT("Dmg")))));
			UTCCombatActionCatalog::ApplyGasDamage(SourceASC, TargetASC, static_cast<float>(Dmg));
			if (Ledger)
			{
				FTCWorldEvent Ev;
				Ev.EventTag = TCTags::Cue::CombatHit;
				Ev.InstigatorId = Entry.EntityId;
				Ev.TargetId = EffectiveTargetId;
				Ev.PayloadInt = Dmg;
				Ev.PayloadName = FName(TEXT("SacredFlame_1d8_Radiant"));
				Ledger->EmitWorldEvent(Ev);
			}
			EmitFeedback(FText::Format(NSLOCTEXT("TC", "SacredFlameHit", "圣火术命中（豁免 {0} ＜ DC {1}），造成 {2} 点光耀伤害！"),
				FText::AsNumber(SaveTotal), FText::AsNumber(SaveDC), FText::AsNumber(Dmg)), false);

			const ITCCombatant* C = Cast<ITCCombatant>(TargetActor);
			if (C && !C->IsCombatAlive() && Grid)
			{
				if (UTCGridSubsystem* GridSub = World->GetSubsystem<UTCGridSubsystem>())
				{
					GridSub->ClearOccupant(EffectiveTargetId);
				}
			}
		}

		ClearHoverPreview();
		if (AreAllHostilesDefeated() || AreAllPartyDefeated())
		{
			EndCombat();
		}
		return true;
	}

	if (Proposal.AbilityId == FName(TEXT("CureWounds")) || Proposal.AbilityId == FName(TEXT("HealingWord")))
	{
		ConsumeActionCost();
		const int32 WisMod = UTCRuleResolver::GetAbilityModifierFromASC(SourceASC, TCTags::Ability::Wisdom);
		FTCDiceExpr HealDice;
		HealDice.Count = 1;
		HealDice.Sides = (Proposal.AbilityId == FName(TEXT("CureWounds"))) ? 8 : 4;
		HealDice.FlatBonus = FMath::Max(1, WisMod);
		const int32 Heal = FMath::Max(2, UTCDnDRuleLibrary::RollDiceExpr(HealDice, ResolveActionSeed()));
		UTCCombatActionCatalog::ApplyGasHealing(SourceASC, TargetASC, static_cast<float>(Heal));

		DrawActionTracer(SourceActor->GetActorLocation() + FVector(0.f, 0.f, 60.f),
			TargetActor->GetActorLocation() + FVector(0.f, 0.f, 60.f), FColor(90, 235, 140));

		if (Ledger)
		{
			FTCWorldEvent Ev;
			Ev.EventTag = TCTags::Cue::CombatHeal;
			Ev.InstigatorId = Entry.EntityId;
			Ev.TargetId = EffectiveTargetId;
			Ev.PayloadInt = Heal;
			Ev.PayloadName = Proposal.AbilityId;
			Ledger->EmitWorldEvent(Ev);
		}
		EmitFeedback(FText::Format(NSLOCTEXT("TC", "HealCast", "{0}：为 {1} 恢复 {2} 点生命"),
			ActionDef->DisplayName, FText::FromString(UTCItemCatalog::GetCharacterProfile(EffectiveTargetId).DisplayName), FText::AsNumber(Heal)), false);
		ClearHoverPreview();
		return true;
	}

	if (Proposal.AbilityId == FName(TEXT("Bless")))
	{
		ConsumeActionCost();
		// 专注互斥：先顶掉旧专注
		SourceASC->RemoveAllConcentrationEffects();
		if (SourceASC->HasMatchingGameplayTag(TCTags::State::Concentration))
		{
			SourceASC->RemoveLooseGameplayTag(TCTags::State::Concentration);
		}

		// 给目标友军与附近另一名队友（小队整体受福）挂载 Bless
		int32 BlessedCount = 0;
		for (const FTCInitiativeEntry& UnitEntry : InitiativeOrder)
		{
			if (UnitEntry.PlayerIndex < 0 || !UnitEntry.bAlive)
			{
				continue;
			}
			if (UTCAbilitySystemComponent* AllyASC = Registry->FindAbilitySystem(UnitEntry.EntityId))
			{
				const FGameplayEffectContextHandle BlessCtx = SourceASC->MakeEffectContext();
				const FActiveGameplayEffectHandle Handle = SourceASC->ApplyGameplayEffectToTarget(
					UTCGE_Status_Bless::StaticClass()->GetDefaultObject<UGameplayEffect>(), AllyASC, 1.f, BlessCtx);
				if (Handle.IsValid())
				{
					FTCTurnEffectSpec Spec;
					Spec.InstanceId = FGuid::NewGuid();
					Spec.StatusId = FName(TEXT("Bless"));
					Spec.ConditionTag = TCTags::State::Bless;
					Spec.SourceId = Entry.EntityId;
					Spec.TargetId = UnitEntry.EntityId;
					Spec.RemainingRounds = 3;
					Spec.TickPhase = ETCTurnTickPhase::OnSourceTurnStart;
					Spec.bIsConcentration = true;
					AllyASC->RegisterTurnEffect(Spec, Handle);
					++BlessedCount;
				}
			}
		}
		SourceASC->AddLooseGameplayTag(TCTags::State::Concentration);
		DrawActionTracer(SourceActor->GetActorLocation() + FVector(0.f, 0.f, 60.f),
			TargetActor->GetActorLocation() + FVector(0.f, 0.f, 60.f), FColor(255, 220, 90));
		EmitFeedback(FText::Format(NSLOCTEXT("TC", "BlessCast", "祝福术（专注）：已赐福 {0} 名队友命中 +1d4（持续 3 轮）"), FText::AsNumber(BlessedCount)), false);
		ClearHoverPreview();
		return true;
	}

	return false;
}

void UTCTurnManagerSubsystem::ProcessStartOfTurnStatusEffects(const FTCEntityId& EntityId)
{
	UWorld* World = GetWorld();
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	if (!Registry)
	{
		return;
	}

	UTCAbilitySystemComponent* ASC = Registry->FindAbilitySystem(EntityId);
	if (!ASC)
	{
		return;
	}

	if (ASC->HasMatchingGameplayTag(TCTags::State::Burning))
	{
		FTCDiceExpr BurnDice;
		BurnDice.Count = 1;
		BurnDice.Sides = 4;
		BurnDice.DamageTypeTag = TCTags::Damage::Fire;
		// 确定性口径：燃烧跳伤同样派生自存档种子 + 轮次，换档换骰面
		int64 BurnSaveSeed = 0;
		if (const UGameInstance* BurnGI = World->GetGameInstance())
		{
			if (const UTCSaveSubsystem* BurnSaveSub = BurnGI->GetSubsystem<UTCSaveSubsystem>())
			{
				BurnSaveSeed = BurnSaveSub->GetSaveSeed();
			}
		}
		const int64 Seed = FTCDeterministicRandom::MakeSeed(
			BurnSaveSeed, EntityId.DeterministicGuid, FName(*FString::Printf(TEXT("BurnTick:R%d"), RoundNumber)));
		const int32 BurnDmg = FMath::Max(1, UTCDnDRuleLibrary::RollDiceExpr(BurnDice, Seed));
		UTCCombatActionCatalog::ApplyGasDamage(nullptr, ASC, static_cast<float>(BurnDmg));

		if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
		{
			FTCWorldEvent BurnEv;
			BurnEv.EventTag = TCTags::Cue::CombatHit;
			BurnEv.InstigatorId = EntityId;
			BurnEv.TargetId = EntityId;
			BurnEv.PayloadInt = BurnDmg;
			BurnEv.PayloadName = FName(TEXT("Burning_1d4_Fire"));
			Ledger->EmitWorldEvent(BurnEv);
		}
		EmitFeedback(FText::Format(NSLOCTEXT("TC", "BurnTick", "{0} 受到燃烧持续伤害 {1} 点"),
			FText::FromString(UTCItemCatalog::GetCharacterProfile(EntityId).DisplayName), FText::AsNumber(BurnDmg)), false);
	}
}

bool UTCTurnManagerSubsystem::CancelConcentration(const FTCEntityId& EntityId)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Client)
	{
		return false;
	}

	UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	UTCAbilitySystemComponent* SourceASC = Registry ? Registry->FindAbilitySystem(EntityId) : nullptr;
	if (!SourceASC)
	{
		return false;
	}

	int32 TotalRemoved = 0;
	for (const FTCEntityId& UnitId : Registry->GetAllEntityIds())
	{
		if (UTCAbilitySystemComponent* UnitASC = Registry->FindAbilitySystem(UnitId))
		{
			TotalRemoved += UnitASC->RemoveAllConcentrationEffects();
		}
	}
	if (SourceASC->HasMatchingGameplayTag(TCTags::State::Concentration))
	{
		SourceASC->RemoveLooseGameplayTag(TCTags::State::Concentration);
	}

	if (TotalRemoved > 0)
	{
		EmitFeedback(NSLOCTEXT("TC", "ConcDropped", "已主动取消专注法术"), false);
		OnTurnStarted.Broadcast(GetActiveEntityId(), RoundNumber);
		return true;
	}
	return false;
}

bool UTCTurnManagerSubsystem::UseConsumableItem(const FTCEntityId& ActorId, FName ItemId)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Client)
	{
		return false;
	}

	const FTCItemDef* ItemDef = UTCItemCatalog::FindItem(ItemId);
	if (!ItemDef || !ItemDef->bConsumable)
	{
		return false;
	}

	if (IsInCombat())
	{
		FTCCombatActionProposal Proposal;
		Proposal.ActorId = ActorId;
		Proposal.AbilityId = ItemDef->UseAbilityId.IsNone() ? FName(TEXT("UsePotion")) : ItemDef->UseAbilityId;
		Proposal.TargetEntityId = ActorId;
		const int32 CallerIdx = GetActivePlayerIndex() >= 0 ? GetActivePlayerIndex() : 0;
		return SubmitProposal(Proposal, World->GetNetMode() == NM_Standalone ? 0 : CallerIdx);
	}

	// 非战斗自由使用（如饮用治疗药水）
	UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>();
	UTCAbilitySystemComponent* ASC = Registry ? Registry->FindAbilitySystem(ActorId) : nullptr;
	if (!Ledger || !ASC)
	{
		return false;
	}

	if (!Ledger->ConsumeItem(FName(TEXT("Player_Inventory")), ItemId, 1))
	{
		EmitFeedback(NSLOCTEXT("TC", "NoItemToUse", "背包内没有该物品"), true);
		return false;
	}

	if (ItemDef->HealDice.Sides > 0)
	{
		int64 ExplorationSeed = 0;
		if (const UGameInstance* GI = World->GetGameInstance())
		{
			if (const UTCSaveSubsystem* SaveSub = GI->GetSubsystem<UTCSaveSubsystem>())
			{
				ExplorationSeed = SaveSub->GetSaveSeed();
			}
		}
		const int64 Seed = FTCDeterministicRandom::MakeSeed(
			ExplorationSeed, ActorId.DeterministicGuid,
			FName(*FString::Printf(TEXT("Use:%s:S%d"), *ItemId.ToString(), ++ExplorationActionSequence)));
		const int32 Heal = FMath::Max(1, UTCDnDRuleLibrary::RollDiceExpr(ItemDef->HealDice, Seed));
		UTCCombatActionCatalog::ApplyGasHealing(ASC, ASC, static_cast<float>(Heal));
		EmitFeedback(FText::Format(NSLOCTEXT("TC", "ExplorePotion", "{0} 使用 {1}，恢复 {2} 点生命"),
			FText::FromString(UTCItemCatalog::GetCharacterProfile(ActorId).DisplayName),
			FText::FromString(ItemDef->DisplayName), FText::AsNumber(Heal)), false);
		return true;
	}

	return true;
}

void UTCTurnManagerSubsystem::HandleReactionWindow(bool bOpened, FTCCellCoord Cell, FTCEntityId MoverId)
{
	if (!IsInCombat())
	{
		return;
	}

	UWorld* World = GetWorld();
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	if (!Registry)
	{
		return;
	}

	AActor* MoverActor = Registry->FindCharacter(MoverId);
	if (!MoverActor)
	{
		return;
	}

	// 窗口关闭：玩家没作答就按"放过"处理；已经被答复过（不再处于等待）则直接跳过
	if (!bOpened)
	{
		const UTCCombatMovementComponent* Movement = MoverActor->FindComponentByClass<UTCCombatMovementComponent>();
		if (!Movement || !Movement->IsAwaitingReaction())
		{
			return;
		}

		if (bReactionPromptActive && ReactionMoverId == MoverId)
		{
			ResolveReactionPrompt(-1, false);
		}
		else
		{
			ResumeMoverAfterReaction(MoverId);
		}
		return;
	}

	const TArray<FTCEntityId> Reactors = CollectReactionReactors(MoverId, MoverActor);
	if (Reactors.Num() == 0)
	{
		ResumeMoverAfterReaction(MoverId);
		return;
	}

	// 反应者里只要有玩家可控单位，就把"用不用反应"交给玩家；纯 AI 反应者照旧自动出手
	bool bPlayerReactor = false;
	for (const FTCEntityId& ReactorId : Reactors)
	{
		const int32 ReactorIndex = FindEntryIndex(ReactorId);
		if (ReactorIndex != INDEX_NONE && InitiativeOrder[ReactorIndex].PlayerIndex >= 0)
		{
			bPlayerReactor = true;
			break;
		}
	}

	if (!bPlayerReactor)
	{
		PerformOpportunityAttacks(MoverId, Reactors);
		ResumeMoverAfterReaction(MoverId);
		return;
	}

	bReactionPromptActive = true;
	ReactionMoverId = MoverId;
	ReactionReactors = Reactors;

	const FText MoverName = FText::FromString(UTCItemCatalog::GetCharacterProfile(MoverId).DisplayName);
	UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] 借机攻击待决策：%s 脱离 %s，可反应者 %d 名（格 %s）"),
		*MoverId.ToString(), *MoverName.ToString(), Reactors.Num(), *Cell.ToString());
	OnReactionPrompt.Broadcast(true, MoverName, Reactors.Num());
}

TArray<FTCEntityId> UTCTurnManagerSubsystem::CollectReactionReactors(const FTCEntityId& MoverId, const AActor* MoverActor) const
{
	TArray<FTCEntityId> Reactors;

	UWorld* World = GetWorld();
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	const ITCCombatant* MoverCombatant = Cast<ITCCombatant>(MoverActor);
	if (!Registry || !MoverActor || !MoverCombatant)
	{
		return Reactors;
	}

	for (const FTCInitiativeEntry& Other : InitiativeOrder)
	{
		if (Other.EntityId == MoverId || !Other.bAlive)
		{
			continue;
		}

		const AActor* OtherActor = Registry->FindCharacter(Other.EntityId);
		const ITCCombatant* OtherCombatant = Cast<ITCCombatant>(OtherActor);
		const UTCAbilitySystemComponent* OtherASC = Registry->FindAbilitySystem(Other.EntityId);
		const UTCAttributeSet* OtherAttrs = Registry->FindAttributeSet(Other.EntityId);
		if (!OtherActor || !OtherCombatant || !OtherASC || !OtherAttrs)
		{
			continue;
		}

		if (OtherCombatant->GetFactionTag() == MoverCombatant->GetFactionTag()
			|| !OtherCombatant->IsCombatAlive()
			|| OtherAttrs->GetReactionPoints() < 1.f
			|| OtherASC->HasMatchingGameplayTag(TCTags::State::Incapacitated))
		{
			continue;
		}

		// 5e 的借机攻击发生在"近身脱离"瞬间：判定基准必须是**离开时的那个格**
		// （ActiveMoveFromCell），而不是移动者此刻已经在圈外的新位置——否则走 2 格以上时
		// 距离永远超阈值，敌人的反应点白留。
		FVector DeparturePos = MoverActor->GetActorLocation();
		if (ActiveMoveFromCell.IsValid())
		{
			if (const UTCGridSubsystem* GridSub = World ? World->GetSubsystem<UTCGridSubsystem>() : nullptr)
			{
				DeparturePos = GridSub->CellToWorld(ActiveMoveFromCell);
			}
		}
		if (FVector::Dist2D(OtherActor->GetActorLocation(), DeparturePos) > TCGridConstants::CellSizeCm * 1.6f)
		{
			continue;
		}

		Reactors.Add(Other.EntityId);
	}

	return Reactors;
}

int32 UTCTurnManagerSubsystem::PerformOpportunityAttacks(const FTCEntityId& MoverId, const TArray<FTCEntityId>& Reactors)
{
	UWorld* World = GetWorld();
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	if (!Registry)
	{
		return 0;
	}

	int32 Performed = 0;
	for (const FTCEntityId& ReactorId : Reactors)
	{
		AActor* ReactorActor = Registry->FindCharacter(ReactorId);
		ITCCombatant* ReactorCombatant = Cast<ITCCombatant>(ReactorActor);
		UTCAbilitySystemComponent* ReactorASC = Registry->FindAbilitySystem(ReactorId);
		UTCAttributeSet* ReactorAttrs = Registry->FindAttributeSet(ReactorId);
		if (!ReactorActor || !ReactorCombatant || !ReactorASC || !ReactorAttrs || !ReactorCombatant->IsCombatAlive())
		{
			continue;
		}
		if (ReactorAttrs->GetReactionPoints() < 1.f)
		{
			continue;
		}

		ReactorASC->SetPendingCombatTarget(MoverId);
		ReactorASC->SetPendingCombatAbilityId(FName(TEXT("Attack")));
		ReactorASC->SetPendingActionContext(MakeTurnActionContext(FName(TEXT("OpportunityAttack"))));
		ReactorASC->TryActivateAbilityByClass(UTCGameplayAbility_Attack::StaticClass());
		ReactorASC->ClearPendingCombatTarget();
		ReactorAttrs->SetReactionPoints(0.f);
		++Performed;
		// 借机攻击不是玩家提案，单独广播给表现层播攻击动画
		OnCombatActionPerformed.Broadcast(ReactorId, FName(TEXT("Attack")));

		// 命中表现由 HandleWorldEventFeedback 统一排队（挥击 -> 0.16s 火花/跳字），这里不画调试连线
		UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] 借机攻击：%s 截击脱离的 %s"), *ReactorId.ToString(), *MoverId.ToString());

		// 移动者已倒下就停手，剩余反应者保留反应点
		AActor* MoverActor = Registry->FindCharacter(MoverId);
		const ITCCombatant* MoverCombatant = Cast<ITCCombatant>(MoverActor);
		if (!MoverCombatant || !MoverCombatant->IsCombatAlive())
		{
			break;
		}
	}

	return Performed;
}

void UTCTurnManagerSubsystem::ResumeMoverAfterReaction(const FTCEntityId& MoverId)
{
	UWorld* World = GetWorld();
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	AActor* MoverActor = Registry ? Registry->FindCharacter(MoverId) : nullptr;
	UTCCombatMovementComponent* Movement = MoverActor ? MoverActor->FindComponentByClass<UTCCombatMovementComponent>() : nullptr;
	if (!MoverActor || !Movement)
	{
		return;
	}

	const ITCCombatant* MoverCombatant = Cast<ITCCombatant>(MoverActor);
	if (!MoverCombatant || !MoverCombatant->IsCombatAlive())
	{
		Movement->StopMovement();
		if (UTCGridSubsystem* GridSubsystem = World->GetSubsystem<UTCGridSubsystem>())
		{
			GridSubsystem->ClearOccupant(MoverId);
		}
		bActiveMoveInProgress = false;
		// StopMovement 不广播 OnPathFinished，AI 结束回合依赖的回调不会触发；
		// 若阵亡的正是当前行动者，必须在这里显式结束其回合，否则战斗会卡在尸体身上。
		if (FindEntryIndex(MoverId) == ActiveIndex)
		{
			AdvanceTurn();
		}
		return;
	}

	Movement->ResumeAfterReactionWindow();
}

bool UTCTurnManagerSubsystem::ResolveReactionPrompt(int32 CallerPlayerIndex, bool bUseReaction)
{
	(void)CallerPlayerIndex; // 单人 Standalone 下 P0 代全队决定；联机再按归属细分

	if (!bReactionPromptActive)
	{
		return false;
	}

	const FTCEntityId MoverId = ReactionMoverId;
	const TArray<FTCEntityId> Reactors = ReactionReactors;

	bReactionPromptActive = false;
	ReactionMoverId = FTCEntityId();
	ReactionReactors.Reset();
	OnReactionPrompt.Broadcast(false, FText::GetEmpty(), 0);

	if (bUseReaction)
	{
		const int32 Count = PerformOpportunityAttacks(MoverId, Reactors);
		EmitFeedback(FText::Format(
			NSLOCTEXT("TC", "ReactionUsed", "借机攻击 ×{0}"), FText::AsNumber(Count)), false);
	}
	else if (Reactors.Num() > 0)
	{
		EmitFeedback(NSLOCTEXT("TC", "ReactionDeclined", "放过脱离者（保留反应点）"), false);
	}

	ResumeMoverAfterReaction(MoverId);
	return true;
}

bool UTCTurnManagerSubsystem::SubmitProposal(const FTCCombatActionProposal& Proposal, int32 CallerPlayerIndex)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Client)
	{
		return false;
	}

	if (!IsInCombat() || !InitiativeOrder.IsValidIndex(ActiveIndex))
	{
		EmitFeedback(NSLOCTEXT("TC", "NotInCombat", "当前不在战斗中"), true);
		return false;
	}

	const FTCInitiativeEntry& Entry = InitiativeOrder[ActiveIndex];

	// 归属校验：只有当前行动者且操控权匹配才可提交（单人模式允许 P0 代控己方）
	if (!(Entry.EntityId == Proposal.ActorId))
	{
		EmitFeedback(FText::Format(NSLOCTEXT("TC", "NotActiveActor", "现在是 {0} 的回合"),
			FText::FromString(UTCItemCatalog::GetCharacterProfile(Entry.EntityId).DisplayName)), true);
		UE_LOG(LogTCCombat, Warning, TEXT("[TurnManager] 提案被拒：%s 不是当前行动者 %s"),
			*Proposal.ActorId.ToString(), *Entry.EntityId.ToString());
		return false;
	}

	const bool bStandalonePartyControl = (World->GetNetMode() == NM_Standalone && CallerPlayerIndex == 0 && Entry.PlayerIndex >= 0);
	if (Entry.PlayerIndex != CallerPlayerIndex && !bStandalonePartyControl)
	{
		EmitFeedback(NSLOCTEXT("TC", "NotYourTurn", "还没轮到你行动"), true);
		UE_LOG(LogTCCombat, Warning, TEXT("[TurnManager] 提案被拒：玩家 %d 无权操控 %s"),
			CallerPlayerIndex, *Entry.EntityId.ToString());
		return false;
	}

	if (Proposal.AbilityId == FName(TEXT("Move")))
	{
		return TryHandleMoveProposal(Proposal, Entry);
	}

	bool bHandled = false;
	if (Proposal.AbilityId == FName(TEXT("Attack"))
		|| Proposal.AbilityId == FName(TEXT("RangedAttack"))
		|| Proposal.AbilityId == FName(TEXT("PowerStrike")))
	{
		bHandled = TryHandleAttackProposal(Proposal, Entry);
	}
	else
	{
		bHandled = TryHandleSpellOrUtilityProposal(Proposal, Entry);
	}

	// 战况日志：动作被受理后立刻记一条"谁用什么打谁"，让右下角不再只有笼统的命中/未命中
	if (bHandled)
	{
		LogCombatAction(Entry, Proposal.AbilityId, Proposal.TargetEntityId);
		OnCombatActionPerformed.Broadcast(Entry.EntityId, Proposal.AbilityId);
	}
	return bHandled;
}

void UTCTurnManagerSubsystem::LogCombatAction(const FTCInitiativeEntry& Entry, FName AbilityId, const FTCEntityId& TargetId)
{
	UTCWorldLedgerSubsystem* Ledger = GetWorld() ? GetWorld()->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr;
	if (!Ledger)
	{
		return;
	}

	FTCWorldEvent Ev;
	Ev.EventTag = TCTags::WorldEvent::CombatAction;
	Ev.InstigatorId = Entry.EntityId;
	Ev.TargetId = TargetId;
	Ev.PayloadName = AbilityId;
	Ev.PayloadInt = FMath::RoundToInt(Entry.PlayerIndex >= 0 ? 1.f : 0.f);
	Ledger->EmitWorldEvent(Ev);
}

FTCCombatHoverPreview UTCTurnManagerSubsystem::PreviewCombatTarget(
	const FTCEntityId& ActorId,
	FName AbilityId,
	const FTCEntityId& TargetEntityId,
	const FTCCellCoord& TargetCell) const
{
	FTCCombatHoverPreview Preview;
	Preview.AbilityId = AbilityId;
	Preview.TargetEntityId = TargetEntityId;
	Preview.TargetCell = TargetCell;

	UWorld* World = GetWorld();
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	ITCGridQueryService* Grid = TCGetGridQueryService(this);
	if (!World || !Registry || !Grid || !IsInCombat())
	{
		return Preview;
	}

	AActor* SourceActor = Registry->FindCharacter(ActorId);
	UTCAbilitySystemComponent* SourceASC = Registry->FindAbilitySystem(ActorId);
	UTCAttributeSet* SourceAttrs = Registry->FindAttributeSet(ActorId);
	if (!SourceActor || !SourceASC || !SourceAttrs)
	{
		return Preview;
	}

	const FTCCellCoord SourceCell = ResolveCellWithFallback(Grid, GetActorFootWorldPos(SourceActor));

	// 1) 移动路径预览
	if (AbilityId == FName(TEXT("Move")))
	{
		Preview.bValid = TargetCell.IsValid();
		Preview.bIsMovePreview = true;
		Preview.ActionTitle = NSLOCTEXT("TC", "PreviewMove", "移动至目标格");

		if (!SourceCell.IsValid() || !TargetCell.IsValid() || SourceCell == TargetCell)
		{
			Preview.bExecutable = false;
			return Preview;
		}

		const int32 Budget = FMath::RoundToInt(SourceAttrs->GetMovementBudgetUnits());
		FTCGridPathFilter Filter;
		Filter.IgnoredEntities.Add(ActorId);
		const FTCGridPathResult Path = Grid->FindPath(SourceCell, TargetCell, Budget, Filter);

		Preview.RemainingBudgetUnits = Budget;
		Preview.MoveCostUnits = Path.TotalCostUnits;
		Preview.bExecutable = Path.bSuccess && Path.Path.Num() >= 2;
		if (!Preview.bExecutable)
		{
			Preview.BlockedReason = (Budget <= 0)
				? NSLOCTEXT("TC", "PrevNoMove", "移动力已用尽")
				: NSLOCTEXT("TC", "PrevBlocked", "超出移动力或目标格不可通行");
		}
		else
		{
			Preview.bProvokesOpportunityAttack = FindThreateningCellsForPath(ActorId, SourceActor, Path.Path).Num() > 0;
		}
		return Preview;
	}

	// 2) AoE 炸弹预览（烈火瓶 / 毒瓶 共用一条投掷管线，只有骰面与附加状态不同）
	const bool bIsThrowableBomb = (AbilityId == FName(TEXT("FireBomb")) || AbilityId == FName(TEXT("PoisonBomb")));
	if (bIsThrowableBomb)
	{
		const FTCCombatActionDef* Def = UTCCombatActionCatalog::FindActionDef(AbilityId);
		const bool bPoisonBomb = (AbilityId == FName(TEXT("PoisonBomb")));
		Preview.bValid = TargetCell.IsValid();
		Preview.ActionTitle = Def
			? Def->DisplayName
			: (bPoisonBomb ? NSLOCTEXT("TC", "PrevPoisonBomb", "蛇涎毒瓶") : NSLOCTEXT("TC", "PrevFireBomb", "烈火瓶"));
		Preview.EffectDiceText = bPoisonBomb
			? TEXT("1d4 毒素 + 中毒（DC 13 体质）")
			: TEXT("1d6 火焰 + 燃烧");
		Preview.MinEffect = 1;
		Preview.MaxEffect = bPoisonBomb ? 4 : 6;
		const int32 Dist = (SourceCell.IsValid() && TargetCell.IsValid()) ? GetGridChebyshev(SourceCell, TargetCell) : 999;
		if (SourceAttrs->GetActionPoints() < 1.f)
		{
			Preview.BlockedReason = NSLOCTEXT("TC", "PrevNoAP", "主行动点已耗尽");
		}
		else if (Def && Dist > Def->RangeCells)
		{
			Preview.BlockedReason = FText::Format(NSLOCTEXT("TC", "PrevOutRange", "超出射程（{0} > {1} 格）"), FText::AsNumber(Dist), FText::AsNumber(Def->RangeCells));
		}
		else
		{
			Preview.bExecutable = true;
		}
		return Preview;
	}

	// 3) 单体目标动作/法术预览
	AActor* TargetActor = Registry->FindCharacter(TargetEntityId);
	if (!TargetActor)
	{
		return Preview;
	}

	const FName EffectiveAbility = AbilityId.IsNone()
		? (SourceASC->HasMatchingGameplayTag(TCTags::Combat::Ranged) ? FName(TEXT("RangedAttack")) : FName(TEXT("Attack")))
		: AbilityId;
	const FTCCombatActionDef* Def = UTCCombatActionCatalog::FindActionDef(EffectiveAbility);
	const int32 RangeCells = Def ? FMath::Max(1, Def->RangeCells) : 1;

	Preview.bValid = true;
	Preview.AbilityId = EffectiveAbility;
	Preview.ActionTitle = Def ? Def->DisplayName : NSLOCTEXT("TC", "PrevAttack", "攻击");

	const FVector SourceFoot = GetActorFootWorldPos(SourceActor);
	const FVector TargetFoot = GetActorFootWorldPos(TargetActor);
	const FTCCellCoord TargetUnitCell = ResolveCellWithFallback(Grid, TargetFoot);
	const int32 DistCells = (SourceCell.IsValid() && TargetUnitCell.IsValid()) ? GetGridChebyshev(SourceCell, TargetUnitCell) : 999;

	const FTCVisionResult Vision = Grid->QueryVisionAndCover(SourceFoot, TargetFoot);
	Preview.CoverLevel = Vision.Cover;
	Preview.bHighGround = Vision.bHighGroundBonus;

	// 资源检查
	if (Def)
	{
		if (Def->CostType == ETCActionCostType::Action && SourceAttrs->GetActionPoints() < 1.f)
		{
			Preview.BlockedReason = NSLOCTEXT("TC", "PrevNoAP", "主行动点已耗尽");
		}
		else if (Def->CostType == ETCActionCostType::BonusAction && SourceAttrs->GetBonusActionPoints() < 1.f)
		{
			Preview.BlockedReason = NSLOCTEXT("TC", "PrevNoBA", "附赠动作已耗尽");
		}
		else if (Def->SpellLevel == 1 && SourceAttrs->GetSpellSlot_Lv1() < 1.f)
		{
			Preview.BlockedReason = NSLOCTEXT("TC", "PrevNoSlot1", "一环法术位已耗尽");
		}
	}

	if (Preview.BlockedReason.IsEmpty() && DistCells > RangeCells)
	{
		Preview.BlockedReason = FText::Format(NSLOCTEXT("TC", "PrevOutRange", "超出触及/射程（{0} 格 > {1} 格）"),
			FText::AsNumber(DistCells), FText::AsNumber(RangeCells));
	}
	else if (Preview.BlockedReason.IsEmpty()
		&& EffectiveAbility != FName(TEXT("SacredFlame"))
		&& EffectiveAbility != FName(TEXT("Bless"))
		&& (!Vision.bHasLineOfSight || Vision.Cover == ETCCoverLevel::Total))
	{
		Preview.BlockedReason = NSLOCTEXT("TC", "PrevBlockedLOS", "视线被全掩体阻挡");
	}

	// 治疗/祝福预览
	if (EffectiveAbility == FName(TEXT("CureWounds")) || EffectiveAbility == FName(TEXT("HealingWord")))
	{
		const int32 WisMod = FMath::Max(1, UTCRuleResolver::GetAbilityModifierFromASC(SourceASC, TCTags::Ability::Wisdom));
		const int32 Sides = (EffectiveAbility == FName(TEXT("CureWounds"))) ? 8 : 4;
		Preview.HitChancePct = 100;
		Preview.MinEffect = 1 + WisMod;
		Preview.MaxEffect = Sides + WisMod;
		Preview.EffectDiceText = FString::Printf(TEXT("治疗 1d%d+%d"), Sides, WisMod);
		Preview.bExecutable = Preview.BlockedReason.IsEmpty();
		return Preview;
	}

	if (EffectiveAbility == FName(TEXT("Bless")))
	{
		Preview.HitChancePct = 100;
		Preview.EffectDiceText = TEXT("全队攻击 +1d4 (专注)");
		Preview.bExecutable = Preview.BlockedReason.IsEmpty();
		return Preview;
	}

	if (EffectiveAbility == FName(TEXT("SacredFlame")))
	{
		const int32 WisMod = UTCRuleResolver::GetAbilityModifierFromASC(SourceASC, TCTags::Ability::Wisdom);
		const int32 Prof = FMath::RoundToInt(SourceASC->GetNumericAttribute(UTCAttributeSet::GetProficiencyBonusAttribute()));
		const int32 SaveDC = 8 + Prof + WisMod;
		const UTCAbilitySystemComponent* TargetASC = Registry->FindAbilitySystem(TargetEntityId);
		const int32 TargetDexMod = UTCRuleResolver::GetAbilityModifierFromASC(TargetASC, TCTags::Ability::Dexterity);
		// 目标敏捷豁免失败率 = (SaveDC - 1 - TargetDexMod) / 20
		const int32 FailCount = FMath::Clamp(SaveDC - 1 - TargetDexMod, 1, 19);
		Preview.HitChancePct = FMath::RoundToInt(static_cast<float>(FailCount) * 5.f);
		Preview.MinEffect = 1;
		Preview.MaxEffect = 8;
		Preview.EffectDiceText = FString::Printf(TEXT("1d8 光耀 (DEX DC %d)"), SaveDC);
		Preview.bExecutable = Preview.BlockedReason.IsEmpty();
		return Preview;
	}

	if (EffectiveAbility == FName(TEXT("Shove")))
	{
		Preview.HitChancePct = 55;
		Preview.EffectDiceText = TEXT("击倒 (运动对抗)");
		Preview.bExecutable = Preview.BlockedReason.IsEmpty();
		return Preview;
	}

	// 攻击类公式求解
	const FTCResolvedAttackFormula Formula = UTCCombatActionCatalog::ResolveAttackFormula(
		this, ActorId, TargetEntityId, EffectiveAbility, Vision);
	Preview.TargetAC = Formula.TargetAC;
	Preview.AdvantageMode = Formula.AdvMode;
	Preview.HitChancePct = Formula.HitChancePct;
	Preview.MinEffect = FMath::Max(1, Formula.DamageDice.GetMinRoll());
	Preview.MaxEffect = FMath::Max(1, Formula.DamageDice.GetMaxRoll());
	Preview.EffectDiceText = Formula.DamageDice.ToString();
	Preview.Modifiers = Formula.Modifiers;
	Preview.bExecutable = Preview.BlockedReason.IsEmpty();
	return Preview;
}

void UTCTurnManagerSubsystem::SetHoverPreview(const FTCCombatHoverPreview& InPreview)
{
	const bool bChanged = (ActiveHoverPreview.bValid != InPreview.bValid)
		|| (ActiveHoverPreview.bIsMovePreview != InPreview.bIsMovePreview)
		|| (ActiveHoverPreview.AbilityId != InPreview.AbilityId)
		|| !(ActiveHoverPreview.TargetEntityId == InPreview.TargetEntityId)
		|| !(ActiveHoverPreview.TargetCell == InPreview.TargetCell)
		|| (ActiveHoverPreview.bExecutable != InPreview.bExecutable)
		|| (ActiveHoverPreview.HitChancePct != InPreview.HitChancePct);

	ActiveHoverPreview = InPreview;
	ActiveHoverPath.Reset();
	ActiveHoverAoECells.Reset();

	if (IsInCombat() && InitiativeOrder.IsValidIndex(ActiveIndex))
	{
		if (ITCGridQueryService* Grid = TCGetGridQueryService(this))
		{
			if (UTCCharacterRegistrySubsystem* Registry = GetWorld() ? GetWorld()->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr)
			{
				const FTCEntityId ActiveId = InitiativeOrder[ActiveIndex].EntityId;
				if (const AActor* ActiveActor = Registry->FindCharacter(ActiveId))
				{
					const FTCCellCoord StartCell = Grid->WorldToCell(GetActorFootWorldPos(ActiveActor));
					if (InPreview.bValid && InPreview.bIsMovePreview && InPreview.bExecutable && StartCell.IsValid() && InPreview.TargetCell.IsValid())
					{
						const UTCAttributeSet* Attrs = Registry->FindAttributeSet(ActiveId);
						const int32 Budget = Attrs ? FMath::RoundToInt(Attrs->GetMovementBudgetUnits()) : 60;
						FTCGridPathFilter Filter;
						Filter.IgnoredEntities.Add(ActiveId);
						const FTCGridPathResult Path = Grid->FindPath(StartCell, InPreview.TargetCell, Budget, Filter);
						if (Path.bSuccess)
						{
							ActiveHoverPath = Path.Path;
						}
					}
					else if (InPreview.bValid
						&& (InPreview.AbilityId == FName(TEXT("FireBomb")) || InPreview.AbilityId == FName(TEXT("PoisonBomb")))
						&& StartCell.IsValid() && InPreview.TargetCell.IsValid())
					{
						ActiveHoverAoECells = Grid->QueryAoECells(StartCell, InPreview.TargetCell, ETCAoEShape::Sphere, 1);
					}
				}
			}
		}
	}

	if (bChanged)
	{
		RefreshCombatGridVisuals();
		OnHoverPreviewChanged.Broadcast();
	}
}

void UTCTurnManagerSubsystem::ClearHoverPreview()
{
	const bool bWasValid = ActiveHoverPreview.bValid || ActiveHoverPath.Num() > 0 || ActiveHoverAoECells.Num() > 0;
	ActiveHoverPreview = FTCCombatHoverPreview();
	ActiveHoverPath.Reset();
	ActiveHoverAoECells.Reset();
	if (bWasValid)
	{
		RefreshCombatGridVisuals();
		OnHoverPreviewChanged.Broadcast();
	}
}

void UTCTurnManagerSubsystem::DrawActionTracer(const FVector& FromWorld, const FVector& ToWorld, const FColor& Color) const
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer || !FApp::CanEverRender() || FParse::Param(FCommandLine::Get(), TEXT("TCVisualProbes")))
	{
		return;
	}
	DrawDebugLine(World, FromWorld, ToWorld, Color, false, 0.7f, 0, 4.5f);
	DrawDebugSphere(World, ToWorld, 18.f, 10, Color, false, 0.7f, 0, 2.5f);
}

bool UTCTurnManagerSubsystem::AreAllHostilesDefeated() const
{
	UWorld* World = GetWorld();
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	if (!Registry)
	{
		return false;
	}

	bool bAnyHostileAlive = false;
	for (const FTCInitiativeEntry& Entry : InitiativeOrder)
	{
		if (Entry.PlayerIndex >= 0)
		{
			continue;
		}

		if (AActor* Actor = Registry->FindCharacter(Entry.EntityId))
		{
			const ITCCombatant* Combatant = Cast<ITCCombatant>(Actor);
			if (Combatant && Combatant->IsCombatAlive())
			{
				bAnyHostileAlive = true;
				break;
			}
		}
	}

	return !bAnyHostileAlive;
}

bool UTCTurnManagerSubsystem::AreAllPartyDefeated() const
{
	UWorld* World = GetWorld();
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	if (!Registry)
	{
		return false;
	}

	bool bAnyPartyTracked = false;
	for (const FTCInitiativeEntry& Entry : InitiativeOrder)
	{
		if (Entry.PlayerIndex < 0)
		{
			continue;
		}
		bAnyPartyTracked = true;
		if (AActor* Actor = Registry->FindCharacter(Entry.EntityId))
		{
			const ITCCombatant* Combatant = Cast<ITCCombatant>(Actor);
			if (Combatant && Combatant->IsCombatAlive())
			{
				return false;
			}
		}
	}

	return bAnyPartyTracked;
}

void UTCTurnManagerSubsystem::RefreshCombatGridVisuals() const
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer || !FApp::CanEverRender() || FParse::Param(FCommandLine::Get(), TEXT("TCVisualProbes")))
	{
		return;
	}

	FlushPersistentDebugLines(World);
	if (!IsInCombat() || !InitiativeOrder.IsValidIndex(ActiveIndex))
	{
		return;
	}

	UTCGridSubsystem* Grid = World->GetSubsystem<UTCGridSubsystem>();
	UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	if (!Grid || !Registry)
	{
		return;
	}

	const FTCInitiativeEntry& ActiveEntry = InitiativeOrder[ActiveIndex];
	AActor* ActiveActor = Registry->FindCharacter(ActiveEntry.EntityId);
	if (!ActiveActor)
	{
		return;
	}

	// 地面铺色 + 细描边：实心薄片负责"可走/危险"的色块，边框让 150cm 网格在俯视角下
	// 仍然读得出一格一格（只铺色会糊成一片，像调试视图）。
	auto DrawTile = [World](const FVector& Center, float HalfExtent, const FColor& Color)
	{
		DrawDebugSolidBox(World, Center, FVector(HalfExtent, HalfExtent, 1.5f), Color, true, -1.f, 0);

		const float Z = Center.Z + 0.4f;
		const FVector Corners[4] =
		{
			FVector(Center.X - HalfExtent, Center.Y - HalfExtent, Z),
			FVector(Center.X + HalfExtent, Center.Y - HalfExtent, Z),
			FVector(Center.X + HalfExtent, Center.Y + HalfExtent, Z),
			FVector(Center.X - HalfExtent, Center.Y + HalfExtent, Z)
		};

		// 边框比填充略亮，避免在暗色地面上完全糊掉
		const FColor Edge(
			static_cast<uint8>(FMath::Min(255, Color.R + 34)),
			static_cast<uint8>(FMath::Min(255, Color.G + 34)),
			static_cast<uint8>(FMath::Min(255, Color.B + 34)));
		for (int32 Index = 0; Index < 4; ++Index)
		{
			DrawDebugLine(World, Corners[Index], Corners[(Index + 1) % 4], Edge, true, -1.f, 0, 1.6f);
		}
	};

	const FTCCellCoord ActiveCell = Grid->WorldToCell(GetActorFootWorldPos(ActiveActor));
	if (ActiveCell.IsValid())
	{
		DrawTile(Grid->CellToWorld(ActiveCell) + FVector(0.f, 0.f, 3.f),
			TCGridConstants::CellSizeCm * 0.5f, FColor(16, 86, 104));
	}

	// 敌方威胁格：反应点未耗尽的敌人，其所在格与 8 个邻格铺暗红（= 近战 1 格触及）。
	// 让"再走一步会不会吃借机"不必逐格悬停去问；可达格画在更高层，重叠时盖住它。
	for (const FTCInitiativeEntry& Foe : InitiativeOrder)
	{
		if (!Foe.bAlive || Foe.PlayerIndex >= 0)
		{
			continue;
		}

		const AActor* FoeActor = Registry->FindCharacter(Foe.EntityId);
		const ITCCombatant* FoeCombatant = Cast<ITCCombatant>(FoeActor);
		const UTCAttributeSet* FoeAttrs = Registry->FindAttributeSet(Foe.EntityId);
		if (!FoeActor || !FoeCombatant || !FoeCombatant->IsCombatAlive() || !FoeAttrs || FoeAttrs->GetReactionPoints() < 1.f)
		{
			continue;
		}

		const FTCCellCoord FoeCell = Grid->WorldToCell(GetActorFootWorldPos(FoeActor));
		if (!FoeCell.IsValid())
		{
			continue;
		}

		for (int32 OffsetX = -1; OffsetX <= 1; ++OffsetX)
		{
			for (int32 OffsetY = -1; OffsetY <= 1; ++OffsetY)
			{
				if (OffsetX == 0 && OffsetY == 0)
				{
					continue;
				}
				const FTCCellCoord ThreatCell(FoeCell.X + OffsetX, FoeCell.Y + OffsetY, FoeCell.Layer);
				if (!Grid->GetCell(ThreatCell))
				{
					continue;
				}
				DrawTile(Grid->CellToWorld(ThreatCell) + FVector(0.f, 0.f, 1.2f),
					TCGridConstants::CellSizeCm * 0.46f, FColor(78, 20, 20));
			}
		}
	}

	// 玩家回合时绘制可达格
	if (ActiveEntry.PlayerIndex >= 0 && ActiveCell.IsValid())
	{
		const UTCAttributeSet* Attrs = Registry->FindAttributeSet(ActiveEntry.EntityId);
		const int32 Budget = Attrs ? FMath::RoundToInt(Attrs->GetMovementBudgetUnits()) : 60;
		FTCGridPathFilter Filter;
		Filter.IgnoredEntities.Add(ActiveEntry.EntityId);

		const TArray<FTCReachableCellInfo> Reachable = Grid->QueryReachableCells(ActiveCell, Budget, Filter);
		for (const FTCReachableCellInfo& Info : Reachable)
		{
			if (Info.Cell == ActiveCell)
			{
				continue;
			}
			// 代价越高越暗，读作"走得越远越吃力"
			const float CostAlpha = FMath::Clamp(1.f - static_cast<float>(Info.CostUnits) / 180.f, 0.35f, 1.f);
			const FColor TileColor(
				static_cast<uint8>(20 * CostAlpha + 6),
				static_cast<uint8>(72 * CostAlpha + 8),
				static_cast<uint8>(48 * CostAlpha + 6));
			DrawTile(Grid->CellToWorld(Info.Cell) + FVector(0.f, 0.f, 2.f),
				TCGridConstants::CellSizeCm * 0.5f - 5.f, TileColor);
		}
	}

	// 悬停移动路径：地面逐格铺色 + 一条细连线（有借机警告转琥珀）
	if (ActiveHoverPath.Num() >= 2)
	{
		const bool bProvokes = ActiveHoverPreview.bProvokesOpportunityAttack;
		const FColor PathColor = bProvokes ? FColor(158, 74, 16) : FColor(150, 118, 30);
		const FColor LineColor = bProvokes ? FColor(255, 145, 30) : FColor(255, 225, 85);
		for (int32 i = 0; i < ActiveHoverPath.Num(); ++i)
		{
			DrawTile(Grid->CellToWorld(ActiveHoverPath[i]) + FVector(0.f, 0.f, 5.f),
				TCGridConstants::CellSizeCm * 0.42f, PathColor);
			if (i > 0)
			{
				const FVector P0 = Grid->CellToWorld(ActiveHoverPath[i - 1]) + FVector(0.f, 0.f, 16.f);
				const FVector P1 = Grid->CellToWorld(ActiveHoverPath[i]) + FVector(0.f, 0.f, 16.f);
				DrawDebugLine(World, P0, P1, LineColor, true, -1.f, 0, 2.4f);
			}
		}
	}

	// AoE 范围预览格
	for (const FTCCellCoord& AoECell : ActiveHoverAoECells)
	{
		DrawTile(Grid->CellToWorld(AoECell) + FVector(0.f, 0.f, 6.f),
			TCGridConstants::CellSizeCm * 0.48f, FColor(150, 52, 16));
	}

	// 敌方/友方站位标记
	for (const FTCInitiativeEntry& Other : InitiativeOrder)
	{
		if (Other.EntityId == ActiveEntry.EntityId || !Other.bAlive)
		{
			continue;
		}
		if (AActor* UnitActor = Registry->FindCharacter(Other.EntityId))
		{
			const ITCCombatant* Combatant = Cast<ITCCombatant>(UnitActor);
			if (Combatant && Combatant->IsCombatAlive())
			{
				const FTCCellCoord UnitCell = Grid->WorldToCell(GetActorFootWorldPos(UnitActor));
				if (UnitCell.IsValid())
				{
					const bool bHostile = (Other.PlayerIndex < 0);
					const bool bHoveredTarget = (ActiveHoverPreview.bValid && ActiveHoverPreview.TargetEntityId == Other.EntityId);
					const FColor TileColor = bHoveredTarget
						? FColor(160, 128, 30)
						: (bHostile ? FColor(118, 26, 26) : FColor(30, 60, 122));
					DrawTile(Grid->CellToWorld(UnitCell) + FVector(0.f, 0.f, 7.f),
						TCGridConstants::CellSizeCm * 0.5f, TileColor);
				}
			}
		}
	}
}

void UTCTurnManagerSubsystem::EndCombat()
{
	if (Phase == ETCCombatPhase::Exploration)
	{
		return;
	}

	const bool bVictory = AreAllHostilesDefeated() && !AreAllPartyDefeated();
	SetPhase(ETCCombatPhase::TransitioningToExploration);

	if (ITCGridQueryService* Grid = TCGetGridQueryService(this))
	{
		Grid->ReleaseCombatOccupancyForEncounter(CombatantIds);
	}

	UWorld* World = GetWorld();
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	if (World)
	{
		World->GetTimerManager().ClearTimer(DeadActiveTurnTimer);
	}
	if (Registry)
	{
		for (const FTCEntityId& EntityId : CombatantIds)
		{
			if (AActor* Actor = Registry->FindCharacter(EntityId))
			{
				if (UTCCombatMovementComponent* Movement = Actor->FindComponentByClass<UTCCombatMovementComponent>())
				{
					Movement->StopMovement();
				}
			}
			// 战后清理全部回合内状态（Dodge / Disengage / Prone / Burning / 专注等 Infinite GE），
			// 否则会带到探索期和下一场战斗；非专注类此前从未被清除。
			if (UTCAbilitySystemComponent* ASC = Registry->FindAbilitySystem(EntityId))
			{
				ASC->RemoveAllTurnEffects();
				if (ASC->HasMatchingGameplayTag(TCTags::State::Concentration))
				{
					ASC->RemoveLooseGameplayTag(TCTags::State::Concentration);
				}
			}
		}

		// 单人模式战后交还操控权给存活的 P0 主角
		if (World && World->GetNetMode() == NM_Standalone)
		{
			if (APlayerController* PC = World->GetFirstPlayerController())
			{
				for (const FTCInitiativeEntry& Entry : InitiativeOrder)
				{
					if (Entry.PlayerIndex == 0)
					{
						if (APawn* Leader = Cast<APawn>(Registry->FindCharacter(Entry.EntityId)))
						{
							const ITCCombatant* Combatant = Cast<ITCCombatant>(Leader);
							if (Combatant && Combatant->IsCombatAlive() && PC->GetPawn() != Leader)
							{
								PC->Possess(Leader);
							}
						}
						break;
					}
				}
			}
		}
	}

	if (UTCWorldLedgerSubsystem* Ledger = World ? World->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr)
	{
		FTCWorldEvent Event;
		Event.EventTag = TCTags::WorldEvent::CombatEnded;
		Event.PayloadName = CurrentEncounterId;
		Event.PayloadInt = bVictory ? 1 : 0;
		Ledger->EmitWorldEvent(Event);
	}

	InitiativeOrder.Reset();
	CombatantIds.Reset();
	ActiveHoverPreview = FTCCombatHoverPreview();
	ActiveHoverPath.Reset();
	ActiveHoverAoECells.Reset();
	ActiveIndex = INDEX_NONE;
	RoundNumber = 0;

	// 战斗结束：清空一切"回合内"状态，避免下一场继承
	EquipInteractionsThisTurn.Reset();
	bActiveMoveInProgress = false;
	ActiveMoveEntity = FTCEntityId();
	if (bReactionPromptActive)
	{
		bReactionPromptActive = false;
		ReactionMoverId = FTCEntityId();
		ReactionReactors.Reset();
		OnReactionPrompt.Broadcast(false, FText::GetEmpty(), 0);
	}

	SetPhase(ETCCombatPhase::Exploration);
	RefreshCombatGridVisuals();
	UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] 战斗结束（胜利=%s），回切 NavMesh 探索"), bVictory ? TEXT("true") : TEXT("false"));
}

bool UTCTurnManagerSubsystem::IsEntityInCombat(const FTCEntityId& EntityId) const
{
	return IsInCombat() && CombatantIds.Contains(EntityId);
}
