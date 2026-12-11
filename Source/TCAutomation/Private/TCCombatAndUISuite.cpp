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
#include "TCInterfaces.h"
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

			// 豁免类 / AoE 预览：必须标记 bIsSavingThrow，避免 UI 把"豁免失败率"误标成"命中%"
			const FTCCombatHoverPreview FlamePrev = TurnManager->PreviewCombatTarget(InvId, FName(TEXT("SacredFlame")), GuardId, FTCCellCoord::Invalid());
			Check(FlamePrev.bIsSavingThrow && FlamePrev.SaveDC > 0, TEXT("圣火术预览未标记为豁免类或缺少 SaveDC"));
			const FTCCombatHoverPreview BombPrev = TurnManager->PreviewCombatTarget(InvId, FName(TEXT("FireBomb")), GuardId, FTCCellCoord::Invalid());
			Check(BombPrev.bIsSavingThrow && BombPrev.SaveDC == 0, TEXT("烈火瓶预览未标记为范围效果（SaveDC 应为 0）"));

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

	// 3.4 敌方消耗品自持：敌人用药/炸弹必须从自身容器扣减，绝不能误扣队伍共享背包
	{
		UTCAttributeSet* GuardAttrs = Registry->FindAttributeSet(GuardId);
		const FName PartyBag(TEXT("Player_Inventory"));
		const FName GuardBag = TurnManager->ResolveItemContainer(GuardId);

		// 容器解析口径：小队 -> 共享背包，敌人 -> 自身容器
		Check(TurnManager->ResolveItemContainer(InvId) == PartyBag, TEXT("小队单位的消耗品容器应解析为共享背包"));
		Check(GuardBag == FName(TEXT("Container_NPC_DockGuard_01")), TEXT("敌方单位的消耗品容器应解析为自身容器"));

		// 数据接线：敌人角色种子应配置爆弹/药水，AI 才有料可用
		if (const FTCCharacterSeed* GuardSeed = UTCItemCatalog::FindCharacterSeed(GuardId))
		{
			bool bSeedHasBomb = false;
			bool bSeedHasPotion = false;
			for (const TPair<FName, int32>& Stack : GuardSeed->StartingItems)
			{
				if (Stack.Key == FName(TEXT("Bomb_AlchemistFire")) || Stack.Key == FName(TEXT("Bomb_PoisonVial")))
				{
					bSeedHasBomb = true;
				}
				if (Stack.Key == FName(TEXT("Potion_Healing")))
				{
					bSeedHasPotion = true;
				}
			}
			Check(bSeedHasBomb && bSeedHasPotion, TEXT("敌方角色种子未同时配置爆弹与治疗药水"));
		}
		else
		{
			Check(false, TEXT("未能读取敌方角色种子"));
		}

		if (GuardAttrs)
		{
			// 战外自由使用：敌人饮用药水应从自身容器扣、玩家背包不变
			const int32 PlayerPotionsBefore = Ledger->GetItemCount(PartyBag, FName(TEXT("Potion_Healing")));
			Ledger->AddItemToContainer(GuardBag, FName(TEXT("Potion_Healing")), 1);
			const int32 GuardPotionsBefore = Ledger->GetItemCount(GuardBag, FName(TEXT("Potion_Healing")));
			GuardAttrs->SetHealth(FMath::Max(1.f, GuardAttrs->GetHealth() - 8.f));
			const float GuardDamagedHP = GuardAttrs->GetHealth();
			Check(TurnManager->UseConsumableItem(GuardId, FName(TEXT("Potion_Healing"))), TEXT("敌方战外饮用药水失败"));
			Check(Ledger->GetItemCount(GuardBag, FName(TEXT("Potion_Healing"))) == GuardPotionsBefore - 1,
				TEXT("敌方战外用药未从自身容器扣减"));
			Check(Ledger->GetItemCount(PartyBag, FName(TEXT("Potion_Healing"))) == PlayerPotionsBefore,
				TEXT("敌方战外用药误扣了玩家共享背包"));
			Check(GuardAttrs->GetHealth() > GuardDamagedHP, TEXT("敌方战外用药未恢复生命值"));

			// 战斗中：进入 Guard_01 的回合，以 -1 提交敌方用药提案，验证战斗路径同样扣自身容器
			if (!TurnManager->IsInCombat())
			{
				TurnManager->StartEncounter(FName(TEXT("Enc_VS_DockGate")), InvId, false);
			}
			int32 GuardSafety = 16;
			while (TurnManager->IsInCombat() && TurnManager->GetActiveEntityId() != GuardId && GuardSafety-- > 0)
			{
				TurnManager->ForceEndActiveTurn();
			}
			if (TurnManager->IsInCombat() && TurnManager->GetActiveEntityId() == GuardId)
			{
				const int32 PlayerPotionsMid = Ledger->GetItemCount(PartyBag, FName(TEXT("Potion_Healing")));
				Ledger->AddItemToContainer(GuardBag, FName(TEXT("Potion_Healing")), 1);
				const int32 GuardPotionsMid = Ledger->GetItemCount(GuardBag, FName(TEXT("Potion_Healing")));
				GuardAttrs->SetBonusActionPoints(1.f);
				FTCCombatActionProposal EnemyPotion;
				EnemyPotion.ActorId = GuardId;
				EnemyPotion.AbilityId = FName(TEXT("UsePotion"));
				EnemyPotion.TargetEntityId = GuardId;
				Check(TurnManager->SubmitProposal(EnemyPotion, -1), TEXT("敌方回合饮用药水提案被拒"));
				Check(Ledger->GetItemCount(GuardBag, FName(TEXT("Potion_Healing"))) == GuardPotionsMid - 1,
					TEXT("敌方战斗用药未从自身容器扣减"));
				Check(Ledger->GetItemCount(PartyBag, FName(TEXT("Potion_Healing"))) == PlayerPotionsMid,
					TEXT("敌方战斗用药误扣了玩家共享背包"));
			}
			else
			{
				Check(false, TEXT("推进回合未能到达 Guard_01 的回合，无法验证战斗用药路径"));
			}
			if (TurnManager->IsInCombat())
			{
				TurnManager->EndCombat();
			}
		}
	}

	// 3.5 近身远程劣势（5e）：远程攻击者贴身敌人时应劣势，拉开后不应再被判近身劣势
	{
		AActor* AttackerActor = Registry->FindCharacter(InvId);
		const ITCCombatant* SelfC = Cast<ITCCombatant>(AttackerActor);
		AActor* HostileActor = nullptr;
		const ITCCombatant* HostileC = nullptr;
		if (AttackerActor && SelfC)
		{
			for (const FTCEntityId& Id : Registry->GetAllEntityIds())
			{
				AActor* A = Registry->FindCharacter(Id);
				const ITCCombatant* C = Cast<ITCCombatant>(A);
				if (A && C && C->IsCombatAlive() && C->GetFactionTag() != SelfC->GetFactionTag())
				{
					HostileActor = A;
					HostileC = C;
					break;
				}
			}
		}
		Check(AttackerActor && HostileActor, TEXT("近身远程用例缺少攻击者或存活敌人"));
		if (AttackerActor && HostileActor && HostileC)
		{
			auto HasMeleeRangedDisadv = [](const FTCResolvedAttackFormula& F) -> bool
			{
				for (const FTCModifierBreakdown& M : F.Modifiers)
				{
					if (M.bGrantsDisadvantage && M.SourceLabel.ToString().Contains(TEXT("近身远程")))
					{
						return true;
					}
				}
				return false;
			};

			const FVector SavedAttacker = AttackerActor->GetActorLocation();
			const FVector SavedHostile = HostileActor->GetActorLocation();
			const FTCEntityId HostileId = HostileC->GetEntityId();

			FTCVisionResult Vision;
			Vision.bHasLineOfSight = true;
			Vision.Cover = ETCCoverLevel::None;
			Vision.bHighGroundBonus = false;

			// 贴身：应触发近身远程劣势
			AttackerActor->SetActorLocation(SavedHostile + FVector(TCGridConstants::CellSizeCm * 0.6f, 0.f, 0.f));
			const FTCResolvedAttackFormula Near = UTCCombatActionCatalog::ResolveAttackFormula(
				World, InvId, HostileId, FName(TEXT("RangedAttack")), Vision);
			Check(HasMeleeRangedDisadv(Near), TEXT("远程攻击贴身敌人未施加近身劣势"));
			Check(Near.AdvMode == ETCAdvantageMode::Disadvantage, TEXT("近身远程劣势未体现在 AdvMode"));

			// 拉开：不应再有近身远程劣势
			AttackerActor->SetActorLocation(SavedHostile + FVector(0.f, TCGridConstants::CellSizeCm * 25.f, 0.f));
			const FTCResolvedAttackFormula Far = UTCCombatActionCatalog::ResolveAttackFormula(
				World, InvId, HostileId, FName(TEXT("RangedAttack")), Vision);
			Check(!HasMeleeRangedDisadv(Far), TEXT("拉开距离后仍被判近身远程劣势"));

			AttackerActor->SetActorLocation(SavedAttacker);
			HostileActor->SetActorLocation(SavedHostile);
		}
	}

	// 4. UI ViewModel 与模态栈检查
	// 4.0 战斗技能目录一致性：ID 唯一 + 显示名非空（UI / 日志 / 数据表共用同一张表，防止名称割裂）
	{
		const TArray<FTCCombatActionDef>& Defs = UTCCombatActionCatalog::GetAllActionDefs();
		Check(Defs.Num() > 0, TEXT("战斗动作目录为空"));
		TSet<FName> SeenIds;
		for (const FTCCombatActionDef& Def : Defs)
		{
			Check(Def.AbilityId != NAME_None, TEXT("战斗动作存在空 ID"));
			Check(!Def.DisplayName.IsEmpty(),
				FString::Printf(TEXT("战斗动作 %s 缺少显示名"), *Def.AbilityId.ToString()));
			Check(!SeenIds.Contains(Def.AbilityId),
				FString::Printf(TEXT("战斗动作 ID 重复：%s"), *Def.AbilityId.ToString()));
			Check(Def.AnimationSlots.Num() > 0,
				FString::Printf(TEXT("战斗动作 %s 缺少动画槽（新增动作必须数据驱动表现）"), *Def.AbilityId.ToString()));
			Check(Def.VfxStyle != ETCAbilityVfxStyle::None,
				FString::Printf(TEXT("战斗动作 %s 缺少 VFX 表现族"), *Def.AbilityId.ToString()));
			SeenIds.Add(Def.AbilityId);
		}

		const FTCCombatActionDef* PowerStrike = UTCCombatActionCatalog::FindActionDef(FName(TEXT("PowerStrike")));
		Check(PowerStrike && PowerStrike->ExecutionKind == ETCAbilityExecutionKind::GasAttack
			&& PowerStrike->HitStatusId == FName(TEXT("Prone"))
			&& PowerStrike->HitStatusSaveAbilityTag == TCTags::Ability::Constitution
			&& PowerStrike->HitStatusRounds == 1,
			TEXT("震荡猛击未从动作表声明命中倒地 / 体质豁免 / 1 轮"));

		const FTCCombatActionDef* Shove = UTCCombatActionCatalog::FindActionDef(FName(TEXT("Shove")));
		Check(Shove && Shove->ExecutionKind == ETCAbilityExecutionKind::OpposedSkill
			&& Shove->OpposedAttackerSkill == TCTags::Skill::Athletics
			&& Shove->OpposedDefenderSkills.Num() == 2
			&& Shove->AppliedStatusId == FName(TEXT("Prone")),
			TEXT("推撞未从动作表声明运动对抗与倒地状态"));

		const FTCCombatActionDef* SacredFlame = UTCCombatActionCatalog::FindActionDef(FName(TEXT("SacredFlame")));
		Check(SacredFlame && SacredFlame->ExecutionKind == ETCAbilityExecutionKind::SavingThrowDamage
			&& SacredFlame->PayloadDice.Count == 1 && SacredFlame->PayloadDice.Sides == 8
			&& SacredFlame->bIgnoreCover,
			TEXT("圣火术未从动作表声明 1d8 / 敏捷豁免 / 无视掩体"));

		const FTCCombatActionDef* FireBomb = UTCCombatActionCatalog::FindActionDef(FName(TEXT("FireBomb")));
		Check(FireBomb && FireBomb->ExecutionKind == ETCAbilityExecutionKind::ThrownAoE
			&& FireBomb->PayloadDice.Sides == 6
			&& FireBomb->PayloadDice.DamageTypeTag == TCTags::Damage::Fire
			&& FireBomb->AppliedStatusId == FName(TEXT("Burning")),
			TEXT("烈火瓶未从动作表声明 1d6 火焰 / 燃烧"));

		const FTCCombatActionDef* PoisonBomb = UTCCombatActionCatalog::FindActionDef(FName(TEXT("PoisonBomb")));
		Check(PoisonBomb && PoisonBomb->ExecutionKind == ETCAbilityExecutionKind::ThrownAoE
			&& PoisonBomb->PayloadDice.Sides == 4
			&& PoisonBomb->SaveDCFormula == ETCSaveDCFormula::Fixed && PoisonBomb->FixedSaveDC == 13
			&& PoisonBomb->AppliedStatusId == FName(TEXT("Poisoned")) && PoisonBomb->StatusRounds == 2,
			TEXT("毒瓶未从动作表声明 1d4 / DC13 体质 / 中毒 2 轮"));

		const FTCCombatActionDef* UsePotion = UTCCombatActionCatalog::FindActionDef(FName(TEXT("UsePotion")));
		Check(UsePotion && UsePotion->ExecutionKind == ETCAbilityExecutionKind::SelfHeal
			&& UsePotion->HealDice.Count == 2 && UsePotion->HealDice.Sides == 4
			&& UsePotion->HealDice.FlatBonus == 2,
			TEXT("治疗药水未从动作表声明 2d4+2"));
	}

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

				// 全灭结算卡：MaybeOpenDefeat 检测小队全灭并弹出失败卡；Esc 不关闭；存活时不误判。
				// 用 SetHealth(0) 模拟全灭（直接写属性不触发 OnDamaged/尸体转换），测后立即复原。
				UI->CloseAllModals();
				TArray<UTCAttributeSet*> PartyAttrs;
				TArray<float> SavedHP;
				for (const FTCEntityId& Id : Registry->GetAllEntityIds())
				{
					if (const ITCCombatant* C = Cast<ITCCombatant>(Registry->FindCharacter(Id)))
					{
						if (C->GetAssignedPlayerIndex() >= 0)
						{
							if (UTCAttributeSet* A = Registry->FindAttributeSet(Id))
							{
								PartyAttrs.Add(A);
								SavedHP.Add(A->GetHealth());
								A->SetHealth(0.f);
							}
						}
					}
				}
				Check(PartyAttrs.Num() > 0, TEXT("全灭用例未找到可清零的小队成员属性集"));

				// 全灭 → 应弹失败卡
				Check(UI->MaybeOpenDefeat(), TEXT("小队全灭时 MaybeOpenDefeat 应返回 true 并弹卡"));
				Check(UI->IsModalOpen(ETCModalType::Defeat), TEXT("小队全灭后未弹出失败结算卡"));
				Check(UI->HasBlockingModal(), TEXT("失败结算卡应为挡世界的阻塞模态"));
				Check(!UI->GetDefeatView().Title.IsEmpty(), TEXT("失败结算卡标题为空"));
				Check(UI->GetDefeatView().StatLines.Num() > 0, TEXT("失败结算卡统计行未生成"));

				// 幂等：全灭时再调一次不应重复压栈
				Check(UI->MaybeOpenDefeat(), TEXT("全灭时重复 MaybeOpenDefeat 应幂等返回 true"));
				Check(UI->GetModalDepth() == 1, TEXT("失败卡被重复压栈"));

				// Esc 不关闭（游戏结束级阻塞）
				UI->HandleEscapePressed();
				Check(UI->IsModalOpen(ETCModalType::Defeat), TEXT("Esc 不应关闭失败结算卡（必须读档或重开）"));

				// 复原生命后关闭
				for (int32 Index = 0; Index < PartyAttrs.Num(); ++Index)
				{
					PartyAttrs[Index]->SetHealth(SavedHP[Index]);
				}
				UI->CloseDefeat();
				Check(!UI->HasBlockingModal(), TEXT("关闭失败结算卡后仍残留遮罩"));

				// 小队存活时不应误判为全灭
				Check(!UI->MaybeOpenDefeat(), TEXT("小队存活时 MaybeOpenDefeat 不应弹卡"));
				Check(!UI->IsModalOpen(ETCModalType::Defeat), TEXT("小队存活时被误判为全灭"));
				UI->CloseAllModals();
			}
		}
	}

	if (Failures.Num() == 0)
	{
		OutDetails = TEXT("ExecCalc/TempHP/装备AC存档/战斗经济与悬停预测/近身远程劣势/敌方消耗品自持(容器/战斗与战外用药)/18技能角色表/UI模态/技能目录一致性/战斗全灭失败结算全部通过");
		return true;
	}

	OutDetails = FString::Join(Failures, TEXT("; "));
	return false;
}
