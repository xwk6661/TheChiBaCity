// Copyright TheChiBaCity. All Rights Reserved.

#include "TCProgressionSubsystem.h"

#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCGameplayTags.h"
#include "TCRuleResolver.h"
#include "TCServiceRegistry.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCLog.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"

namespace
{
	const TCHAR* GetSetKeyPrefix()
	{
		return TEXT("Progression.");
	}

	FName MakeQuestStageKey(FName QuestId, FName StageId)
	{
		return FName(*FString::Printf(TEXT("%s/%s"), *QuestId.ToString(), *StageId.ToString()));
	}
}

bool UTCProgressionSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}

	const UWorld* World = Cast<UWorld>(Outer);
	return World != nullptr
		&& (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UTCProgressionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	Collection.InitializeDependency<UTCWorldLedgerSubsystem>();
	if (UWorld* World = GetWorld())
	{
		if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
		{
			Ledger->OnWorldEventEmitted.AddUObject(this, &UTCProgressionSubsystem::HandleWorldEvent);
		}
	}

	UE_LOG(LogTCRPG, Log, TEXT("[Progression] 小队成长子系统就绪（XP=%d Lv=%d 短休=%d）"),
		TotalXP, Level, ShortRestCharges);
}

void UTCProgressionSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
		{
			Ledger->OnWorldEventEmitted.RemoveAll(this);
		}
	}

	Super::Deinitialize();
}

int32 UTCProgressionSubsystem::GetXPThresholdForLevel(int32 InLevel)
{
	// D&D 5e 标准里程碑：Lv2=300 / Lv3=900 / Lv4=2700 / Lv5=6500
	switch (FMath::Clamp(InLevel, 1, MaxLevel))
	{
	case 1: return 0;
	case 2: return 300;
	case 3: return 900;
	case 4: return 2700;
	case 5: return 6500;
	default: return 0;
	}
}

int32 UTCProgressionSubsystem::GetXPIntoLevel() const
{
	return FMath::Max(0, TotalXP - GetXPThresholdForLevel(Level));
}

int32 UTCProgressionSubsystem::GetXPToNextLevel() const
{
	if (Level >= MaxLevel)
	{
		return 0;
	}
	return FMath::Max(0, GetXPThresholdForLevel(Level + 1) - TotalXP);
}

int32 UTCProgressionSubsystem::GetLevelForEntity(const FTCEntityId& EntityId) const
{
	if (!EntityId.IsValid())
	{
		return 1;
	}

	if (const UWorld* World = GetWorld())
	{
		if (const UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>())
		{
			if (const AActor* Actor = Registry->FindCharacter(EntityId))
			{
				if (const ITCCombatant* Combatant = Cast<ITCCombatant>(Actor))
				{
					return Combatant->GetAssignedPlayerIndex() >= 0 ? Level : 1;
				}
			}
		}
	}

	return 1;
}

void UTCProgressionSubsystem::AwardXP(int32 Amount, const FString& Reason)
{
	if (Amount <= 0 || Level >= MaxLevel)
	{
		return;
	}

	TotalXP += Amount;

	int32 LevelsGained = 0;
	while (Level < MaxLevel && TotalXP >= GetXPThresholdForLevel(Level + 1))
	{
		++Level;
		++LevelsGained;
	}

	if (LevelsGained > 0)
	{
		ApplyLevelBenefits(LevelsGained);
		EmitLevelUpEvent();
	}

	UE_LOG(LogTCRPG, Log, TEXT("[Progression] +%d XP（%s）→ 累计 %d / Lv.%d%s"),
		Amount, *Reason, TotalXP, Level,
		LevelsGained > 0 ? *FString::Printf(TEXT("（升级 +%d）"), LevelsGained) : TEXT(""));
}

void UTCProgressionSubsystem::ApplyLevelBenefits(int32 LevelsGained)
{
	if (LevelsGained <= 0)
	{
		return;
	}

	UWorld* World = GetWorld();
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	if (!Registry)
	{
		return;
	}

	const int32 NewProficiency = 2 + (Level - 1) / 4;

	for (const FTCEntityId& EntityId : Registry->GetAllEntityIds())
	{
		AActor* Actor = Registry->FindCharacter(EntityId);
		const ITCCombatant* Combatant = Cast<ITCCombatant>(Actor);
		UTCAbilitySystemComponent* ASC = Registry->FindAbilitySystem(EntityId);
		UTCAttributeSet* Attrs = Registry->FindAttributeSet(EntityId);
		if (!Combatant || Combatant->GetAssignedPlayerIndex() < 0 || !ASC || !Attrs)
		{
			continue;
		}

		const int32 ConMod = UTCRuleResolver::GetAbilityModifierFromASC(ASC, TCTags::Ability::Constitution);
		const float HpGain = static_cast<float>(FMath::Max(1, 5 + ConMod) * LevelsGained);
		const float OldMax = Attrs->GetMaxHealth();
		Attrs->SetMaxHealth(OldMax + HpGain);

		if (Combatant->IsCombatAlive() && !ASC->HasMatchingGameplayTag(TCTags::State::Dead))
		{
			Attrs->SetHealth(FMath::Min(Attrs->GetMaxHealth(), Attrs->GetHealth() + HpGain));
		}

		Attrs->SetProficiencyBonus(static_cast<float>(NewProficiency));

		// 只有本来就有法术位的职业（牧师 / 牧师车卡）随等级获得更多一环法术位。
		if (Attrs->GetMaxSpellSlot_Lv1() > 0.f)
		{
			const float NewMaxSlots = FMath::Min(4.f, Attrs->GetMaxSpellSlot_Lv1() + static_cast<float>(LevelsGained));
			Attrs->SetMaxSpellSlot_Lv1(NewMaxSlots);
			Attrs->SetSpellSlot_Lv1(NewMaxSlots);
		}

		UE_LOG(LogTCRPG, Log, TEXT("[Progression] %s 升级到 Lv.%d：MaxHP %.0f→%.0f，熟练 +%d，一环 %.0f"),
			*EntityId.ToString(), Level, OldMax, Attrs->GetMaxHealth(), NewProficiency, Attrs->GetMaxSpellSlot_Lv1());
	}
}

void UTCProgressionSubsystem::EmitLevelUpEvent()
{
	UWorld* World = GetWorld();
	UTCWorldLedgerSubsystem* Ledger = World ? World->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr;
	if (!Ledger)
	{
		return;
	}

	FTCWorldEvent Event;
	Event.EventTag = TCTags::WorldEvent::LevelUp;
	Event.PayloadInt = Level;
	Ledger->EmitWorldEvent(Event);
}

int32 UTCProgressionSubsystem::ComputeKillXP(const FTCEntityId& VictimId) const
{
	if (VictimId.Id == FName(TEXT("NPC_DockGuard_01")))
	{
		return 120;
	}
	if (VictimId.Id == FName(TEXT("NPC_DockGuard_02")))
	{
		return 90;
	}
	return 60;
}

bool UTCProgressionSubsystem::IsHostileEntity(const FTCEntityId& EntityId) const
{
	const UWorld* World = GetWorld();
	const UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	if (!Registry)
	{
		return false;
	}

	const AActor* Actor = Registry->FindCharacter(EntityId);
	const ITCCombatant* Combatant = Cast<ITCCombatant>(Actor);
	if (!Combatant || Combatant->GetAssignedPlayerIndex() >= 0)
	{
		return false;
	}

	const FGameplayTag Faction = Combatant->GetFactionTag();
	return Faction.MatchesTag(TCTags::Faction::Guard) || Faction.MatchesTag(TCTags::Faction::Hostile);
}

void UTCProgressionSubsystem::HandleWorldEvent(const FTCWorldEvent& Event)
{
	if (Event.EventTag == TCTags::WorldEvent::EntityDied)
	{
		const FTCEntityId VictimId = Event.TargetId.IsValid() ? Event.TargetId : Event.InstigatorId;
		if (!VictimId.IsValid() || !IsHostileEntity(VictimId))
		{
			return;
		}

		const FName KillKey = VictimId.Id;
		if (AwardedKillIds.Contains(KillKey))
		{
			return;
		}
		AwardedKillIds.Add(KillKey);
		AwardXP(ComputeKillXP(VictimId), FString::Printf(TEXT("击杀 %s"), *VictimId.ToString()));
	}
	else if (Event.EventTag == TCTags::WorldEvent::CheckPassed)
	{
		if (Event.PayloadName.IsNone())
		{
			return;
		}

		const FName CheckKey = Event.PayloadName;
		if (AwardedCheckIds.Contains(CheckKey))
		{
			return;
		}
		AwardedCheckIds.Add(CheckKey);
		AwardXP(25, FString::Printf(TEXT("检定成功 %s"), *CheckKey.ToString()));
	}
	else if (Event.EventTag == TCTags::WorldEvent::QuestAdvanced)
	{
		if (Event.PayloadName.IsNone() || Event.PayloadInt <= 0)
		{
			return;
		}

		// 事件携带的是"刚完成的阶段"（PayloadDetail）与它的奖励；不能按当前新阶段发奖，
		// 否则 150/200/75/50 会整体错位，终点阶段的奖励永远发不出去。
		const FName CompletedStageId = Event.PayloadDetail.IsNone() ? FName(TEXT("Advanced")) : Event.PayloadDetail;
		const FName StageKey = MakeQuestStageKey(Event.PayloadName, CompletedStageId);
		if (AwardedQuestStages.Contains(StageKey))
		{
			return;
		}
		AwardedQuestStages.Add(StageKey);
		AwardXP(Event.PayloadInt, FString::Printf(TEXT("任务阶段 %s"), *StageKey.ToString()));
	}
	else if (Event.EventTag == TCTags::WorldEvent::LevelCompleted)
	{
		const FName Key = FName(*FString::Printf(TEXT("LevelCompleted/%s"), *Event.PayloadName.ToString()));
		if (AwardedQuestStages.Contains(Key))
		{
			return;
		}
		AwardedQuestStages.Add(Key);
		AwardXP(200, TEXT("完成关卡"));
	}
}

bool UTCProgressionSubsystem::IsAnyEntityInCombat() const
{
	const ITCCombatTriggerService* CombatService = TCGetCombatTriggerService(this);
	const UWorld* World = GetWorld();
	if (!CombatService || !World)
	{
		return false;
	}

	const UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	if (!Registry)
	{
		return false;
	}

	for (const FTCEntityId& EntityId : Registry->GetAllEntityIds())
	{
		if (CombatService->IsEntityInCombat(EntityId))
		{
			return true;
		}
	}

	return false;
}

bool UTCProgressionSubsystem::CanShortRest(FText& OutReason) const
{
	if (ShortRestCharges <= 0)
	{
		OutReason = FText::FromString(TEXT("短休次数已用尽"));
		return false;
	}

	if (IsAnyEntityInCombat())
	{
		OutReason = FText::FromString(TEXT("战斗中无法短休"));
		return false;
	}

	return true;
}

bool UTCProgressionSubsystem::RequestShortRest(const FTCEntityId& RequesterId, FText& OutMessage)
{
	FText Reason;
	if (!CanShortRest(Reason))
	{
		OutMessage = Reason;
		return false;
	}

	UWorld* World = GetWorld();
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	UTCWorldLedgerSubsystem* Ledger = World ? World->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr;
	if (!Registry)
	{
		OutMessage = FText::FromString(TEXT("队伍数据不可用"));
		return false;
	}

	int32 TotalHealed = 0;
	int32 RestoredMembers = 0;
	for (const FTCEntityId& EntityId : Registry->GetAllEntityIds())
	{
		AActor* Actor = Registry->FindCharacter(EntityId);
		const ITCCombatant* Combatant = Cast<ITCCombatant>(Actor);
		UTCAttributeSet* Attrs = Registry->FindAttributeSet(EntityId);
		UTCAbilitySystemComponent* ASC = Registry->FindAbilitySystem(EntityId);
		if (!Combatant || Combatant->GetAssignedPlayerIndex() < 0 || !Attrs || !ASC)
		{
			continue;
		}
		if (!Combatant->IsCombatAlive() || ASC->HasMatchingGameplayTag(TCTags::State::Dead))
		{
			continue;
		}

		const float HealAmount = Attrs->GetMaxHealth() * 0.5f;
		const float OldHealth = Attrs->GetHealth();
		Attrs->SetHealth(FMath::Min(Attrs->GetMaxHealth(), OldHealth + HealAmount));
		TotalHealed += FMath::RoundToInt(Attrs->GetHealth() - OldHealth);

		if (Attrs->GetMaxSpellSlot_Lv1() > 0.f)
		{
			Attrs->SetSpellSlot_Lv1(Attrs->GetMaxSpellSlot_Lv1());
		}
		++RestoredMembers;
	}

	if (RestoredMembers <= 0)
	{
		OutMessage = FText::FromString(TEXT("没有可休整的队员"));
		return false;
	}

	--ShortRestCharges;

	if (Ledger)
	{
		FTCWorldEvent Event;
		Event.EventTag = TCTags::WorldEvent::ShortRest;
		Event.InstigatorId = RequesterId;
		Event.PayloadInt = TotalHealed;
		Ledger->EmitWorldEvent(Event);
	}

	OutMessage = FText::FromString(FString::Printf(TEXT("短休完成：队伍恢复 %d 点生命，剩余 %d 次"),
		TotalHealed, ShortRestCharges));
	UE_LOG(LogTCRPG, Log, TEXT("[Progression] %s"), *OutMessage.ToString());
	return true;
}

bool UTCProgressionSubsystem::CanLongRest(FText& OutReason) const
{
	if (IsAnyEntityInCombat())
	{
		OutReason = FText::FromString(TEXT("战斗中无法长休"));
		return false;
	}

	return true;
}

bool UTCProgressionSubsystem::RequestLongRest(const FTCEntityId& RequesterId, FText& OutMessage)
{
	FText Reason;
	if (!CanLongRest(Reason))
	{
		OutMessage = Reason;
		return false;
	}

	UWorld* World = GetWorld();
	UTCCharacterRegistrySubsystem* Registry = World ? World->GetSubsystem<UTCCharacterRegistrySubsystem>() : nullptr;
	UTCWorldLedgerSubsystem* Ledger = World ? World->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr;
	if (!Registry)
	{
		OutMessage = FText::FromString(TEXT("队伍数据不可用"));
		return false;
	}

	int32 TotalHealed = 0;
	int32 RestoredMembers = 0;
	for (const FTCEntityId& EntityId : Registry->GetAllEntityIds())
	{
		AActor* Actor = Registry->FindCharacter(EntityId);
		const ITCCombatant* Combatant = Cast<ITCCombatant>(Actor);
		UTCAttributeSet* Attrs = Registry->FindAttributeSet(EntityId);
		UTCAbilitySystemComponent* ASC = Registry->FindAbilitySystem(EntityId);
		if (!Combatant || Combatant->GetAssignedPlayerIndex() < 0 || !Attrs || !ASC)
		{
			continue;
		}
		if (!Combatant->IsCombatAlive() || ASC->HasMatchingGameplayTag(TCTags::State::Dead))
		{
			continue;
		}

		const float OldHealth = Attrs->GetHealth();
		Attrs->SetHealth(Attrs->GetMaxHealth());
		TotalHealed += FMath::RoundToInt(Attrs->GetHealth() - OldHealth);

		if (Attrs->GetMaxSpellSlot_Lv1() > 0.f)
		{
			Attrs->SetSpellSlot_Lv1(Attrs->GetMaxSpellSlot_Lv1());
		}
		++RestoredMembers;
	}

	if (RestoredMembers <= 0)
	{
		OutMessage = FText::FromString(TEXT("没有可休整的队员"));
		return false;
	}

	ShortRestCharges = MaxShortRestCharges;

	if (Ledger)
	{
		FTCWorldEvent Event;
		Event.EventTag = TCTags::WorldEvent::LongRest;
		Event.InstigatorId = RequesterId;
		Event.PayloadInt = TotalHealed;
		Ledger->EmitWorldEvent(Event);
	}

	OutMessage = FText::FromString(FString::Printf(
		TEXT("长休完成：队伍恢复 %d 点生命，法术位回满，短休次数重置为 %d"),
		TotalHealed, ShortRestCharges));
	UE_LOG(LogTCRPG, Log, TEXT("[Progression] %s"), *OutMessage.ToString());
	return true;
}

FName UTCProgressionSubsystem::GetSaveParticipantId() const
{
	return FName(TEXT("TCRPG.Progression"));
}

bool UTCProgressionSubsystem::ExportSaveSection(TSharedPtr<FJsonObject>& OutSection) const
{
	TSharedPtr<FJsonObject> Section = MakeShared<FJsonObject>();
	Section->SetNumberField(TEXT("TotalXP"), TotalXP);
	Section->SetNumberField(TEXT("Level"), Level);
	Section->SetNumberField(TEXT("ShortRestCharges"), ShortRestCharges);

	auto WriteSet = [&Section](const TCHAR* Key, const TSet<FName>& Values)
	{
		TArray<TSharedPtr<FJsonValue>> Array;
		for (const FName& Value : Values)
		{
			Array.Add(MakeShared<FJsonValueString>(Value.ToString()));
		}
		Section->SetArrayField(Key, Array);
	};

	WriteSet(TEXT("AwardedChecks"), AwardedCheckIds);
	WriteSet(TEXT("AwardedQuestStages"), AwardedQuestStages);
	WriteSet(TEXT("AwardedKills"), AwardedKillIds);

	OutSection = Section;
	return true;
}

bool UTCProgressionSubsystem::ImportSaveSection(const TSharedPtr<FJsonObject>& InSection)
{
	if (!InSection.IsValid())
	{
		return false;
	}

	double Number = 0.0;
	if (InSection->TryGetNumberField(TEXT("TotalXP"), Number))
	{
		TotalXP = FMath::Max(0, FMath::RoundToInt(Number));
	}
	if (InSection->TryGetNumberField(TEXT("Level"), Number))
	{
		Level = FMath::Clamp(FMath::RoundToInt(Number), 1, MaxLevel);
	}
	if (InSection->TryGetNumberField(TEXT("ShortRestCharges"), Number))
	{
		ShortRestCharges = FMath::Clamp(FMath::RoundToInt(Number), 0, MaxShortRestCharges);
	}

	auto ReadSet = [&InSection](const TCHAR* Key, TSet<FName>& OutValues)
	{
		OutValues.Reset();
		const TArray<TSharedPtr<FJsonValue>>* Array = nullptr;
		if (!InSection->TryGetArrayField(Key, Array) || !Array)
		{
			return;
		}
		for (const TSharedPtr<FJsonValue>& Value : *Array)
		{
			FString String;
			if (Value.IsValid() && Value->TryGetString(String))
			{
				OutValues.Add(FName(*String));
			}
		}
	};

	ReadSet(TEXT("AwardedChecks"), AwardedCheckIds);
	ReadSet(TEXT("AwardedQuestStages"), AwardedQuestStages);
	ReadSet(TEXT("AwardedKills"), AwardedKillIds);

	UE_LOG(LogTCRPG, Log, TEXT("[Progression] 读档恢复：XP=%d Lv=%d 短休=%d"), TotalXP, Level, ShortRestCharges);
	return true;
}
