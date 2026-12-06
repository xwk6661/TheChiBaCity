// Copyright TheChiBaCity. All Rights Reserved.

#include "TCExitZone.h"
#include "TCCharacterBase.h"
#include "TCSceneSetupSubsystem.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCSaveSubsystem.h"
#include "TCGameplayTags.h"
#include "TCLog.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"

ATCExitZone::ATCExitZone()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	SetRootComponent(TriggerBox);
	TriggerBox->SetBoxExtent(FVector(100.f, 100.f, 90.f));
	TriggerBox->SetMobility(EComponentMobility::Movable);
	TriggerBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	TriggerBox->SetCollisionObjectType(ECC_WorldDynamic);
	TriggerBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	TriggerBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	TriggerBox->SetGenerateOverlapEvents(true);
	TriggerBox->SetHiddenInGame(true);
}

void ATCExitZone::SetEntityIdFromString(const FString& InId)
{
	EntityId = FTCEntityId::FromString(InId);
}

FName ATCExitZone::GetCompletionFactName() const
{
	if (!CompletionFact.IsNone())
	{
		return CompletionFact;
	}
	return FName(*FString::Printf(TEXT("%s_Cleared"), *EntityId.Id.ToString()));
}

void ATCExitZone::BeginPlay()
{
	Super::BeginPlay();

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (UTCSceneSetupSubsystem* SceneSetup = World->GetSubsystem<UTCSceneSetupSubsystem>())
	{
		SceneSetup->RegisterEntity(this, EntityId);
	}

	// 读档 / 重进关卡后以账本里的通关事实为准，避免同一出口重复结算
	if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
	{
		bCompleted = Ledger->GetFact(GetCompletionFactName()) > 0;
	}

	if (HasAuthority())
	{
		TriggerBox->OnComponentBeginOverlap.AddDynamic(this, &ATCExitZone::HandleOverlapBegin);
	}
}

void ATCExitZone::HandleOverlapBegin(UPrimitiveComponent* /*OverlappedComponent*/, AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/, int32 /*OtherBodyIndex*/, bool /*bFromSweep*/, const FHitResult& /*SweepResult*/)
{
	const ATCCharacterBase* Entrant = Cast<ATCCharacterBase>(OtherActor);

	// 只有小队成员会触发结算（敌人走进出口不算通关）；倒地/阵亡的成员也不算
	if (!Entrant || Entrant->GetAssignedPlayerIndex() < 0 || !Entrant->IsCombatAlive())
	{
		return;
	}

	EvaluateCompletion(Entrant->GetEntityId());
}

void ATCExitZone::EvaluateCompletion(const FTCEntityId& EntrantId)
{
	if (!HasAuthority() || bCompleted || !EntrantId.IsValid())
	{
		return;
	}

	UWorld* World = GetWorld();
	UTCWorldLedgerSubsystem* Ledger = World ? World->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr;
	if (!World || !Ledger)
	{
		return;
	}

	// 以账本事实为准去重：读入"通关后自动存档"时角色会被放回触发区内并再次触发重叠，
	// 只靠内存标记（BeginPlay 时事实尚未回灌）会让结算与自动存档再来一遍
	const FName ResolvedFact = GetCompletionFactName();
	if (bCompleted || Ledger->GetFact(ResolvedFact) > 0)
	{
		bCompleted = true;
		return;
	}

	if (!RequiredFact.IsNone() && Ledger->GetFact(RequiredFact) <= 0)
	{
		UE_LOG(LogTCInteraction, Log, TEXT("[Exit] %s 前置事实 %s 未成立，不结算"), *EntityId.ToString(), *RequiredFact.ToString());
		return;
	}

	Ledger->SetFact(ResolvedFact, 1);
	bCompleted = true;

	FTCWorldEvent Event;
	Event.EventTag = TCTags::WorldEvent::LevelCompleted;
	Event.InstigatorId = EntrantId;
	Event.TargetId = EntityId;
	Event.PayloadName = EntityId.Id;
	Ledger->EmitWorldEvent(Event);

	// 通关即自动存档（滚动槽）：结算卡关闭后即便误操作也能从通关点继续
	if (const UGameInstance* GameInstance = World->GetGameInstance())
	{
		if (UTCSaveSubsystem* SaveSubsystem = GameInstance->GetSubsystem<UTCSaveSubsystem>())
		{
			FString AutoSaveError;
			if (!SaveSubsystem->AutoSave(AutoSaveError))
			{
				UE_LOG(LogTCInteraction, Warning, TEXT("[Exit] 通关自动存档失败：%s"), *AutoSaveError);
			}
		}
	}

	UE_LOG(LogTCInteraction, Log, TEXT("[Exit] %s 由 %s 触发通关（事实 %s）"),
		*EntityId.ToString(), *EntrantId.ToString(), *ResolvedFact.ToString());
}
