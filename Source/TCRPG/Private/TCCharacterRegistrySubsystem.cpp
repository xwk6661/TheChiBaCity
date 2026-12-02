// Copyright TheChiBaCity. All Rights Reserved.

#include "TCCharacterRegistrySubsystem.h"
#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCLog.h"
#include "Dom/JsonObject.h"
#include "GameFramework/Actor.h"
#include "AbilitySystemInterface.h"
#include "Engine/World.h"

bool UTCCharacterRegistrySubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}

	const UWorld* World = Cast<UWorld>(Outer);
	return World != nullptr
		&& (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UTCCharacterRegistrySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	UE_LOG(LogTCRPG, Log, TEXT("[CharacterRegistry] 初始化完成"));
}

bool UTCCharacterRegistrySubsystem::RegisterCharacter(AActor* Actor, const FTCEntityId& EntityId)
{
	if (!IsValid(Actor) || !EntityId.IsValid())
	{
		return false;
	}

	if (TObjectPtr<AActor>* Existing = Characters.Find(EntityId))
	{
		if (Existing->Get() != Actor)
		{
			UE_LOG(LogTCRPG, Error, TEXT("[CharacterRegistry] EntityId %s 已被 %s 占用"),
				*EntityId.ToString(), *GetNameSafe(Existing->Get()));
			return false;
		}
		return true;
	}

	Characters.Add(EntityId, Actor);
	return true;
}

void UTCCharacterRegistrySubsystem::UnregisterCharacter(const FTCEntityId& EntityId)
{
	Characters.Remove(EntityId);
}

AActor* UTCCharacterRegistrySubsystem::FindCharacter(const FTCEntityId& EntityId) const
{
	const TObjectPtr<AActor>* Found = Characters.Find(EntityId);
	return Found ? Found->Get() : nullptr;
}

UTCAbilitySystemComponent* UTCCharacterRegistrySubsystem::FindAbilitySystem(const FTCEntityId& EntityId) const
{
	AActor* Actor = FindCharacter(EntityId);
	if (!Actor)
	{
		return nullptr;
	}

	if (IAbilitySystemInterface* ASI = Cast<IAbilitySystemInterface>(Actor))
	{
		return Cast<UTCAbilitySystemComponent>(ASI->GetAbilitySystemComponent());
	}

	return Actor->FindComponentByClass<UTCAbilitySystemComponent>();
}

UTCAttributeSet* UTCCharacterRegistrySubsystem::FindAttributeSet(const FTCEntityId& EntityId) const
{
	if (const UTCAbilitySystemComponent* ASC = FindAbilitySystem(EntityId))
	{
		return const_cast<UTCAttributeSet*>(ASC->GetSet<UTCAttributeSet>());
	}

	return nullptr;
}

TArray<FTCEntityId> UTCCharacterRegistrySubsystem::GetAllEntityIds() const
{
	TArray<FTCEntityId> Result;
	Characters.GetKeys(Result);
	return Result;
}

FName UTCCharacterRegistrySubsystem::GetSaveParticipantId() const
{
	return FName(TEXT("TCRPG.Characters"));
}

bool UTCCharacterRegistrySubsystem::ExportSaveSection(TSharedPtr<FJsonObject>& OutSection) const
{
	TArray<TSharedPtr<FJsonValue>> EntitiesArray;

	for (const TPair<FTCEntityId, TObjectPtr<AActor>>& Pair : Characters)
	{
		AActor* Actor = Pair.Value.Get();
		if (!IsValid(Actor))
		{
			continue;
		}

		const UTCAbilitySystemComponent* ASC = FindAbilitySystem(Pair.Key);
		const UTCAttributeSet* Attributes = ASC ? ASC->GetSet<UTCAttributeSet>() : nullptr;

		TSharedPtr<FJsonObject> Item = MakeShared<FJsonObject>();
		Item->SetStringField(TEXT("EntityId"), Pair.Key.ToString());

		if (Attributes)
		{
			Item->SetNumberField(TEXT("Health"), Attributes->GetHealth());
			Item->SetNumberField(TEXT("MaxHealth"), Attributes->GetMaxHealth());
			Item->SetNumberField(TEXT("TempHealth"), Attributes->GetTempHealth());
			Item->SetNumberField(TEXT("Strength"), Attributes->GetStrength());
			Item->SetNumberField(TEXT("Dexterity"), Attributes->GetDexterity());
			Item->SetNumberField(TEXT("Constitution"), Attributes->GetConstitution());
			Item->SetNumberField(TEXT("Intelligence"), Attributes->GetIntelligence());
			Item->SetNumberField(TEXT("Wisdom"), Attributes->GetWisdom());
			Item->SetNumberField(TEXT("Charisma"), Attributes->GetCharisma());
			Item->SetNumberField(TEXT("MovementBudgetUnits"), Attributes->GetMovementBudgetUnits());
			Item->SetNumberField(TEXT("ActionPoints"), Attributes->GetActionPoints());
			Item->SetNumberField(TEXT("BonusActionPoints"), Attributes->GetBonusActionPoints());
			Item->SetNumberField(TEXT("ReactionPoints"), Attributes->GetReactionPoints());
			Item->SetNumberField(TEXT("SpellSlot_Lv1"), Attributes->GetSpellSlot_Lv1());
			Item->SetNumberField(TEXT("SpellSlot_Lv2"), Attributes->GetSpellSlot_Lv2());
			Item->SetNumberField(TEXT("SpellSlot_Lv3"), Attributes->GetSpellSlot_Lv3());
		}

		const FVector Location = Actor->GetActorLocation();
		const FRotator Rotation = Actor->GetActorRotation();
		TSharedPtr<FJsonObject> Transform = MakeShared<FJsonObject>();
		Transform->SetNumberField(TEXT("X"), Location.X);
		Transform->SetNumberField(TEXT("Y"), Location.Y);
		Transform->SetNumberField(TEXT("Z"), Location.Z);
		Transform->SetNumberField(TEXT("Yaw"), Rotation.Yaw);
		Item->SetObjectField(TEXT("Transform"), Transform);

		EntitiesArray.Add(MakeShared<FJsonValueObject>(Item));
	}

	TSharedPtr<FJsonObject> Section = MakeShared<FJsonObject>();
	Section->SetArrayField(TEXT("Entities"), EntitiesArray);
	OutSection = Section;
	return true;
}

bool UTCCharacterRegistrySubsystem::ImportSaveSection(const TSharedPtr<FJsonObject>& InSection)
{
	if (!InSection.IsValid())
	{
		return false;
	}

	const TArray<TSharedPtr<FJsonValue>>* EntitiesArray = nullptr;
	if (!InSection->TryGetArrayField(TEXT("Entities"), EntitiesArray) || !EntitiesArray)
	{
		return true;
	}

	for (const TSharedPtr<FJsonValue>& Value : *EntitiesArray)
	{
		const TSharedPtr<FJsonObject>* Item = nullptr;
		if (!Value.IsValid() || !Value->TryGetObject(Item) || !Item)
		{
			continue;
		}

		FString EntityIdString;
		if (!(*Item)->TryGetStringField(TEXT("EntityId"), EntityIdString))
		{
			continue;
		}

		const FTCEntityId EntityId{ FName(*EntityIdString) };
		UTCAbilitySystemComponent* ASC = FindAbilitySystem(EntityId);
		UTCAttributeSet* Attributes = FindAttributeSet(EntityId);
		AActor* Actor = FindCharacter(EntityId);

		if (!ASC || !Attributes || !Actor)
		{
			UE_LOG(LogTCRPG, Warning, TEXT("[CharacterRegistry] 读档时实体 %s 不存在，跳过属性回灌"), *EntityIdString);
			continue;
		}

		float Number = 0.f;
		if ((*Item)->TryGetNumberField(TEXT("MaxHealth"), Number))
		{
			Attributes->SetMaxHealth(Number);
		}
		if ((*Item)->TryGetNumberField(TEXT("Health"), Number))
		{
			Attributes->SetHealth(Number);
		}
		if ((*Item)->TryGetNumberField(TEXT("TempHealth"), Number))
		{
			Attributes->SetTempHealth(Number);
		}
		if ((*Item)->TryGetNumberField(TEXT("Strength"), Number))
		{
			Attributes->SetStrength(Number);
		}
		if ((*Item)->TryGetNumberField(TEXT("Dexterity"), Number))
		{
			Attributes->SetDexterity(Number);
		}
		if ((*Item)->TryGetNumberField(TEXT("Constitution"), Number))
		{
			Attributes->SetConstitution(Number);
		}
		if ((*Item)->TryGetNumberField(TEXT("Intelligence"), Number))
		{
			Attributes->SetIntelligence(Number);
		}
		if ((*Item)->TryGetNumberField(TEXT("Wisdom"), Number))
		{
			Attributes->SetWisdom(Number);
		}
		if ((*Item)->TryGetNumberField(TEXT("Charisma"), Number))
		{
			Attributes->SetCharisma(Number);
		}
		if ((*Item)->TryGetNumberField(TEXT("MovementBudgetUnits"), Number))
		{
			Attributes->SetMovementBudgetUnits(Number);
		}
		if ((*Item)->TryGetNumberField(TEXT("ActionPoints"), Number))
		{
			Attributes->SetActionPoints(Number);
		}
		if ((*Item)->TryGetNumberField(TEXT("BonusActionPoints"), Number))
		{
			Attributes->SetBonusActionPoints(Number);
		}
		if ((*Item)->TryGetNumberField(TEXT("ReactionPoints"), Number))
		{
			Attributes->SetReactionPoints(Number);
		}
		if ((*Item)->TryGetNumberField(TEXT("SpellSlot_Lv1"), Number))
		{
			Attributes->SetSpellSlot_Lv1(Number);
		}
		if ((*Item)->TryGetNumberField(TEXT("SpellSlot_Lv2"), Number))
		{
			Attributes->SetSpellSlot_Lv2(Number);
		}
		if ((*Item)->TryGetNumberField(TEXT("SpellSlot_Lv3"), Number))
		{
			Attributes->SetSpellSlot_Lv3(Number);
		}

		const TSharedPtr<FJsonObject>* Transform = nullptr;
		if ((*Item)->TryGetObjectField(TEXT("Transform"), Transform) && Transform && Transform->IsValid())
		{
			FVector Location = Actor->GetActorLocation();
			double Value2 = 0.0;
			if ((*Transform)->TryGetNumberField(TEXT("X"), Value2)) { Location.X = Value2; }
			if ((*Transform)->TryGetNumberField(TEXT("Y"), Value2)) { Location.Y = Value2; }
			if ((*Transform)->TryGetNumberField(TEXT("Z"), Value2)) { Location.Z = Value2; }
			Actor->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
		}
	}

	return true;
}
