// Copyright TheChiBaCity. All Rights Reserved.

#include "TCCharacterBase.h"
#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCSceneSetupSubsystem.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCGameplayTags.h"
#include "TCLog.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Net/UnrealNetwork.h"
#include "Engine/World.h"

ATCCharacterBase::ATCCharacterBase()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetReplicateMovement(true);

	GetCapsuleComponent()->InitCapsuleSize(42.f, 96.f);

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->bOrientRotationToMovement = true;
		Movement->RotationRate = FRotator(0.f, 480.f, 0.f);
		Movement->MaxWalkSpeed = 300.f;
		Movement->BrakingDecelerationWalking = 2000.f;
	}

	AbilitySystemComponent = CreateDefaultSubobject<UTCAbilitySystemComponent>(TEXT("AbilitySystem"));
	AbilitySystemComponent->SetIsReplicated(true);
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);

	AttributeSet = CreateDefaultSubobject<UTCAttributeSet>(TEXT("AttributeSet"));

	PlaceholderMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PlaceholderMesh"));
	PlaceholderMesh->SetupAttachment(GetCapsuleComponent());
	PlaceholderMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PlaceholderMesh->SetGenerateOverlapEvents(false);
	PlaceholderMesh->SetRelativeScale3D(FVector(0.84f, 0.84f, 1.92f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylinderMesh.Succeeded())
	{
		PlaceholderMesh->SetStaticMesh(CylinderMesh.Object);
	}

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 1200.f;
	CameraBoom->SetRelativeRotation(FRotator(-55.f, 0.f, 0.f));
	CameraBoom->bDoCollisionTest = false;
	CameraBoom->bUsePawnControlRotation = false;

	TopDownCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("TopDownCamera"));
	TopDownCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	TopDownCamera->bUsePawnControlRotation = false;
}

void ATCCharacterBase::BeginPlay()
{
	Super::BeginPlay();

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->InitAbilityActorInfo(this, this);
	}

	RegisterWithSubsystems();
	ApplyBaseAttributes();

	if (AttributeSet)
	{
		TWeakObjectPtr<ATCCharacterBase> WeakThis(this);
		AttributeSet->OnDamaged.AddLambda([WeakThis](float /*Damage*/, const FGameplayEffectContextHandle& /*Context*/)
		{
			ATCCharacterBase* Self = WeakThis.Get();
			if (Self && Self->HasAuthority() && Self->AttributeSet && Self->AttributeSet->GetHealth() <= 0.f)
			{
				Self->HandleDeath();
			}
		});
	}
}

void ATCCharacterBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		if (UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>())
		{
			Registry->UnregisterCharacter(EntityId);
		}
	}

	Super::EndPlay(EndPlayReason);
}

void ATCCharacterBase::RegisterWithSubsystems()
{
	UWorld* World = GetWorld();
	if (!World || !EntityId.IsValid())
	{
		return;
	}

	if (UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>())
	{
		Registry->RegisterCharacter(this, EntityId);
	}

	if (UTCSceneSetupSubsystem* SceneSetup = World->GetSubsystem<UTCSceneSetupSubsystem>())
	{
		SceneSetup->RegisterEntity(this, EntityId);
	}
}

void ATCCharacterBase::ApplyBaseAttributes()
{
	if (!HasAuthority() || !AttributeSet)
	{
		return;
	}

	AttributeSet->SetStrength(static_cast<float>(BaseStrength));
	AttributeSet->SetDexterity(static_cast<float>(BaseDexterity));
	AttributeSet->SetConstitution(static_cast<float>(BaseConstitution));
	AttributeSet->SetIntelligence(static_cast<float>(BaseIntelligence));
	AttributeSet->SetWisdom(static_cast<float>(BaseWisdom));
	AttributeSet->SetCharisma(static_cast<float>(BaseCharisma));

	const int32 ConMod = FMath::FloorToInt((static_cast<float>(BaseConstitution) - 10.f) / 2.f);
	const float MaxHealth = FMath::Max(1.f, static_cast<float>(10 + ConMod * 2 + BaseStrength / 2));
	AttributeSet->SetMaxHealth(MaxHealth);
	AttributeSet->SetHealth(MaxHealth);

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->MaxWalkSpeed = BaseWalkSpeed;
	}
}

void ATCCharacterBase::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->InitAbilityActorInfo(this, this);
	}
}

void ATCCharacterBase::OnRep_Controller()
{
	Super::OnRep_Controller();

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->InitAbilityActorInfo(this, this);
	}
}

void ATCCharacterBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ATCCharacterBase, EntityId);
	DOREPLIFETIME(ATCCharacterBase, FactionTag);
	DOREPLIFETIME(ATCCharacterBase, AssignedPlayerIndex);
}

UAbilitySystemComponent* ATCCharacterBase::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

int32 ATCCharacterBase::GetInitiativeBonus() const
{
	if (!AttributeSet)
	{
		return 0;
	}

	return FMath::RoundToInt(AttributeSet->GetInitiativeBonus());
}

bool ATCCharacterBase::IsCombatAlive() const
{
	if (!AttributeSet)
	{
		return true;
	}

	if (AttributeSet->GetHealth() <= 0.f)
	{
		return false;
	}

	return !(AbilitySystemComponent && AbilitySystemComponent->HasMatchingGameplayTag(TCTags::State::Dead));
}

void ATCCharacterBase::SetEntityIdFromString(const FString& InId)
{
	EntityId = FTCEntityId::FromString(InId);
}

void ATCCharacterBase::HandleDeath()
{
	if (!HasAuthority())
	{
		return;
	}

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->AddLooseGameplayTag(TCTags::State::Dead);
	}

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
		Movement->DisableMovement();
	}

	if (UWorld* World = GetWorld())
	{
		if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
		{
			Ledger->ConvertDeadNPCToCorpse(EntityId);
		}
	}

	UE_LOG(LogTCInteraction, Log, TEXT("[Character] %s 阵亡，已转尸体容器 Corpse_%s"),
		*EntityId.ToString(), *EntityId.ToString());
}
