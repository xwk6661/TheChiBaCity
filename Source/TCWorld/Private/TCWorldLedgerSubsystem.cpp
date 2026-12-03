// Copyright TheChiBaCity. All Rights Reserved.

#include "TCWorldLedgerSubsystem.h"
#include "TCGameplayTags.h"
#include "TCServiceRegistry.h"
#include "TCLog.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "GameplayTagContainer.h"
#include "Engine/World.h"

namespace TCWorldLedgerJson
{
	static const FString KeyFacts(TEXT("Facts"));
	static const FString KeyAlert(TEXT("AlertLevels"));
	static const FString KeyPersona(TEXT("Persona"));
	static const FString KeyChecks(TEXT("Checks"));
	static const FString KeyContainers(TEXT("Containers"));
	static const FString KeyQuests(TEXT("Quests"));
	static const FString KeyCorpses(TEXT("Corpses"));

	static FString AlertToString(ETCAlertLevel Level)
	{
		switch (Level)
		{
		case ETCAlertLevel::Suspicious:
			return TEXT("Suspicious");
		case ETCAlertLevel::Hostile:
			return TEXT("Hostile");
		default:
			return TEXT("Calm");
		}
	}

	static ETCAlertLevel AlertFromString(const FString& Value)
	{
		if (Value.Equals(TEXT("Suspicious"), ESearchCase::IgnoreCase))
		{
			return ETCAlertLevel::Suspicious;
		}
		if (Value.Equals(TEXT("Hostile"), ESearchCase::IgnoreCase))
		{
			return ETCAlertLevel::Hostile;
		}
		return ETCAlertLevel::Calm;
	}
}

bool UTCWorldLedgerSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}

	const UWorld* World = Cast<UWorld>(Outer);
	return World != nullptr
		&& (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UTCWorldLedgerSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	if (UTCServiceRegistry* Registry = GetWorld() ? GetWorld()->GetSubsystem<UTCServiceRegistry>() : nullptr)
	{
		Registry->RegisterService(TCServiceKeys::WorldLedger, this);
	}

	UE_LOG(LogTCWorld, Log, TEXT("[WorldLedger] 初始化完成"));
}

void UTCWorldLedgerSubsystem::Deinitialize()
{
	if (UTCServiceRegistry* Registry = GetWorld() ? GetWorld()->GetSubsystem<UTCServiceRegistry>() : nullptr)
	{
		Registry->UnregisterService(TCServiceKeys::WorldLedger, this);
	}

	Super::Deinitialize();
}

void UTCWorldLedgerSubsystem::SetFact(FName FactKey, int32 Value)
{
	if (FactKey.IsNone())
	{
		return;
	}

	Facts.Add(FactKey, Value);
	UE_LOG(LogTCWorld, Verbose, TEXT("[WorldLedger] Fact %s = %d"), *FactKey.ToString(), Value);
}

int32 UTCWorldLedgerSubsystem::GetFact(FName FactKey) const
{
	const int32* Found = Facts.Find(FactKey);
	return Found ? *Found : 0;
}

void UTCWorldLedgerSubsystem::SetNPCAlertLevel(const FTCEntityId& EntityId, ETCAlertLevel NewLevel)
{
	if (!EntityId.IsValid())
	{
		return;
	}

	AlertLevels.Add(EntityId, NewLevel);
}

ETCAlertLevel UTCWorldLedgerSubsystem::GetNPCAlertLevel(const FTCEntityId& EntityId) const
{
	const ETCAlertLevel* Found = AlertLevels.Find(EntityId);
	return Found ? *Found : ETCAlertLevel::Calm;
}

void UTCWorldLedgerSubsystem::AddPersonaTag(const FTCEntityId& EntityId, FGameplayTag PersonaTag)
{
	if (!EntityId.IsValid() || !PersonaTag.IsValid())
	{
		return;
	}

	PersonaTags.FindOrAdd(EntityId).AddTag(PersonaTag);
}

FGameplayTagContainer UTCWorldLedgerSubsystem::GetPersonaTags(const FTCEntityId& EntityId) const
{
	const FGameplayTagContainer* Found = PersonaTags.Find(EntityId);
	return Found ? *Found : FGameplayTagContainer();
}

void UTCWorldLedgerSubsystem::RecordDialogueCheckAttempt(FName CheckId, const FTCEntityId& EntityId, int32 SkillRank, bool bPassed, bool bUnlocked)
{
	if (CheckId.IsNone())
	{
		return;
	}

	FTCCheckLedgerEntry& Entry = CheckLedger.FindOrAdd(CheckId);
	Entry.CheckId = CheckId;
	Entry.EntityId = EntityId;
	Entry.LastAttemptSkillRank = SkillRank;
	Entry.bPassed = bPassed;
	Entry.bUnlocked = Entry.bUnlocked || bUnlocked || bPassed;
	Entry.AttemptCount += 1;

	UE_LOG(LogTCWorld, Log, TEXT("[WorldLedger] Check %s attempt#%d rank=%d passed=%d unlocked=%d"),
		*CheckId.ToString(), Entry.AttemptCount, SkillRank, bPassed ? 1 : 0, Entry.bUnlocked ? 1 : 0);
}

const FTCCheckLedgerEntry* UTCWorldLedgerSubsystem::FindCheckEntry(FName CheckId) const
{
	return CheckLedger.Find(CheckId);
}

bool UTCWorldLedgerSubsystem::IsCheckUnlocked(FName CheckId) const
{
	const FTCCheckLedgerEntry* Entry = CheckLedger.Find(CheckId);
	return Entry && Entry->bUnlocked;
}

void UTCWorldLedgerSubsystem::RegisterContainer(FName ContainerId, const FTCContainerRecord& Record)
{
	if (ContainerId.IsNone())
	{
		return;
	}

	Containers.Add(ContainerId, Record);
}

void UTCWorldLedgerSubsystem::AddItemToContainer(FName ContainerId, FName ItemId, int32 Count)
{
	if (ContainerId.IsNone() || ItemId.IsNone() || Count <= 0)
	{
		return;
	}

	FTCContainerRecord& Record = Containers.FindOrAdd(ContainerId);
	Record.Items.FindOrAdd(ItemId) += Count;
}

int32 UTCWorldLedgerSubsystem::LootAllItems(FName FromContainer, FName ToContainer)
{
	FTCContainerRecord* Source = Containers.Find(FromContainer);
	if (!Source || Source->Items.Num() == 0)
	{
		return 0;
	}

	TArray<TPair<FName, int32>> Entries;
	for (const TPair<FName, int32>& Pair : Source->Items)
	{
		if (Pair.Value > 0)
		{
			Entries.Add(Pair);
		}
	}

	int32 MovedKinds = 0;
	for (const TPair<FName, int32>& Pair : Entries)
	{
		if (MoveItem(FromContainer, ToContainer, Pair.Key, Pair.Value))
		{
			++MovedKinds;
		}
	}

	return MovedKinds;
}

int32 UTCWorldLedgerSubsystem::GetItemCount(FName ContainerId, FName ItemId) const
{
	const FTCContainerRecord* Record = Containers.Find(ContainerId);
	if (!Record)
	{
		return 0;
	}

	const int32* Count = Record->Items.Find(ItemId);
	return Count ? *Count : 0;
}

bool UTCWorldLedgerSubsystem::MoveItem(FName FromContainer, FName ToContainer, FName ItemId, int32 Count)
{
	if (ItemId.IsNone() || Count <= 0)
	{
		return false;
	}

	FTCContainerRecord* Source = Containers.Find(FromContainer);
	if (!Source)
	{
		UE_LOG(LogTCWorld, Warning, TEXT("[WorldLedger] MoveItem 失败：源容器 %s 不存在"), *FromContainer.ToString());
		return false;
	}

	int32& SourceCount = Source->Items.FindOrAdd(ItemId);
	if (SourceCount < Count)
	{
		UE_LOG(LogTCWorld, Warning, TEXT("[WorldLedger] MoveItem 失败：%s 内 %s 不足（%d < %d）"),
			*FromContainer.ToString(), *ItemId.ToString(), SourceCount, Count);
		return false;
	}

	SourceCount -= Count;
	if (SourceCount <= 0)
	{
		Source->Items.Remove(ItemId);
	}

	FTCContainerRecord& Target = Containers.FindOrAdd(ToContainer);
	Target.Items.FindOrAdd(ItemId) += Count;

	FTCWorldEvent Event;
	Event.EventTag = TCTags::WorldEvent::ItemMoved;
	Event.PayloadName = ItemId;
	Event.PayloadInt = Count;
	EmitWorldEvent(Event);

	return true;
}

bool UTCWorldLedgerSubsystem::ConvertDeadNPCToCorpse(const FTCEntityId& EntityId)
{
	if (!EntityId.IsValid() || Corpses.Contains(EntityId))
	{
		return false;
	}

	Corpses.Add(EntityId);

	FTCContainerRecord Record;
	Record.bIsCorpse = true;
	Record.OwnerEntityId = EntityId;
	RegisterContainer(FName(*FString::Printf(TEXT("Corpse_%s"), *EntityId.ToString())), Record);

	FTCWorldEvent Event;
	Event.EventTag = TCTags::WorldEvent::EntityDied;
	Event.TargetId = EntityId;
	EmitWorldEvent(Event);

	return true;
}

bool UTCWorldLedgerSubsystem::HasCorpse(const FTCEntityId& EntityId) const
{
	return Corpses.Contains(EntityId);
}

void UTCWorldLedgerSubsystem::AdvanceQuestStage(FName QuestId, FName StageId)
{
	if (QuestId.IsNone())
	{
		return;
	}

	QuestStages.Add(QuestId, StageId);

	FTCWorldEvent Event;
	Event.EventTag = TCTags::WorldEvent::QuestAdvanced;
	Event.PayloadName = QuestId;
	EmitWorldEvent(Event);
}

void UTCWorldLedgerSubsystem::EmitWorldEvent(const FTCWorldEvent& Event)
{
	FTCWorldEvent MutableEvent = Event;
	if (MutableEvent.TurnOrServerTick == 0 && GetWorld())
	{
		MutableEvent.TurnOrServerTick = static_cast<int64>(GetWorld()->GetTimeSeconds() * 1000.0);
	}

	UE_LOG(LogTCWorld, Verbose, TEXT("[WorldLedger] Event %s payload=%s int=%d"),
		*MutableEvent.EventTag.ToString(), *MutableEvent.PayloadName.ToString(), MutableEvent.PayloadInt);

	OnWorldEventEmitted.Broadcast(MutableEvent);
}

FName UTCWorldLedgerSubsystem::GetSaveParticipantId() const
{
	return FName(TEXT("TCWorldLedger"));
}

bool UTCWorldLedgerSubsystem::ExportSaveSection(TSharedPtr<FJsonObject>& OutSection) const
{
	TSharedPtr<FJsonObject> Section = MakeShared<FJsonObject>();

	TSharedPtr<FJsonObject> FactsJson = MakeShared<FJsonObject>();
	for (const TPair<FName, int32>& Pair : Facts)
	{
		FactsJson->SetNumberField(Pair.Key.ToString(), Pair.Value);
	}
	Section->SetObjectField(TCWorldLedgerJson::KeyFacts, FactsJson);

	TArray<TSharedPtr<FJsonValue>> AlertArray;
	for (const TPair<FTCEntityId, ETCAlertLevel>& Pair : AlertLevels)
	{
		TSharedPtr<FJsonObject> Item = MakeShared<FJsonObject>();
		Item->SetStringField(TEXT("Id"), Pair.Key.ToString());
		Item->SetStringField(TEXT("Level"), TCWorldLedgerJson::AlertToString(Pair.Value));
		AlertArray.Add(MakeShared<FJsonValueObject>(Item));
	}
	Section->SetArrayField(TCWorldLedgerJson::KeyAlert, AlertArray);

	TArray<TSharedPtr<FJsonValue>> PersonaArray;
	for (const TPair<FTCEntityId, FGameplayTagContainer>& Pair : PersonaTags)
	{
		TSharedPtr<FJsonObject> Item = MakeShared<FJsonObject>();
		Item->SetStringField(TEXT("Id"), Pair.Key.ToString());
		TArray<TSharedPtr<FJsonValue>> TagArray;
		for (const FGameplayTag& Tag : Pair.Value)
		{
			TagArray.Add(MakeShared<FJsonValueString>(Tag.ToString()));
		}
		Item->SetArrayField(TEXT("Tags"), TagArray);
		PersonaArray.Add(MakeShared<FJsonValueObject>(Item));
	}
	Section->SetArrayField(TCWorldLedgerJson::KeyPersona, PersonaArray);

	TArray<TSharedPtr<FJsonValue>> CheckArray;
	for (const TPair<FName, FTCCheckLedgerEntry>& Pair : CheckLedger)
	{
		TSharedPtr<FJsonObject> Item = MakeShared<FJsonObject>();
		Item->SetStringField(TEXT("CheckId"), Pair.Value.CheckId.ToString());
		Item->SetStringField(TEXT("EntityId"), Pair.Value.EntityId.ToString());
		Item->SetNumberField(TEXT("SkillRank"), Pair.Value.LastAttemptSkillRank);
		Item->SetBoolField(TEXT("Passed"), Pair.Value.bPassed);
		Item->SetBoolField(TEXT("Unlocked"), Pair.Value.bUnlocked);
		Item->SetNumberField(TEXT("Attempts"), Pair.Value.AttemptCount);
		CheckArray.Add(MakeShared<FJsonValueObject>(Item));
	}
	Section->SetArrayField(TCWorldLedgerJson::KeyChecks, CheckArray);

	TArray<TSharedPtr<FJsonValue>> ContainerArray;
	for (const TPair<FName, FTCContainerRecord>& Pair : Containers)
	{
		TSharedPtr<FJsonObject> Item = MakeShared<FJsonObject>();
		Item->SetStringField(TEXT("Id"), Pair.Key.ToString());
		Item->SetBoolField(TEXT("IsCorpse"), Pair.Value.bIsCorpse);
		Item->SetStringField(TEXT("Owner"), Pair.Value.OwnerEntityId.ToString());

		TSharedPtr<FJsonObject> ItemsJson = MakeShared<FJsonObject>();
		for (const TPair<FName, int32>& ItemPair : Pair.Value.Items)
		{
			ItemsJson->SetNumberField(ItemPair.Key.ToString(), ItemPair.Value);
		}
		Item->SetObjectField(TEXT("Items"), ItemsJson);
		ContainerArray.Add(MakeShared<FJsonValueObject>(Item));
	}
	Section->SetArrayField(TCWorldLedgerJson::KeyContainers, ContainerArray);

	TSharedPtr<FJsonObject> QuestsJson = MakeShared<FJsonObject>();
	for (const TPair<FName, FName>& Pair : QuestStages)
	{
		QuestsJson->SetStringField(Pair.Key.ToString(), Pair.Value.ToString());
	}
	Section->SetObjectField(TCWorldLedgerJson::KeyQuests, QuestsJson);

	TArray<TSharedPtr<FJsonValue>> CorpseArray;
	for (const FTCEntityId& Id : Corpses)
	{
		CorpseArray.Add(MakeShared<FJsonValueString>(Id.ToString()));
	}
	Section->SetArrayField(TCWorldLedgerJson::KeyCorpses, CorpseArray);

	OutSection = Section;
	return true;
}

bool UTCWorldLedgerSubsystem::ImportSaveSection(const TSharedPtr<FJsonObject>& InSection)
{
	if (!InSection.IsValid())
	{
		return false;
	}

	// 事务式导入：先解析到临时容器，全部成功后再整体替换，避免“半清空世界”。
	TMap<FName, int32> NewFacts;
	TMap<FTCEntityId, ETCAlertLevel> NewAlerts;
	TMap<FTCEntityId, FGameplayTagContainer> NewPersona;
	TMap<FName, FTCCheckLedgerEntry> NewChecks;
	TMap<FName, FTCContainerRecord> NewContainers;
	TMap<FName, FName> NewQuests;
	TSet<FTCEntityId> NewCorpses;

	const TSharedPtr<FJsonObject>* FactsJson = nullptr;
	if (InSection->TryGetObjectField(TCWorldLedgerJson::KeyFacts, FactsJson) && FactsJson && FactsJson->IsValid())
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*FactsJson)->Values)
		{
			int32 Value = 0;
			if (Pair.Value.IsValid() && Pair.Value->TryGetNumber(Value))
			{
				NewFacts.Add(FName(*Pair.Key), Value);
			}
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* AlertArray = nullptr;
	if (InSection->TryGetArrayField(TCWorldLedgerJson::KeyAlert, AlertArray) && AlertArray)
	{
		for (const TSharedPtr<FJsonValue>& Value : *AlertArray)
		{
			const TSharedPtr<FJsonObject>* Item = nullptr;
			if (!Value.IsValid() || !Value->TryGetObject(Item) || !Item)
			{
				continue;
			}
			FString Id;
			FString Level;
			if ((*Item)->TryGetStringField(TEXT("Id"), Id) && (*Item)->TryGetStringField(TEXT("Level"), Level))
			{
				NewAlerts.Add(FTCEntityId(FName(*Id)), TCWorldLedgerJson::AlertFromString(Level));
			}
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* PersonaArray = nullptr;
	if (InSection->TryGetArrayField(TCWorldLedgerJson::KeyPersona, PersonaArray) && PersonaArray)
	{
		for (const TSharedPtr<FJsonValue>& Value : *PersonaArray)
		{
			const TSharedPtr<FJsonObject>* Item = nullptr;
			if (!Value.IsValid() || !Value->TryGetObject(Item) || !Item)
			{
				continue;
			}
			FString Id;
			if (!(*Item)->TryGetStringField(TEXT("Id"), Id))
			{
				continue;
			}
			FGameplayTagContainer Container;
			const TArray<TSharedPtr<FJsonValue>>* TagArray = nullptr;
			if ((*Item)->TryGetArrayField(TEXT("Tags"), TagArray) && TagArray)
			{
				for (const TSharedPtr<FJsonValue>& TagValue : *TagArray)
				{
					FString TagString;
					if (TagValue.IsValid() && TagValue->TryGetString(TagString))
					{
						Container.AddTag(FGameplayTag::RequestGameplayTag(FName(*TagString), false));
					}
				}
			}
			NewPersona.Add(FTCEntityId(FName(*Id)), Container);
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* CheckArray = nullptr;
	if (InSection->TryGetArrayField(TCWorldLedgerJson::KeyChecks, CheckArray) && CheckArray)
	{
		for (const TSharedPtr<FJsonValue>& Value : *CheckArray)
		{
			const TSharedPtr<FJsonObject>* Item = nullptr;
			if (!Value.IsValid() || !Value->TryGetObject(Item) || !Item)
			{
				continue;
			}
			FTCCheckLedgerEntry Entry;
			FString CheckId;
			FString EntityId;
			if (!(*Item)->TryGetStringField(TEXT("CheckId"), CheckId))
			{
				continue;
			}
			(*Item)->TryGetStringField(TEXT("EntityId"), EntityId);
			(*Item)->TryGetNumberField(TEXT("SkillRank"), Entry.LastAttemptSkillRank);
			(*Item)->TryGetBoolField(TEXT("Passed"), Entry.bPassed);
			(*Item)->TryGetBoolField(TEXT("Unlocked"), Entry.bUnlocked);
			(*Item)->TryGetNumberField(TEXT("Attempts"), Entry.AttemptCount);
			Entry.CheckId = FName(*CheckId);
			Entry.EntityId = FTCEntityId(FName(*EntityId));
			NewChecks.Add(Entry.CheckId, Entry);
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* ContainerArray = nullptr;
	if (InSection->TryGetArrayField(TCWorldLedgerJson::KeyContainers, ContainerArray) && ContainerArray)
	{
		for (const TSharedPtr<FJsonValue>& Value : *ContainerArray)
		{
			const TSharedPtr<FJsonObject>* Item = nullptr;
			if (!Value.IsValid() || !Value->TryGetObject(Item) || !Item)
			{
				continue;
			}
			FString ContainerId;
			if (!(*Item)->TryGetStringField(TEXT("Id"), ContainerId))
			{
				continue;
			}

			FTCContainerRecord Record;
			(*Item)->TryGetBoolField(TEXT("IsCorpse"), Record.bIsCorpse);
			FString Owner;
			(*Item)->TryGetStringField(TEXT("Owner"), Owner);
			Record.OwnerEntityId = FTCEntityId(FName(*Owner));

			const TSharedPtr<FJsonObject>* ItemsJson = nullptr;
			if ((*Item)->TryGetObjectField(TEXT("Items"), ItemsJson) && ItemsJson && ItemsJson->IsValid())
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>>& ItemPair : (*ItemsJson)->Values)
				{
					int32 Count = 0;
					if (ItemPair.Value.IsValid() && ItemPair.Value->TryGetNumber(Count))
					{
						Record.Items.Add(FName(*ItemPair.Key), Count);
					}
				}
			}
			NewContainers.Add(FName(*ContainerId), Record);
		}
	}

	const TSharedPtr<FJsonObject>* QuestsJson = nullptr;
	if (InSection->TryGetObjectField(TCWorldLedgerJson::KeyQuests, QuestsJson) && QuestsJson && QuestsJson->IsValid())
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*QuestsJson)->Values)
		{
			FString Stage;
			if (Pair.Value.IsValid() && Pair.Value->TryGetString(Stage))
			{
				NewQuests.Add(FName(*Pair.Key), FName(*Stage));
			}
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* CorpseArray = nullptr;
	if (InSection->TryGetArrayField(TCWorldLedgerJson::KeyCorpses, CorpseArray) && CorpseArray)
	{
		for (const TSharedPtr<FJsonValue>& Value : *CorpseArray)
		{
			FString Id;
			if (Value.IsValid() && Value->TryGetString(Id))
			{
				NewCorpses.Add(FTCEntityId(FName(*Id)));
			}
		}
	}

	Facts = MoveTemp(NewFacts);
	AlertLevels = MoveTemp(NewAlerts);
	PersonaTags = MoveTemp(NewPersona);
	CheckLedger = MoveTemp(NewChecks);
	Containers = MoveTemp(NewContainers);
	QuestStages = MoveTemp(NewQuests);
	Corpses = MoveTemp(NewCorpses);

	UE_LOG(LogTCWorld, Log, TEXT("[WorldLedger] 导入完成：facts=%d checks=%d containers=%d corpses=%d"),
		Facts.Num(), CheckLedger.Num(), Containers.Num(), Corpses.Num());
	return true;
}
