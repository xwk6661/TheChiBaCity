// Copyright TheChiBaCity. All Rights Reserved.

#include "TCCharacterRegistrySubsystem.h"
#include "TCItemCatalog.h"
#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCGameplayTags.h"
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

	// 回填归属实体：ASC 需要它来跨 ASC 按来源清理专注效果（祝福术挂在队友 ASC 上）
	if (UTCAbilitySystemComponent* ASC = FindAbilitySystem(EntityId))
	{
		ASC->SetOwnerEntityId(EntityId);
	}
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
			// 死亡是标签状态而非属性，必须显式入档：否则读档后角色会以 0 HP 的"活人"身份复活
			Item->SetBoolField(TEXT("Dead"), ASC->HasMatchingGameplayTag(TCTags::State::Dead));
			// 倒地濒死同样是标签状态：入档以便读档还原"昏迷待救"而非误判为阵亡或满血清醒
			Item->SetBoolField(TEXT("Downed"), ASC->HasMatchingGameplayTag(TCTags::State::Unconscious));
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

	// 车卡结果随存档持久化：否则读档后只剩属性，职业名与动作集会退回默认卡
	FTCCharacterCard PlayerCard;
	if (UTCItemCatalog::GetPlayerCharacterCard(PlayerCard))
	{
		TSharedPtr<FJsonObject> CardJson = MakeShared<FJsonObject>();
		CardJson->SetStringField(TEXT("ClassId"), PlayerCard.ClassId.ToString());
		CardJson->SetStringField(TEXT("DisplayName"), PlayerCard.DisplayName);
		Section->SetObjectField(TEXT("PlayerCard"), CardJson);
	}
	OutSection = Section;
	return true;
}

bool UTCCharacterRegistrySubsystem::ImportSaveSection(const TSharedPtr<FJsonObject>& InSection)
{
	if (!InSection.IsValid())
	{
		return false;
	}

	// 先还原车卡，再回灌属性：动作集与职业名都从目录取，晚于这一步会读到默认卡
	{
		const TSharedPtr<FJsonObject>* CardObj = nullptr;
		if (InSection->TryGetObjectField(TEXT("PlayerCard"), CardObj) && CardObj && (*CardObj).IsValid())
		{
			FString ClassId;
			FString DisplayName;
			(*CardObj)->TryGetStringField(TEXT("ClassId"), ClassId);
			(*CardObj)->TryGetStringField(TEXT("DisplayName"), DisplayName);

			if (const FTCClassCard* Class = UTCItemCatalog::FindClassCard(FName(*ClassId)))
			{
				UTCItemCatalog::ApplyPlayerCharacterCard(
					UTCItemCatalog::MakePlayerCardFromClass(*Class, DisplayName));
			}
		}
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

		// 存活状态以存档为准。旧档没有 Dead 字段时按 HP <= 0 推断。
		// 同局读档：阵亡角色若在存档里还活着，移除标签即可复活（角色侧监听标签变化恢复移动/碰撞/动画）。
		bool bSavedDead = false;
		if (!(*Item)->TryGetBoolField(TEXT("Dead"), bSavedDead))
		{
			bSavedDead = Attributes->GetHealth() <= 0.f;
		}
		const bool bIsDeadNow = ASC->HasMatchingGameplayTag(TCTags::State::Dead);
		if (bSavedDead && !bIsDeadNow)
		{
			ASC->AddLooseGameplayTag(TCTags::State::Dead);
		}
		else if (!bSavedDead && bIsDeadNow)
		{
			// 回滚到死亡之前：同时清掉死亡期间残留的回合内状态
			ASC->RemoveAllTurnEffects();
			ASC->RemoveLooseGameplayTag(TCTags::State::Dead);
			UE_LOG(LogTCRPG, Log, TEXT("[CharacterRegistry] 读档：%s 由死亡状态恢复为存活"), *EntityIdString);
		}

		// 倒地濒死状态还原：未阵亡但存档为昏迷 / 0 HP → 挂 Unconscious（旧档 Health<=0 已按 Dead 处理）
		bool bSavedDowned = false;
		(*Item)->TryGetBoolField(TEXT("Downed"), bSavedDowned);
		const bool bShouldBeDowned = !bSavedDead && (bSavedDowned || Attributes->GetHealth() <= 0.f);
		const bool bIsDownedNow = ASC->HasMatchingGameplayTag(TCTags::State::Unconscious);
		if (bShouldBeDowned && !bIsDownedNow)
		{
			ASC->AddLooseGameplayTag(TCTags::State::Unconscious);
		}
		else if (!bShouldBeDowned && bIsDownedNow)
		{
			ASC->RemoveLooseGameplayTag(TCTags::State::Unconscious);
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
