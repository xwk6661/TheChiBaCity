// Copyright TheChiBaCity. All Rights Reserved.

#include "TCCombatAndUISuite.h"
#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCCombatActionCatalog.h"
#include "TCItemCatalog.h"
#include "TCTurnManagerSubsystem.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCSaveSubsystem.h"
#include "TCUIManagerSubsystem.h"
#include "TCGameplayTags.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"

bool UTCCombatAndUISuite::RunSuite(UWorld* World, FString& OutDetails)
{
	if (!World)
	{
		OutDetails = TEXT("无 World 上下文");
		return false;
	}

	UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>();
	UTCTurnManagerSubsystem* TurnManager = World->GetSubsystem<UTCTurnManagerSubsystem>();
	UTCSaveSubsystem* SaveSys = World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UTCSaveSubsystem>() : nullptr;
	if (!Registry || !Ledger || !TurnManager || !SaveSys)
	{
		OutDetails = TEXT("缺少核心子系统");
		return false;
	}

	TArray<FString> Failures;
	auto Check = [&Failures](bool bCond, const FString& Msg)
	{
		if (!bCond)
		{
			Failures.Add(Msg);
		}
	};

	const FTCEntityId InvId = FTCEntityId::FromString(TEXT("Party_Investigator"));
	const FTCEntityId ClericId = FTCEntityId::FromString(TEXT("Party_Cleric"));
	const FTCEntityId GuardId = FTCEntityId::FromString(TEXT("NPC_DockGuard_01"));
	UTCAbilitySystemComponent* InvASC = Registry->FindAbilitySystem(InvId);
	UTCAttributeSet* InvAttrs = Registry->FindAttributeSet(InvId);
	UTCAbilitySystemComponent* ClericASC = Registry->FindAbilitySystem(ClericId);
	UTCAttributeSet* ClericAttrs = Registry->FindAttributeSet(ClericId);

	Check(InvASC != nullptr && InvAttrs != nullptr && ClericASC != nullptr && ClericAttrs != nullptr,
		TEXT("主角或牧师 GAS 组件缺失"));
	if (Failures.Num() > 0)
	{
		OutDetails = FString::Join(Failures, TEXT("; "));
		return false;
	}

	// 1. GAS ExecCalc 伤害 + TempHealth 先吸收
	{
		const float OldHP = InvAttrs->GetHealth();
		const float OldMaxHP = InvAttrs->GetMaxHealth();
		const float OldTemp = InvAttrs->GetTempHealth();

		InvAttrs->SetMaxHealth(30.f);
		InvAttrs->SetHealth(25.f);
		InvAttrs->SetTempHealth(5.f);

		UTCCombatActionCatalog::ApplyGasDamage(ClericASC, InvASC, 12.f);
		Check(FMath::IsNearlyEqual(InvAttrs->GetTempHealth(), 0.f, 0.01f), TEXT("TempHealth 未被 ExecCalc 伤害正确吸收"));
		Check(FMath::IsNearlyEqual(InvAttrs->GetHealth(), 18.f, 0.01f),
			FString::Printf(TEXT("ExecCalc 扣血异常：期望 18，实际 %.1f"), InvAttrs->GetHealth()));

		UTCCombatActionCatalog::ApplyGasHealing(ClericASC, InvASC, 4.f);
		Check(FMath::IsNearlyEqual(InvAttrs->GetHealth(), 22.f, 0.01f),
			FString::Printf(TEXT("GAS 治疗异常：期望 22，实际 %.1f"), InvAttrs->GetHealth()));

		InvAttrs->SetMaxHealth(OldMaxHP);
		InvAttrs->SetHealth(OldHP);
		InvAttrs->SetTempHealth(OldTemp);
	}

	// 2. 装备系统与 AC 同步 + 增量存档持久化
	{
		const int32 BaseAC = FMath::RoundToInt(InvAttrs->GetArmorClass());
		Ledger->AddItemToContainer(FName(TEXT("Player_Inventory")), FName(TEXT("Acc_RingOfProtection")), 1);
		const bool bEquipped = Ledger->EquipItemFromContainer(InvId, ETCEquipSlot::Accessory, FName(TEXT("Acc_RingOfProtection")));
		Check(bEquipped, TEXT("装备护佑指环失败"));
		Check(FMath::RoundToInt(InvAttrs->GetArmorClass()) == BaseAC + 1,
			FString::Printf(TEXT("装备指环后 AC 未提升：期望 %d，实际 %.0f"), BaseAC + 1, InvAttrs->GetArmorClass()));

		constexpr int32 TempSlot = 98;
		FString Err;
		const bool bSaved = SaveSys->SaveToSlot(TempSlot, Err);
		Check(bSaved, FString::Printf(TEXT("装备存档失败：%s"), *Err));

		Ledger->UnequipSlotToContainer(InvId, ETCEquipSlot::Accessory);
		Check(FMath::RoundToInt(InvAttrs->GetArmorClass()) == BaseAC, TEXT("卸下指环后 AC 未恢复"));

		if (bSaved)
		{
			FString LoadErr;
			Check(SaveSys->LoadFromSlot(TempSlot, LoadErr), FString::Printf(TEXT("装备读档失败：%s"), *LoadErr));
			Check(Ledger->GetEquippedItem(InvId, ETCEquipSlot::Accessory) == FName(TEXT("Acc_RingOfProtection")),
				TEXT("读档后饰品槽装备未恢复"));
			Ledger->UnequipSlotToContainer(InvId, ETCEquipSlot::Accessory);
		}
		Ledger->ConsumeItem(FName(TEXT("Player_Inventory")), FName(TEXT("Acc_RingOfProtection")), 1);

		IFileManager::Get().Delete(*UTCSaveSubsystem::MakeSlotPath(TempSlot), false, true, true);
		IFileManager::Get().Delete(*(UTCSaveSubsystem::MakeSlotPath(TempSlot) + TEXT(".bak")), false, true, true);
	}

	// 3. 战斗悬停预测 + 多技能动作经济 + 正反向越权拦截
	{
		if (!TurnManager->IsInCombat())
		{
			TurnManager->StartEncounter(FName(TEXT("Enc_VS_DockGate")), InvId, false);
		}
		Check(TurnManager->IsInCombat(), TEXT("遭遇未成功启动"));

		if (TurnManager->IsInCombat())
		{
			const FTCCombatHoverPreview AtkPrev = TurnManager->PreviewCombatTarget(InvId, FName(TEXT("RangedAttack")), GuardId, FTCCellCoord::Invalid());
			Check(AtkPrev.bValid && AtkPrev.HitChancePct >= 5 && AtkPrev.HitChancePct <= 99,
				TEXT("远程攻击悬停预测未返回有效命中率"));

			const FTCEntityId ActiveId = TurnManager->GetActiveEntityId();
			UTCAttributeSet* ActiveAttrs = Registry->FindAttributeSet(ActiveId);
			const int32 ActivePlayerIdx = TurnManager->GetActivePlayerIndex();

			// 若首轮轮到 AI，则推进直到我方回合
			int32 Safety = 6;
			while (TurnManager->IsInCombat() && TurnManager->GetActivePlayerIndex() < 0 && Safety-- > 0)
			{
				TurnManager->ForceEndActiveTurn();
			}

			const FTCEntityId PartyActorId = TurnManager->GetActiveEntityId();
			UTCAttributeSet* PartyAttrs = Registry->FindAttributeSet(PartyActorId);
			if (PartyAttrs)
			{
				const float OldMove = PartyAttrs->GetMovementBudgetUnits();
				FTCCombatActionProposal DashProp;
				DashProp.ActorId = PartyActorId;
				DashProp.AbilityId = FName(TEXT("Dash"));
				Check(TurnManager->SubmitProposal(DashProp, 0), TEXT("疾走 Dash 提案被拒"));
				Check(PartyAttrs->GetMovementBudgetUnits() > OldMove, TEXT("Dash 后移动力未增加"));
				Check(PartyAttrs->GetActionPoints() < 1.f, TEXT("Dash 后主行动点未消耗"));

				// 反向：行动点已用尽，再提 Dodge 必须被拒绝
				FTCCombatActionProposal DodgeProp;
				DodgeProp.ActorId = PartyActorId;
				DodgeProp.AbilityId = FName(TEXT("Dodge"));
				Check(!TurnManager->SubmitProposal(DodgeProp, 0), TEXT("行动点耗尽后仍允许执行 Dodge"));

				// 附赠动作：饮用治疗药水
				Ledger->AddItemToContainer(FName(TEXT("Player_Inventory")), FName(TEXT("Potion_Healing")), 1);
				PartyAttrs->SetHealth(FMath::Max(1.f, PartyAttrs->GetHealth() - 5.f));
				const float DamagedHP = PartyAttrs->GetHealth();
				FTCCombatActionProposal PotionProp;
				PotionProp.ActorId = PartyActorId;
				PotionProp.AbilityId = FName(TEXT("UsePotion"));
				PotionProp.TargetEntityId = PartyActorId;
				Check(TurnManager->SubmitProposal(PotionProp, 0), TEXT("战斗中饮用治疗药水失败"));
				Check(PartyAttrs->GetHealth() > DamagedHP, TEXT("饮用治疗药水未恢复生命值"));
				Check(PartyAttrs->GetBonusActionPoints() < 1.f, TEXT("饮用药水未消耗附赠动作"));
			}

			// 反向：非当前行动者或非玩家索引越权
			FTCCombatActionProposal IllegalProp;
			IllegalProp.ActorId = GuardId;
			IllegalProp.AbilityId = FName(TEXT("Dodge"));
			Check(!TurnManager->SubmitProposal(IllegalProp, 0), TEXT("越权替非当前行动者提交提案未被拒绝"));

			// 牧师祝福术 + 主动取消专注
			if (ClericAttrs && ClericASC)
			{
				int32 ClericSafety = 6;
				while (TurnManager->IsInCombat() && TurnManager->GetActiveEntityId() != ClericId && ClericSafety-- > 0)
				{
					TurnManager->ForceEndActiveTurn();
				}
				ClericAttrs->SetActionPoints(1.f);
				ClericAttrs->SetSpellSlot_Lv1(2.f);
				Check(TurnManager->GetActiveEntityId() == ClericId, TEXT("未能切换至牧师回合验证祝福术"));
				if (TurnManager->GetActiveEntityId() == ClericId)
				{
					FTCCombatActionProposal BlessProp;
					BlessProp.ActorId = ClericId;
					BlessProp.AbilityId = FName(TEXT("Bless"));
					BlessProp.TargetEntityId = InvId;
					Check(TurnManager->SubmitProposal(BlessProp, 0), TEXT("牧师祝福术施放失败"));
					Check(InvASC->HasMatchingGameplayTag(TCTags::State::Bless), TEXT("祝福术未挂载 Bless 标签"));
					Check(TurnManager->CancelConcentration(ClericId), TEXT("主动取消专注失败"));
					Check(!InvASC->HasMatchingGameplayTag(TCTags::State::Bless), TEXT("取消专注后 Bless 未移除"));
				}
			}

			if (TurnManager->IsInCombat())
			{
				TurnManager->EndCombat();
			}
			(void)ActiveAttrs;
			(void)ActivePlayerIdx;
		}
	}

	// 4. UI ViewModel 与模态栈检查
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		if (ULocalPlayer* LP = PC->GetLocalPlayer())
		{
			if (UTCUIManagerSubsystem* UI = LP->GetSubsystem<UTCUIManagerSubsystem>())
			{
				const FTCInventoryPanelView InvView = UI->BuildInventoryView();
				Check(InvView.Items.Num() > 0, TEXT("背包 ViewModel 物品列表为空"));
				Check(!InvView.EquippedMainHand.IsNone(), TEXT("角色初始主手武器未装配"));

				const FTCCharacterSheetView SheetView = UI->BuildCharacterSheetView();
				Check(SheetView.Skills.Num() == 18,
					FString::Printf(TEXT("角色属性表技能数量应为 18，实际 %d"), SheetView.Skills.Num()));
				Check(SheetView.KnownActions.Num() >= 6, TEXT("角色属性表已知战斗动作不足"));

				const FTCJournalPanelView JournalView = UI->BuildJournalView();
				Check(JournalView.Quests.Num() >= 2 && JournalView.NPCRelations.Num() >= 2,
					TEXT("任务日志 ViewModel 数据不完整"));

				Check(UI->OpenModal(ETCModalType::Inventory), TEXT("打开背包模态失败"));
				Check(UI->HasBlockingModal(), TEXT("背包这种全屏面板必须算作挡世界的模态（否则点击会穿透到地块）"));
				Check(UI->OpenModal(ETCModalType::CharacterSheet), TEXT("切换至角色属性模态失败"));
				Check(!UI->IsModalOpen(ETCModalType::Inventory) && UI->IsModalOpen(ETCModalType::CharacterSheet),
					TEXT("全屏面板互斥切换失败"));
				Check(UI->OpenModal(ETCModalType::Dialogue), TEXT("打开对话模态失败"));
				// 对话是模态栈成员，但它自带可交互控制台：一旦被当成"挡世界的模态"，
				// 整屏 scrim 会盖住选项，表现为「选项点不动、只能按 Esc 关掉」。
				Check(!UI->HasBlockingModal(), TEXT("对话不该触发整屏遮罩（会吃掉选项点击）"));
				Check(UI->IsModalOpen(ETCModalType::Dialogue), TEXT("对话模态未进入模态栈"));
				Check(!UI->OpenModal(ETCModalType::Inventory), TEXT("对话进行中未阻止打开背包模态"));
				UI->CloseAllModals();
				Check(!UI->HasBlockingModal(), TEXT("关闭全部模态后仍残留遮罩"));
			}
		}
	}

	if (Failures.Num() == 0)
	{
		OutDetails = TEXT("ExecCalc/TempHP/装备AC存档/战斗经济与悬停预测/18技能角色表与UI模态全部通过");
		return true;
	}

	OutDetails = FString::Join(Failures, TEXT("; "));
	return false;
}
