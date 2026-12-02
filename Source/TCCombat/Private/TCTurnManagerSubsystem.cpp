// Copyright TheChiBaCity. All Rights Reserved.

#include "TCTurnManagerSubsystem.h"
#include "TCCombatMovementComponent.h"
#include "TCCombatAIComponent.h"
#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCRuleResolver.h"
#include "TCGameplayAbility_Attack.h"
#include "TCDnDRuleLibrary.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCSaveSubsystem.h"
#include "TCServiceRegistry.h"
#include "TCGameplayTags.h"
#include "TCDeterministicRandom.h"
#include "TCLog.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "AbilitySystemInterface.h"

namespace
{
	constexpr float EncounterPullRadiusCm = 2400.f;
	constexpr float SnapTransitionSeconds = 0.3f;
	constexpr int32 InitiativeSurprisedPenalty = -100;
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
	UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] 初始化完成"));
}

void UTCTurnManagerSubsystem::Deinitialize()
{
	InitiativeOrder.Reset();
	CombatantIds.Reset();
	ActiveIndex = INDEX_NONE;
	Phase = ETCCombatPhase::Exploration;
	Super::Deinitialize();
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

		FTCSnapCandidate Candidate;
		Candidate.EntityId = Combatant->GetEntityId();
		Candidate.WorldLocation = Actor->GetActorLocation();

		if (const ACharacter* Character = Cast<ACharacter>(Actor))
		{
			const UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
			Candidate.CapsuleHalfHeight = Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 96.f;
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
			HalfHeight = Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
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

	UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] 第 %d 轮，%s 开始行动"), RoundNumber, *Entry.EntityId.ToString());
	OnTurnStarted.Broadcast(Entry.EntityId, RoundNumber);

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

	if (AreAllHostilesDefeated())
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

	if (InitiativeOrder[ActiveIndex].PlayerIndex != CallerPlayerIndex)
	{
		UE_LOG(LogTCCombat, Warning, TEXT("[TurnManager] 越权结束回合：玩家 %d 非当前行动者"), CallerPlayerIndex);
		return false;
	}

	AdvanceTurn();
	return true;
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
		HalfHeight = Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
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
		UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] 移动提案被拒：%s -> %s 无合法路径（预算 %d）"),
			*FromCell.ToString(), *Proposal.TargetCell.ToString(), Budget);
		return false;
	}

	TArray<FVector> Waypoints;
	TArray<FTCCellCoord> PathCells;
	for (int32 Index = 1; Index < PathResult.Path.Num(); ++Index)
	{
		PathCells.Add(PathResult.Path[Index]);
		Waypoints.Add(Grid->CellToWorld(PathResult.Path[Index]) + FVector(0.f, 0.f, HalfHeight));
	}

	// 借机攻击威胁格：路径格与敌对单位相邻即视为离开威胁格
	TArray<FTCCellCoord> OpportunityCells;
	for (const FTCInitiativeEntry& Other : InitiativeOrder)
	{
		if (Other.EntityId == Entry.EntityId || !Other.bAlive)
		{
			continue;
		}

		AActor* OtherActor = Registry->FindCharacter(Other.EntityId);
		ITCCombatant* OtherCombatant = Cast<ITCCombatant>(OtherActor);
		ITCCombatant* SelfCombatant = Cast<ITCCombatant>(Actor);
		if (!OtherActor || !OtherCombatant || !SelfCombatant || OtherCombatant->GetFactionTag() == SelfCombatant->GetFactionTag())
		{
			continue;
		}

		const FTCCellCoord ThreatCell = Grid->WorldToCell(OtherActor->GetActorLocation() - FVector(0.f, 0.f, HalfHeight));
		for (const FTCCellCoord& PathCell : PathCells)
		{
			const int32 Chebyshev = FMath::Max(FMath::Abs(PathCell.X - ThreatCell.X), FMath::Abs(PathCell.Y - ThreatCell.Y));
			if (Chebyshev == 1 && !OpportunityCells.Contains(PathCell))
			{
				OpportunityCells.Add(PathCell);
			}
		}
	}

	UTCCombatMovementComponent* Movement = Actor->FindComponentByClass<UTCCombatMovementComponent>();
	if (!Movement)
	{
		return false;
	}

	const float SpeedCmPerSec = 300.f;
	Movement->StartPathMove(PathResult.Path, OpportunityCells, Waypoints, SpeedCmPerSec);

	Attributes->SetMovementBudgetUnits(FMath::Max(0.f, static_cast<float>(Budget - PathResult.TotalCostUnits)));

	UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] %s 移动 %s -> %s（%d 段，消耗 %d）"),
		*Entry.EntityId.ToString(), *FromCell.ToString(), *Proposal.TargetCell.ToString(),
		PathCells.Num(), PathResult.TotalCostUnits);

	(void)ASC;
	return true;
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
	if (!ASC || !Attributes)
	{
		return false;
	}

	if (Attributes->GetActionPoints() < 1.f)
	{
		UE_LOG(LogTCCombat, Warning, TEXT("[TurnManager] 攻击被拒：%s 行动已耗尽"), *Entry.EntityId.ToString());
		return false;
	}

	if (!Proposal.TargetEntityId.IsValid())
	{
		UE_LOG(LogTCCombat, Warning, TEXT("[TurnManager] 攻击被拒：未指定目标"));
		return false;
	}

	// 服务端权威：把目标塞进 ASC，由 ServerOnly 能力自行做触及校验与伤害结算
	ASC->SetPendingCombatTarget(Proposal.TargetEntityId);
	const bool bActivated = ASC->TryActivateAbilityByClass(UTCGameplayAbility_Attack::StaticClass());
	ASC->ClearPendingCombatTarget();

	if (!bActivated)
	{
		UE_LOG(LogTCCombat, Warning, TEXT("[TurnManager] 攻击能力激活失败：%s -> %s"),
			*Entry.EntityId.ToString(), *Proposal.TargetEntityId.ToString());
		return false;
	}

	Attributes->SetActionPoints(0.f);
	UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] %s 攻击 %s（行动已消耗）"),
		*Entry.EntityId.ToString(), *Proposal.TargetEntityId.ToString());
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
		return false;
	}

	const FTCInitiativeEntry& Entry = InitiativeOrder[ActiveIndex];

	// 归属校验：只有当前行动者且操控权匹配才可提交
	if (!(Entry.EntityId == Proposal.ActorId))
	{
		UE_LOG(LogTCCombat, Warning, TEXT("[TurnManager] 提案被拒：%s 不是当前行动者 %s"),
			*Proposal.ActorId.ToString(), *Entry.EntityId.ToString());
		return false;
	}

	if (Entry.PlayerIndex != CallerPlayerIndex)
	{
		UE_LOG(LogTCCombat, Warning, TEXT("[TurnManager] 提案被拒：玩家 %d 无权操控 %s"),
			CallerPlayerIndex, *Entry.EntityId.ToString());
		return false;
	}

	if (Proposal.AbilityId == FName(TEXT("Move")))
	{
		return TryHandleMoveProposal(Proposal, Entry);
	}

	if (Proposal.AbilityId == FName(TEXT("Attack")))
	{
		return TryHandleAttackProposal(Proposal, Entry);
	}

	// 技能/攻击：M2 接入 GAS TryActivateAbility（此处仅校验行动预算）
	UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	UTCAttributeSet* Attributes = Registry ? Registry->FindAttributeSet(Entry.EntityId) : nullptr;
	if (Attributes && Attributes->GetActionPoints() < 1.f)
	{
		UE_LOG(LogTCCombat, Warning, TEXT("[TurnManager] 提案被拒：%s 行动已耗尽"), *Entry.EntityId.ToString());
		return false;
	}

	UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] 接受技能提案 %s（%s -> %s）"),
		*Proposal.AbilityId.ToString(), *Entry.EntityId.ToString(), *Proposal.TargetEntityId.ToString());
	return true;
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

void UTCTurnManagerSubsystem::EndCombat()
{
	if (Phase == ETCCombatPhase::Exploration)
	{
		return;
	}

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
		}
	}

	if (UTCWorldLedgerSubsystem* Ledger = World ? World->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr)
	{
		FTCWorldEvent Event;
		Event.EventTag = TCTags::WorldEvent::CombatEnded;
		Event.PayloadName = CurrentEncounterId;
		Ledger->EmitWorldEvent(Event);
	}

	InitiativeOrder.Reset();
	CombatantIds.Reset();
	ActiveIndex = INDEX_NONE;
	RoundNumber = 0;

	SetPhase(ETCCombatPhase::Exploration);
	UE_LOG(LogTCCombat, Log, TEXT("[TurnManager] 战斗结束，回切 NavMesh 探索"));
}

bool UTCTurnManagerSubsystem::IsEntityInCombat(const FTCEntityId& EntityId) const
{
	return IsInCombat() && CombatantIds.Contains(EntityId);
}
