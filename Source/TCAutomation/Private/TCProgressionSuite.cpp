// Copyright TheChiBaCity. All Rights Reserved.

#include "TCProgressionSuite.h"

#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCGameplayTags.h"
#include "TCInterfaces.h"
#include "TCProgressionSubsystem.h"
#include "TCPlayerController.h"
#include "TCTurnManagerSubsystem.h"
#include "TCWorldLedgerSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"

namespace
{
	struct FPartySnapshot
	{
		FTCEntityId EntityId;
		float MaxHealth = 0.f;
		float Health = 0.f;
		float TempHealth = 0.f;
		float Proficiency = 2.f;
		float MaxSpellSlots = 0.f;
		float SpellSlots = 0.f;
	};
}

bool UTCProgressionSuite::RunSuite(UWorld* World, FString& OutDetails)
{
	if (!World)
	{
		OutDetails = TEXT("无 World 上下文");
		return false;
	}

	UTCProgressionSubsystem* Progression = World->GetSubsystem<UTCProgressionSubsystem>();
	UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>();
	UTCTurnManagerSubsystem* TurnManager = World->GetSubsystem<UTCTurnManagerSubsystem>();
	if (!Progression || !Registry || !Ledger || !TurnManager)
	{
		OutDetails = TEXT("缺少成长 / 注册表 / 账本 / 回合子系统");
		return false;
	}

	TArray<FString> Failures;
	auto Check = [&Failures](bool bCondition, const FString& Message)
	{
		if (!bCondition)
		{
			Failures.Add(Message);
		}
	};

	// 原状态快照：套件跑完原样回灌，避免改变后续套件（或重跑本套件）的初始条件。
	TSharedPtr<FJsonObject> OriginalSection;
	Progression->ExportSaveSection(OriginalSection);

	TArray<FPartySnapshot> OriginalParty;
	for (const FTCEntityId& EntityId : Registry->GetAllEntityIds())
	{
		const ITCCombatant* Combatant = Cast<ITCCombatant>(Registry->FindCharacter(EntityId));
		UTCAttributeSet* Attrs = Registry->FindAttributeSet(EntityId);
		if (!Combatant || Combatant->GetAssignedPlayerIndex() < 0 || !Attrs)
		{
			continue;
		}

		FPartySnapshot Snapshot;
		Snapshot.EntityId = EntityId;
		Snapshot.MaxHealth = Attrs->GetMaxHealth();
		Snapshot.Health = Attrs->GetHealth();
		Snapshot.TempHealth = Attrs->GetTempHealth();
		Snapshot.Proficiency = Attrs->GetProficiencyBonus();
		Snapshot.MaxSpellSlots = Attrs->GetMaxSpellSlot_Lv1();
		Snapshot.SpellSlots = Attrs->GetSpellSlot_Lv1();
		OriginalParty.Add(Snapshot);
	}

	Check(OriginalParty.Num() >= 2, TEXT("小队成员不足，无法验证共享成长"));
	Check(UTCProgressionSubsystem::GetXPThresholdForLevel(1) == 0
		&& UTCProgressionSubsystem::GetXPThresholdForLevel(2) == 300
		&& UTCProgressionSubsystem::GetXPThresholdForLevel(5) == 6500,
		TEXT("经验阈值表不正确"));

	// 1. 检定经验只发一次：重复事件不得刷经验。
	if (Progression->GetLevel() < UTCProgressionSubsystem::MaxLevel)
	{
		const int32 XPBefore = Progression->GetTotalXP();
		FTCWorldEvent CheckEvent;
		CheckEvent.EventTag = TCTags::WorldEvent::CheckPassed;
		CheckEvent.PayloadName = FName(TEXT("Suite_Progression_CheckOnlyOnce"));
		CheckEvent.PayloadInt = 15;
		Ledger->EmitWorldEvent(CheckEvent);
		Ledger->EmitWorldEvent(CheckEvent);
		Check(Progression->GetTotalXP() == XPBefore + 25,
			FString::Printf(TEXT("重复检定事件重复发经验：%d -> %d"), XPBefore, Progression->GetTotalXP()));
	}

	// 1.5 任务阶段经验按"刚完成的阶段"发放，并按 任务+完成阶段 去重。
	if (Progression->GetLevel() < UTCProgressionSubsystem::MaxLevel)
	{
		const int32 XPBefore = Progression->GetTotalXP();
		FTCWorldEvent QuestEvent;
		QuestEvent.EventTag = TCTags::WorldEvent::QuestAdvanced;
		QuestEvent.PayloadName = FName(TEXT("Suite_Progression_Quest"));
		QuestEvent.PayloadDetail = FName(TEXT("BreakThrough"));
		QuestEvent.PayloadInt = 150;
		Ledger->EmitWorldEvent(QuestEvent);
		Ledger->EmitWorldEvent(QuestEvent);
		Check(Progression->GetTotalXP() == XPBefore + 150,
			FString::Printf(TEXT("任务阶段奖励错位 / 重复发放：%d -> %d"), XPBefore, Progression->GetTotalXP()));

		// 拨回阶段的重置事件不带奖励，不得白送经验。
		FTCWorldEvent ResetEvent;
		ResetEvent.EventTag = TCTags::WorldEvent::QuestAdvanced;
		ResetEvent.PayloadName = FName(TEXT("Suite_Progression_Quest"));
		ResetEvent.PayloadDetail = FName(TEXT("Reset"));
		ResetEvent.PayloadInt = 0;
		Ledger->EmitWorldEvent(ResetEvent);
		Check(Progression->GetTotalXP() == XPBefore + 150,
			FString::Printf(TEXT("无奖励的阶段事件仍发放了经验：%d -> %d"), XPBefore, Progression->GetTotalXP()));
	}

	// 2. 短休：回血 + 回满一环法术位 + 消耗一次次数。
	if (TurnManager->IsInCombat())
	{
		TurnManager->AbortCombat();
	}

	FText RestReason;
	Check(Progression->CanShortRest(RestReason), FString::Printf(TEXT("探索态不能短休：%s"), *RestReason.ToString()));

	const FTCEntityId InvestigatorId = FTCEntityId::FromString(TEXT("Party_Investigator"));
	const FTCEntityId ClericId = FTCEntityId::FromString(TEXT("Party_Cleric"));
	UTCAttributeSet* InvestigatorAttrs = Registry->FindAttributeSet(InvestigatorId);
	UTCAttributeSet* ClericAttrs = Registry->FindAttributeSet(ClericId);
	Check(InvestigatorAttrs && ClericAttrs, TEXT("找不到调查员 / 牧师属性集"));

	if (InvestigatorAttrs && ClericAttrs)
	{
		const int32 ChargesBefore = Progression->GetShortRestCharges();
		const float SlotMax = ClericAttrs->GetMaxSpellSlot_Lv1();

		InvestigatorAttrs->SetHealth(1.f);
		ClericAttrs->SetSpellSlot_Lv1(0.f);

		FText Message;
		const bool bRested = Progression->RequestShortRest(InvestigatorId, Message);
		Check(bRested, FString::Printf(TEXT("短休失败：%s"), *Message.ToString()));
		Check(Progression->GetShortRestCharges() == ChargesBefore - 1, TEXT("短休没有消耗次数"));
		Check(InvestigatorAttrs->GetHealth() > 1.f, TEXT("短休没有恢复队伍生命"));
		Check(SlotMax <= 0.f || FMath::IsNearlyEqual(ClericAttrs->GetSpellSlot_Lv1(), SlotMax),
			TEXT("短休没有回满一环法术位"));
	}

	// 2.5 控制器入口：HUD/热键最终都走 Server_RequestShortRest，确认 RPC 真的接通成长子系统。
	if (InvestigatorAttrs && Progression->GetShortRestCharges() > 0)
	{
		if (ATCPlayerController* PC = Cast<ATCPlayerController>(World->GetFirstPlayerController()))
		{
			InvestigatorAttrs->SetHealth(1.f);
			const int32 ChargesBeforeRpc = Progression->GetShortRestCharges();
			PC->Server_RequestShortRest();
			Check(Progression->GetShortRestCharges() == ChargesBeforeRpc - 1,
				TEXT("Server_RequestShortRest 没有消耗短休次数（控制器入口未接通）"));
			Check(InvestigatorAttrs->GetHealth() > 1.f, TEXT("Server_RequestShortRest 没有恢复生命"));
		}
	}

	// 2.6 长休：耗光短休次数后回满生命/法术位，并把短休次数重置为 2。
	if (InvestigatorAttrs && ClericAttrs)
	{
		while (Progression->GetShortRestCharges() > 0)
		{
			FText DrainMessage;
			Progression->RequestShortRest(InvestigatorId, DrainMessage);
		}
		Check(Progression->GetShortRestCharges() == 0, TEXT("长休前置：短休次数没有耗尽"));

		InvestigatorAttrs->SetHealth(1.f);
		ClericAttrs->SetSpellSlot_Lv1(0.f);
		const float InvestigatorMaxHp = InvestigatorAttrs->GetMaxHealth();
		const float ClericMaxSlots = ClericAttrs->GetMaxSpellSlot_Lv1();

		int32 LongRestEvents = 0;
		const FDelegateHandle LongRestHandle = Ledger->OnWorldEventEmitted.AddLambda(
			[&LongRestEvents](const FTCWorldEvent& Event)
			{
				if (Event.EventTag == TCTags::WorldEvent::LongRest)
				{
					++LongRestEvents;
				}
			});

		if (ATCPlayerController* PC = Cast<ATCPlayerController>(World->GetFirstPlayerController()))
		{
			PC->Server_RequestLongRest();
		}
		else
		{
			FText LongRestMessage;
			Progression->RequestLongRest(InvestigatorId, LongRestMessage);
		}
		Ledger->OnWorldEventEmitted.Remove(LongRestHandle);

		Check(Progression->GetShortRestCharges() == UTCProgressionSubsystem::MaxShortRestCharges,
			TEXT("长休没有把短休次数重置为上限"));
		Check(FMath::IsNearlyEqual(InvestigatorAttrs->GetHealth(), InvestigatorMaxHp),
			TEXT("长休没有把生命回满"));
		Check(ClericMaxSlots <= 0.f || FMath::IsNearlyEqual(ClericAttrs->GetSpellSlot_Lv1(), ClericMaxSlots),
			TEXT("长休没有回满一环法术位"));
		Check(LongRestEvents == 1, TEXT("长休没有且仅广播一次 WorldEvent.LongRest"));
	}

	// 3. 升级：到 Lv5 时熟练 +3，生命上限提高，牧师一环法术位封顶 4。
	const int32 LevelBefore = Progression->GetLevel();
	const float InvestigatorMaxHpBefore = InvestigatorAttrs ? InvestigatorAttrs->GetMaxHealth() : 0.f;
	int32 LevelUpEvents = 0;
	const FDelegateHandle LevelUpHandle = Ledger->OnWorldEventEmitted.AddLambda(
		[&LevelUpEvents](const FTCWorldEvent& Event)
		{
			if (Event.EventTag == TCTags::WorldEvent::LevelUp)
			{
				++LevelUpEvents;
			}
		});

	Progression->AwardXP(7000, TEXT("Suite:LevelUp"));
	Ledger->OnWorldEventEmitted.Remove(LevelUpHandle);

	Check(Progression->GetLevel() == UTCProgressionSubsystem::MaxLevel,
		FString::Printf(TEXT("经验足够但未到满级：Lv.%d"), Progression->GetLevel()));
	const int32 LevelAfterLeveling = Progression->GetLevel();
	Check(LevelUpEvents >= 1, TEXT("升级没有广播 WorldEvent.LevelUp"));
	Check(Progression->GetXPToNextLevel() == 0, TEXT("满级后仍显示下一级经验需求"));
	if (InvestigatorAttrs)
	{
		Check(InvestigatorAttrs->GetMaxHealth() > InvestigatorMaxHpBefore, TEXT("升级没有提高生命上限"));
		Check(FMath::IsNearlyEqual(InvestigatorAttrs->GetProficiencyBonus(), 3.f), TEXT("Lv5 熟练加值不是 +3"));
	}
	if (ClericAttrs)
	{
		Check(FMath::IsNearlyEqual(ClericAttrs->GetMaxSpellSlot_Lv1(), 4.f), TEXT("Lv5 牧师一环法术位没有提升到 4"));
	}

	// 4. 成长存档：导出 -> 消耗短休 -> 导入 -> 次数恢复。
	if (Progression->GetShortRestCharges() > 0)
	{
		TSharedPtr<FJsonObject> Snapshot;
		Check(Progression->ExportSaveSection(Snapshot), TEXT("成长分片导出失败"));
		const int32 ChargesAtSave = Progression->GetShortRestCharges();

		FText Message;
		Progression->RequestShortRest(InvestigatorId, Message);
		const bool bImported = Progression->ImportSaveSection(Snapshot);
		Check(bImported, TEXT("成长分片导入失败"));
		Check(Progression->GetShortRestCharges() == ChargesAtSave, TEXT("读档没有恢复短休次数"));
	}
	else
	{
		FText Message;
		Progression->RequestShortRest(InvestigatorId, Message);
		Check(!Message.ToString().IsEmpty(), TEXT("次数耗尽时短休失败没有给出原因"));
	}

	// 还原测试前的经验与队伍属性。
	Progression->ImportSaveSection(OriginalSection);
	for (const FPartySnapshot& Snapshot : OriginalParty)
	{
		if (UTCAttributeSet* Attrs = Registry->FindAttributeSet(Snapshot.EntityId))
		{
			Attrs->SetMaxHealth(Snapshot.MaxHealth);
			Attrs->SetHealth(Snapshot.Health);
			Attrs->SetTempHealth(Snapshot.TempHealth);
			Attrs->SetProficiencyBonus(Snapshot.Proficiency);
			Attrs->SetMaxSpellSlot_Lv1(Snapshot.MaxSpellSlots);
			Attrs->SetSpellSlot_Lv1(Snapshot.SpellSlots);
		}
	}

	if (Failures.Num() > 0)
	{
		OutDetails = FString::Join(Failures, TEXT("; "));
		return false;
	}

	OutDetails = FString::Printf(
		TEXT("经验阈值/检定与任务阶段去重/短休回血回法术位（含控制器入口）/长休满血满法术位并重置短休/升级增益（Lv.%d→%d，熟练+3）/成长分片往返全部通过"),
		LevelBefore, LevelAfterLeveling);
	return true;
}
