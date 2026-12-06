// Copyright TheChiBaCity. All Rights Reserved.

#include "TCNPCCharacter.h"
#include "TCAbilitySystemComponent.h"
#include "TCCombatMovementComponent.h"
#include "TCCombatAIComponent.h"
#include "TCExplorationMovementComponent.h"
#include "TCGameplayTags.h"
#include "TCCharacterBase.h"
#include "TCTurnManagerSubsystem.h"
#include "TCFloatingCombatText.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"

ATCNPCCharacter::ATCNPCCharacter()
{
	FactionTag = TCTags::Faction::Guard;
	AssignedPlayerIndex = -1;

	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Minimal);

	CreateDefaultSubobject<UTCExplorationMovementComponent>(TEXT("ExplorationMovement"));
	CreateDefaultSubobject<UTCCombatMovementComponent>(TEXT("CombatMovement"));
	CreateDefaultSubobject<UTCCombatAIComponent>(TEXT("CombatAI"));

	// 探索期警戒只需要低频 Tick：0.25s 一次做转身，不影响战斗逻辑
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	PrimaryActorTick.TickInterval = 0.25f;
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

void ATCNPCCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	UWorld* World = GetWorld();
	if (!World || !IsCombatAlive())
	{
		return;
	}

	// 战斗中守卫的朝向由 AI 决策接管，这里只负责"探索期不是雕像"
	if (const UTCTurnManagerSubsystem* TurnManager = World->GetSubsystem<UTCTurnManagerSubsystem>())
	{
		if (TurnManager->IsInCombat())
		{
			return;
		}
	}

	ATCCharacterBase* NearestParty = nullptr;
	float NearestDistSq = FMath::Square(WarnRadiusCm);
	for (TActorIterator<ATCCharacterBase> It(World); It; ++It)
	{
		ATCCharacterBase* Candidate = *It;
		if (!Candidate || Candidate == this || !Candidate->IsCombatAlive())
		{
			continue;
		}
		if (Candidate->GetAssignedPlayerIndex() < 0 || Candidate->GetFactionTag() == FactionTag)
		{
			continue;
		}

		const float DistSq = FVector::DistSquared2D(Candidate->GetActorLocation(), GetActorLocation());

		// 守卫不会隔空盯着一个没被发现的潜行者：只有贴脸（CloseAwarenessCm 内）才会引起转身
		if (Candidate->IsStealthMode() && DistSq > FMath::Square(CloseAwarenessCm))
		{
			continue;
		}

		if (DistSq < NearestDistSq)
		{
			NearestDistSq = DistSq;
			NearestParty = Candidate;
		}
	}

	if (!NearestParty)
	{
		bHasWarnedIntruder = false;
		return;
	}

	// 只转 Yaw：面向入侵者，读作"他注意到你了"，但不改任何遭遇/警戒规则（Q3 口径：表现先行）
	FVector ToParty = NearestParty->GetActorLocation() - GetActorLocation();
	ToParty.Z = 0.f;
	if (!ToParty.IsNearlyZero())
	{
		const FRotator Current = GetActorRotation();
		const FRotator Desired(0.f, ToParty.Rotation().Yaw, 0.f);
		SetActorRotation(FMath::RInterpTo(Current, Desired, DeltaSeconds, 6.f));
	}

	// 第一次贴近时喝止一句（纯表现，不影响对话与遭遇触发）
	if (!bHasWarnedIntruder && NearestDistSq <= FMath::Square(WarnVoiceRadiusCm))
	{
		bHasWarnedIntruder = true;
		ATCFloatingCombatText::Spawn(this,
			GetActorLocation() + FVector(0.f, 0.f, 120.f),
			FText::FromString(TEXT("站住。")),
			FLinearColor(0.92f, 0.86f, 0.72f, 1.f), 26, 1.3f);
	}
}
