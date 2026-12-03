// Copyright TheChiBaCity. All Rights Reserved.

#include "TCTurnManagerSubsystem.h"
#include "TCCombatEffectActor.h"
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

		// 偷袭：被偷袭方（非发起者）首轮受惊，先攻后置
		if (bIsAmbushSurprise && !(EntityId == InitiatorId))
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

	UWorld* World = GetWorld();
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;

	// 首轮受惊者跳过行动
	if (Entry.bSurprised && RoundNumber == 1)
	{
		UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] %s 受惊，跳过首轮"), *Entry.EntityId.ToString());
		AdvanceTurn();
		return;
	}

	if (!Entry.bAlive)
	{
		AdvanceTurn();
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
				AdvanceTurn();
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
	if (!IsInCombat() || !InitiativeOrder.IsValidIndex(ActiveIndex))
	{
		return;
	}

	const FTCEntityId EndingEntity = InitiativeOrder[ActiveIndex].EntityId;
	TickTurnEffects(ETCTurnTickPhase::OnSourceTurnEnd, EndingEntity);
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

	UWorld* World = GetWorld();
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	const AActor* TargetActor = Registry ? Registry->FindCharacter(Event.TargetId) : nullptr;
	const FVector EffectLocation = TargetActor
		? TargetActor->GetActorLocation()
		: FVector::ZeroVector;

	if (Event.EventTag == TCTags::Cue::CombatHit)
	{
		if (TargetActor)
		{
			// 命中：暖金色火花（烈火爆心另由投掷物爆炸表现，避免同点重复过亮）
			if (Event.PayloadName != FName(TEXT("AlchemistFire_1d6")))
			{
				TCCombatVFX::PlaySpark(this, EffectLocation, FLinearColor(1.f, 0.78f, 0.30f));
			}
		}
	}
	else if (Event.EventTag == TCTags::Cue::CombatMiss)
	{
		if (TargetActor)
		{
			// 未命中：灰蓝小爆点，明确区别于命中
			TCCombatVFX::PlayBurst(this, EffectLocation, 70.f, FLinearColor(0.58f, 0.68f, 0.86f), 0.22f);
		}
	}
	else if (Event.EventTag == TCTags::Cue::CombatHeal)
	{
		if (TargetActor)
		{
			TCCombatVFX::PlayBurst(this, EffectLocation, 150.f, FLinearColor(0.34f, 0.95f, 0.56f), 0.55f);
		}
	}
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

	const float SpeedCmPerSec = 300.f;
	Movement->StartPathMove(PathResult.Path, OpportunityCells, Waypoints, SpeedCmPerSec);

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
		DrawActionTracer(SourceActor->GetActorLocation() + FVector(0.f, 0.f, 45.f),
			TargetActor->GetActorLocation() + FVector(0.f, 0.f, 45.f), FColor(255, 200, 75));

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
	const FName ActionContext = MakeTurnActionContext(Proposal.AbilityId);
	const int64 ActionSeed = FTCDeterministicRandom::MakeSeed(
		SaveSeed, Entry.EntityId.DeterministicGuid, ActionContext);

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
		const int32 HealAmount = FMath::Max(4, UTCDnDRuleLibrary::RollDiceExpr(HealDice, ActionSeed));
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
		const TArray<FTCCellCoord> BlastCells = Grid->QueryAoECells(SourceCell, CenterCell, ETCAoEShape::Sphere, ActionDef->AoERadiusCells);
		const FVector CenterWorld = Grid->CellToWorld(CenterCell);
		DrawActionTracer(SourceActor->GetActorLocation() + FVector(0.f, 0.f, 55.f), CenterWorld + FVector(0.f, 0.f, 20.f), FColor(255, 115, 35));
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
			const FTCCellCoord UnitCell = Grid->WorldToCell(GetActorFootWorldPos(UnitActor));
			if (BlastCells.Contains(UnitCell) || FVector::Dist2D(UnitActor->GetActorLocation(), CenterWorld) <= 230.f)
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

		// 若爆炸范围内有可引爆油桶，通过 L0 ITCInteractable 解耦引爆
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* Prop = *It;
			if (!Prop || !Prop->Implements<UTCInteractable>())
			{
				continue;
			}
			if (FVector::Dist2D(Prop->GetActorLocation(), CenterWorld) <= 260.f)
			{
				if (ITCInteractable* Inter = Cast<ITCInteractable>(Prop))
				{
					const TArray<FTCAffordanceOption> Opts = Inter->GetAffordanceOptions(Entry.EntityId);
					for (const FTCAffordanceOption& Opt : Opts)
					{
						if (Opt.VerbId == FName(TEXT("Ignite")) && Opt.bEnabled)
						{
							Inter->Server_ExecuteAffordance(Entry.EntityId, FName(TEXT("Ignite")));
							break;
						}
					}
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
		const int32 Heal = FMath::Max(2, UTCDnDRuleLibrary::RollDiceExpr(HealDice, ActionSeed));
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
		const int64 Seed = FTCDeterministicRandom::MakeSeed(RoundNumber * 97, EntityId.DeterministicGuid, FName(TEXT("BurnTick")));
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
	if (!bOpened || !IsInCombat())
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
	ITCCombatant* MoverCombatant = Cast<ITCCombatant>(MoverActor);
	if (!MoverActor || !MoverCombatant)
	{
		return;
	}

	for (const FTCInitiativeEntry& Other : InitiativeOrder)
	{
		if (Other.EntityId == MoverId || !Other.bAlive)
		{
			continue;
		}

		AActor* OtherActor = Registry->FindCharacter(Other.EntityId);
		ITCCombatant* OtherCombatant = Cast<ITCCombatant>(OtherActor);
		UTCAbilitySystemComponent* OtherASC = Registry->FindAbilitySystem(Other.EntityId);
		UTCAttributeSet* OtherAttrs = Registry->FindAttributeSet(Other.EntityId);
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

		if (FVector::Dist2D(OtherActor->GetActorLocation(), MoverActor->GetActorLocation()) <= TCGridConstants::CellSizeCm * 2.2f)
		{
			OtherASC->SetPendingCombatTarget(MoverId);
			OtherASC->SetPendingCombatAbilityId(FName(TEXT("Attack")));
			OtherASC->SetPendingActionContext(MakeTurnActionContext(FName(TEXT("OpportunityAttack"))));
			OtherASC->TryActivateAbilityByClass(UTCGameplayAbility_Attack::StaticClass());
			OtherASC->ClearPendingCombatTarget();
			OtherAttrs->SetReactionPoints(0.f);

			DrawActionTracer(OtherActor->GetActorLocation() + FVector(0.f, 0.f, 45.f),
				MoverActor->GetActorLocation() + FVector(0.f, 0.f, 45.f), FColor(255, 80, 80));

			UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] 借机攻击：%s 截击脱离的 %s（格 %s）"),
				*Other.EntityId.ToString(), *MoverId.ToString(), *Cell.ToString());
			break;
		}
	}

	if (UTCCombatMovementComponent* Movement = MoverActor->FindComponentByClass<UTCCombatMovementComponent>())
	{
		if (!MoverCombatant->IsCombatAlive())
		{
			Movement->StopMovement();
			if (UTCGridSubsystem* GridSubsystem = World->GetSubsystem<UTCGridSubsystem>())
			{
				GridSubsystem->ClearOccupant(MoverId);
			}
		}
		else
		{
			Movement->ResumeAfterReactionWindow();
		}
	}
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

	if (Proposal.AbilityId == FName(TEXT("Attack"))
		|| Proposal.AbilityId == FName(TEXT("RangedAttack"))
		|| Proposal.AbilityId == FName(TEXT("PowerStrike")))
	{
		return TryHandleAttackProposal(Proposal, Entry);
	}

	return TryHandleSpellOrUtilityProposal(Proposal, Entry);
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

	// 2) AoE 炸弹预览
	if (AbilityId == FName(TEXT("FireBomb")))
	{
		const FTCCombatActionDef* Def = UTCCombatActionCatalog::FindActionDef(AbilityId);
		Preview.bValid = TargetCell.IsValid();
		Preview.ActionTitle = Def ? Def->DisplayName : NSLOCTEXT("TC", "PrevFireBomb", "烈火瓶");
		Preview.EffectDiceText = TEXT("1d6 火焰 + 燃烧");
		Preview.MinEffect = 1;
		Preview.MaxEffect = 6;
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
					else if (InPreview.bValid && InPreview.AbilityId == FName(TEXT("FireBomb")) && StartCell.IsValid() && InPreview.TargetCell.IsValid())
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

	const FTCCellCoord ActiveCell = Grid->WorldToCell(GetActorFootWorldPos(ActiveActor));
	if (ActiveCell.IsValid())
	{
		const FVector Center = Grid->CellToWorld(ActiveCell) + FVector(0.f, 0.f, 4.f);
		DrawDebugBox(World, Center, FVector(TCGridConstants::CellSizeCm * 0.5f, TCGridConstants::CellSizeCm * 0.5f, 3.f), FColor(0, 220, 255), true, -1.f, 0, 3.5f);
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
			const FVector Center = Grid->CellToWorld(Info.Cell) + FVector(0.f, 0.f, 2.f);
			DrawDebugBox(World, Center, FVector(TCGridConstants::CellSizeCm * 0.5f - 4.f, TCGridConstants::CellSizeCm * 0.5f - 4.f, 2.f), FColor(50, 195, 105), true, -1.f, 0, 1.4f);
		}
	}

	// 悬停移动路径线 + 终点高亮（有借机警告显示琥珀红）
	if (ActiveHoverPath.Num() >= 2)
	{
		const FColor PathColor = ActiveHoverPreview.bProvokesOpportunityAttack ? FColor(255, 145, 30) : FColor(255, 225, 85);
		for (int32 i = 1; i < ActiveHoverPath.Num(); ++i)
		{
			const FVector P0 = Grid->CellToWorld(ActiveHoverPath[i - 1]) + FVector(0.f, 0.f, 14.f);
			const FVector P1 = Grid->CellToWorld(ActiveHoverPath[i]) + FVector(0.f, 0.f, 14.f);
			DrawDebugLine(World, P0, P1, PathColor, true, -1.f, 0, 4.0f);
		}
		const FVector EndCenter = Grid->CellToWorld(ActiveHoverPath.Last()) + FVector(0.f, 0.f, 8.f);
		DrawDebugBox(World, EndCenter, FVector(TCGridConstants::CellSizeCm * 0.45f, TCGridConstants::CellSizeCm * 0.45f, 4.f), PathColor, true, -1.f, 0, 3.5f);
	}

	// AoE 范围预览格
	for (const FTCCellCoord& AoECell : ActiveHoverAoECells)
	{
		const FVector Center = Grid->CellToWorld(AoECell) + FVector(0.f, 0.f, 6.f);
		DrawDebugBox(World, Center, FVector(TCGridConstants::CellSizeCm * 0.48f, TCGridConstants::CellSizeCm * 0.48f, 3.f), FColor(255, 105, 30), true, -1.f, 0, 3.0f);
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
					const FColor BoxColor = bHoveredTarget
						? FColor(255, 225, 75)
						: (bHostile ? FColor(235, 65, 65) : FColor(70, 155, 245));
					const FVector Center = Grid->CellToWorld(UnitCell) + FVector(0.f, 0.f, 5.f);
					DrawDebugBox(World, Center, FVector(TCGridConstants::CellSizeCm * 0.5f, TCGridConstants::CellSizeCm * 0.5f, 3.f), BoxColor, true, -1.f, 0, bHoveredTarget ? 4.5f : 2.8f);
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
			// 战后清理临时姿态效果（如 Dodge / Disengage / Cover / 剩余战斗状态）
			if (UTCAbilitySystemComponent* ASC = Registry->FindAbilitySystem(EntityId))
			{
				ASC->RemoveAllConcentrationEffects();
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

	SetPhase(ETCCombatPhase::Exploration);
	RefreshCombatGridVisuals();
	UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] 战斗结束（胜利=%s），回切 NavMesh 探索"), bVictory ? TEXT("true") : TEXT("false"));
}

bool UTCTurnManagerSubsystem::IsEntityInCombat(const FTCEntityId& EntityId) const
{
	return IsInCombat() && CombatantIds.Contains(EntityId);
}
