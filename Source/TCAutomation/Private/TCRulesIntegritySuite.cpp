// Copyright TheChiBaCity. All Rights Reserved.

#include "TCRulesIntegritySuite.h"
#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCCharacterBase.h"
#include "TCDnDRuleLibrary.h"
#include "TCCombatActionCatalog.h"
#include "TCItemCatalog.h"
#include "TCGameplayAbility_Attack.h"
#include "TCRuleQuerySubsystem.h"
#include "TCStatusEffects.h"
#include "TCTurnManagerSubsystem.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCGameplayTags.h"
#include "TCInterfaces.h"
#include "TCServiceRegistry.h"
#include "Engine/World.h"

bool UTCRulesIntegritySuite::RunSuite(UWorld* World, FString& OutDetails)
{
	if (!World)
	{
		OutDetails = TEXT("无 World 上下文");
		return false;
	}

	UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>();
	UTCTurnManagerSubsystem* TurnManager = World->GetSubsystem<UTCTurnManagerSubsystem>();
	ITCRuleQueryService* Rules = TCGetRuleQueryService(World);
	ITCGridQueryService* Grid = TCGetGridQueryService(World);
	if (!Registry || !Ledger || !TurnManager || !Rules || !Grid)
	{
		OutDetails = TEXT("缺少核心子系统");
		return false;
	}

	TArray<FString> Failures;
	auto Check = [&Failures](bool bCondition, const FString& Msg)
	{
		if (!bCondition)
		{
			Failures.Add(Msg);
		}
	};

	const FTCEntityId InvId = FTCEntityId::FromString(TEXT("Party_Investigator"));
	const FTCEntityId ClericId = FTCEntityId::FromString(TEXT("Party_Cleric"));
	const FTCEntityId GuardId = FTCEntityId::FromString(TEXT("NPC_DockGuard_01"));
	const FTCEntityId Guard2Id = FTCEntityId::FromString(TEXT("NPC_DockGuard_02"));

	UTCAbilitySystemComponent* InvASC = Registry->FindAbilitySystem(InvId);
	UTCAbilitySystemComponent* ClericASC = Registry->FindAbilitySystem(ClericId);
	UTCAttributeSet* InvAttrs = Registry->FindAttributeSet(InvId);
	UTCAttributeSet* ClericAttrs = Registry->FindAttributeSet(ClericId);
	const ITCCombatant* InvCombatant = Cast<ITCCombatant>(Registry->FindCharacter(InvId));
	const ITCCombatant* ClericCombatant = Cast<ITCCombatant>(Registry->FindCharacter(ClericId));
	const ITCCombatant* GuardCombatant = Cast<ITCCombatant>(Registry->FindCharacter(GuardId));
	const ITCCombatant* Guard2Combatant = Cast<ITCCombatant>(Registry->FindCharacter(Guard2Id));

	Check(InvASC && ClericASC && InvAttrs && ClericAttrs && InvCombatant && ClericCombatant && GuardCombatant && Guard2Combatant,
		TEXT("小队 / 守卫的 GAS 组件或战斗参与者接口缺失"));
	if (Failures.Num() > 0)
	{
		OutDetails = FString::Join(Failures, TEXT("; "));
		return false;
	}

	// 用角色身上真实的 EntityId（含确定性 GUID），而不是测试里临时拼出来的 Id
	const FTCEntityId InvEntity = InvCombatant->GetEntityId();
	const FTCEntityId ClericEntity = ClericCombatant->GetEntityId();
	const FTCEntityId GuardEntity = GuardCombatant->GetEntityId();
	const FTCEntityId Guard2Entity = Guard2Combatant->GetEntityId();

	// 1. 检定优势：请求里的优势必须真正生效，并与状态劣势按 5e 规则抵消
	{
		FTCRollRequest Base;
		Base.RollerId = InvEntity;
		Base.CheckOrSkillTag = TCTags::Skill::Persuasion;
		Base.DC = 12;
		Base.ContextSeedKey = FName(TEXT("Suite:Advantage"));

		FTCRollRequest Adv = Base;
		Adv.BaseAdvMode = ETCAdvantageMode::Advantage;
		FTCRollRequest Dis = Base;
		Dis.BaseAdvMode = ETCAdvantageMode::Disadvantage;

		const FTCRollResult NormalRoll = Rules->ExecuteDeterministicRoll(Base);
		const FTCRollResult AdvRoll = Rules->ExecuteDeterministicRoll(Adv);
		const FTCRollResult DisRoll = Rules->ExecuteDeterministicRoll(Dis);

		Check(NormalRoll.AppliedAdvMode == ETCAdvantageMode::Normal
			&& AdvRoll.AppliedAdvMode == ETCAdvantageMode::Advantage
			&& DisRoll.AppliedAdvMode == ETCAdvantageMode::Disadvantage,
			TEXT("请求的优/劣势没有生效（Help 等辅助对骰面无效）"));
		Check(AdvRoll.ChosenDie == FMath::Max(AdvRoll.RawDie1, AdvRoll.RawDie2),
			TEXT("优势未取两颗骰中的较高值"));
		Check(DisRoll.ChosenDie == FMath::Min(DisRoll.RawDie1, DisRoll.RawDie2),
			TEXT("劣势未取两颗骰中的较低值"));
		Check(NormalRoll.ChosenDie == NormalRoll.RawDie1 && NormalRoll.RawDie2 > 0,
			TEXT("普通检定应取第一颗主骰"));
		Check(NormalRoll.RawDie1 == AdvRoll.RawDie1 && NormalRoll.RawDie1 == DisRoll.RawDie1,
			TEXT("切换优势模式污染了第一颗主骰"));
		Check(AdvRoll.FinalTotal == AdvRoll.ChosenDie + AdvRoll.TotalBonus + AdvRoll.BonusDieTotal,
			TEXT("优势检定的最终值构成不正确"));

		// 优势 + 状态劣势（倒地）→ 按 5e 抵消为普通
		InvASC->AddLooseGameplayTag(TCTags::State::Prone);
		const FTCRollResult CancelledRoll = Rules->ExecuteDeterministicRoll(Adv);
		InvASC->RemoveLooseGameplayTag(TCTags::State::Prone);
		Check(CancelledRoll.AppliedAdvMode == ETCAdvantageMode::Normal && CancelledRoll.ChosenDie == CancelledRoll.RawDie1,
			TEXT("请求优势与倒地劣势没有按 5e 规则抵消"));

		// 状态解除后结果回到基线（确定性）
		const FTCRollResult NormalAgain = Rules->ExecuteDeterministicRoll(Base);
		Check(NormalAgain.RawDie1 == NormalRoll.RawDie1 && NormalAgain.FinalTotal == NormalRoll.FinalTotal,
			TEXT("同节点重复检定结果不一致（确定性被破坏）"));
	}

	// 2. 攻击骰种子包含攻击者身份
	{
		constexpr int64 SeedBase = 123456789LL;
		const FName Context(TEXT("R1:S1:Attack"));
		const int64 InvestigatorSeed = UTCGameplayAbility_Attack::ComputeAttackSeed(SeedBase, InvEntity, GuardEntity, Context);
		const int64 ClericSeed = UTCGameplayAbility_Attack::ComputeAttackSeed(SeedBase, ClericEntity, GuardEntity, Context);
		const int64 InvestigatorSeedAgain = UTCGameplayAbility_Attack::ComputeAttackSeed(SeedBase, InvEntity, GuardEntity, Context);
		const int64 NextSequenceSeed = UTCGameplayAbility_Attack::ComputeAttackSeed(SeedBase, InvEntity, GuardEntity, FName(TEXT("R1:S2:Attack")));
		const int64 OtherTargetSeed = UTCGameplayAbility_Attack::ComputeAttackSeed(SeedBase, InvEntity, Guard2Entity, Context);

		Check(InvestigatorSeed == InvestigatorSeedAgain, TEXT("同攻击者同上下文的攻击种子不稳定"));
		Check(InvestigatorSeed != ClericSeed,
			TEXT("同轮两名攻击者对同一目标的同序号攻击取到相同种子（骰面会相同）"));
		Check(InvestigatorSeed != NextSequenceSeed && InvestigatorSeed != OtherTargetSeed,
			TEXT("动作序号或目标变化未影响攻击种子"));
	}

	// 3. 专注被打断：挂在队友 ASC 上的祝福一并移除
	{
		const FGameplayEffectContextHandle BlessCtx = ClericASC->MakeEffectContext();
		const FActiveGameplayEffectHandle BlessHandle = ClericASC->ApplyGameplayEffectToTarget(
			UTCGE_Status_Bless::StaticClass()->GetDefaultObject<UGameplayEffect>(), InvASC, 1.f, BlessCtx);
		FTCTurnEffectSpec BlessSpec;
		BlessSpec.InstanceId = FGuid::NewGuid();
		BlessSpec.StatusId = FName(TEXT("Bless"));
		BlessSpec.ConditionTag = TCTags::State::Bless;
		BlessSpec.SourceId = ClericEntity;
		BlessSpec.TargetId = InvEntity;
		BlessSpec.RemainingRounds = 3;
		BlessSpec.TickPhase = ETCTurnTickPhase::OnSourceTurnStart;
		BlessSpec.bIsConcentration = true;
		InvASC->RegisterTurnEffect(BlessSpec, BlessHandle);
		ClericASC->AddLooseGameplayTag(TCTags::State::Concentration);
		Check(InvASC->HasMatchingGameplayTag(TCTags::State::Bless), TEXT("祝福未挂载到队友身上"));

		const float OldCon = ClericAttrs->GetConstitution();
		const float OldMaxHp = ClericAttrs->GetMaxHealth();
		const float OldHp = ClericAttrs->GetHealth();
		ClericAttrs->SetConstitution(2.f); // -4 CON 调整值
		ClericAttrs->SetMaxHealth(100.f);
		ClericAttrs->SetHealth(80.f);

		// DC = 20，roll + (-4) <= 16 < 20：必然豁免失败
		ClericAttrs->ApplyDirectDamage(40.f, ClericASC->MakeEffectContext());

		Check(!InvASC->HasMatchingGameplayTag(TCTags::State::Bless) && InvASC->GetActiveTurnEffectCount() == 0,
			TEXT("专注被打断后，队友身上的祝福没有移除"));
		Check(!ClericASC->HasMatchingGameplayTag(TCTags::State::Concentration),
			TEXT("专注被打断后施法者仍带有专注标签"));

		ClericAttrs->SetConstitution(OldCon);
		ClericAttrs->SetMaxHealth(OldMaxHp);
		ClericAttrs->SetHealth(OldHp);
	}

	// 4. 奇袭只让敌对一方受惊；连续推进回合不卡死
	{
		TurnManager->StartEncounter(FName(TEXT("Enc_VS_DockGate")), InvEntity, true);
		Check(TurnManager->IsInCombat(), TEXT("奇袭遭遇未成功启动"));

		if (TurnManager->IsInCombat())
		{
			for (const FTCInitiativeEntry& Entry : TurnManager->GetInitiativeOrder())
			{
				if (Entry.PlayerIndex >= 0)
				{
					Check(!Entry.bSurprised, FString::Printf(TEXT("小队 %s 在自己发起的偷袭中受惊了"), *Entry.EntityId.ToString()));
				}
				else
				{
					Check(Entry.bSurprised, FString::Printf(TEXT("敌方 %s 未被偷袭受惊"), *Entry.EntityId.ToString()));
				}
			}

			// 首轮要连续跳过受惊单位：任何时刻当前行动者都必须是存活单位
			for (int32 Step = 0; Step < 6 && TurnManager->IsInCombat(); ++Step)
			{
				const ATCCharacterBase* ActiveActor = Cast<ATCCharacterBase>(Registry->FindCharacter(TurnManager->GetActiveEntityId()));
				Check(ActiveActor && ActiveActor->IsCombatAlive(), TEXT("奇袭首轮推进：回合停在了不可行动的单位上"));
				TurnManager->ForceEndActiveTurn();
			}
			TurnManager->EndCombat();
		}

		// 非奇袭（对话翻脸 / 被守卫发现）：任何一方都不受惊
		TurnManager->StartEncounter(FName(TEXT("Enc_VS_DockGate")), InvEntity, false);
		if (TurnManager->IsInCombat())
		{
			for (const FTCInitiativeEntry& Entry : TurnManager->GetInitiativeOrder())
			{
				Check(!Entry.bSurprised, FString::Printf(TEXT("非奇袭遭遇中 %s 却受惊了"), *Entry.EntityId.ToString()));
			}
		}

		// 5. 被拒提案不推进动作序号；受理的动作才推进；战后清掉全部回合内状态
		if (TurnManager->IsInCombat())
		{
			int32 Safety = 8;
			while (TurnManager->IsInCombat() && TurnManager->GetActivePlayerIndex() < 0 && Safety-- > 0)
			{
				TurnManager->ForceEndActiveTurn();
			}

			if (TurnManager->IsInCombat() && TurnManager->GetActivePlayerIndex() >= 0)
			{
				const FTCEntityId ActiveId = TurnManager->GetActiveEntityId();
				UTCAttributeSet* ActiveAttrs = Registry->FindAttributeSet(ActiveId);
				UTCAbilitySystemComponent* ActiveASC = Registry->FindAbilitySystem(ActiveId);
				ActiveAttrs->SetActionPoints(1.f);
				ActiveAttrs->SetBonusActionPoints(1.f);
				ActiveAttrs->SetMovementBudgetUnits(ActiveAttrs->GetMaxMovementUnits());

				// 超出射程的烈火瓶：必须被拒，且不能改变后续动作的骰面
				Ledger->AddItemToContainer(FName(TEXT("Player_Inventory")), FName(TEXT("Bomb_AlchemistFire")), 1);
				FTCCombatActionProposal OutOfRange;
				OutOfRange.ActorId = ActiveId;
				OutOfRange.AbilityId = FName(TEXT("FireBomb"));
				OutOfRange.TargetCell = FTCCellCoord(12, 8, 0);
				const int32 SequenceBefore = TurnManager->GetTurnActionSequence();
				Check(!TurnManager->SubmitProposal(OutOfRange, 0), TEXT("超出射程的烈火瓶未被拒绝"));
				Check(TurnManager->GetTurnActionSequence() == SequenceBefore,
					TEXT("被拒绝的提案推进了动作序号（可用来免费换骰）"));
				Ledger->ConsumeItem(FName(TEXT("Player_Inventory")), FName(TEXT("Bomb_AlchemistFire")), 1);

				// 被受理且掷骰的动作才占用一个序号
				Ledger->AddItemToContainer(FName(TEXT("Player_Inventory")), FName(TEXT("Potion_Healing")), 1);
				ActiveAttrs->SetHealth(FMath::Max(1.f, ActiveAttrs->GetHealth() - 5.f));
				FTCCombatActionProposal Potion;
				Potion.ActorId = ActiveId;
				Potion.AbilityId = FName(TEXT("UsePotion"));
				Potion.TargetEntityId = ActiveId;
				const bool bPotionAccepted = TurnManager->SubmitProposal(Potion, 0);
				Check(bPotionAccepted && TurnManager->GetTurnActionSequence() == SequenceBefore + 1,
					TEXT("被受理的掷骰动作未推进动作序号"));
				Ledger->ConsumeItem(FName(TEXT("Player_Inventory")), FName(TEXT("Potion_Healing")), 1);

				// 毒瓶：中毒状态（State.Condition.Poisoned）必须有玩法可达来源——动作表里要给得出、
				// 需要背包里的毒瓶、投掷后扣物品与主行动。中毒与否由目标体质豁免决定（确定性种子），
				// 这里不断言"必定中毒"，只锁接线与行动经济。
				{
					const TArray<FTCCombatActionDef> InvActions = UTCCombatActionCatalog::GetActionsForEntity(World, InvId);
					const bool bHasPoisonBomb = InvActions.ContainsByPredicate([](const FTCCombatActionDef& Def)
					{
						return Def.AbilityId == FName(TEXT("PoisonBomb"))
							&& Def.RequiredItemId == FName(TEXT("Bomb_PoisonVial"));
					});
					Check(bHasPoisonBomb, TEXT("调查员动作表里没有毒瓶（中毒状态缺少玩法来源）"));

					Ledger->AddItemToContainer(FName(TEXT("Player_Inventory")), FName(TEXT("Bomb_PoisonVial")), 1);
					const int32 VialsBefore = Ledger->GetItemCount(FName(TEXT("Player_Inventory")), FName(TEXT("Bomb_PoisonVial")));

					FTCCombatActionProposal PoisonBombFar;
					PoisonBombFar.ActorId = ActiveId;
					PoisonBombFar.AbilityId = FName(TEXT("PoisonBomb"));
					PoisonBombFar.TargetCell = FTCCellCoord(12, 8, 0);
					Check(!TurnManager->SubmitProposal(PoisonBombFar, 0), TEXT("超出射程的毒瓶未被拒绝"));

					ActiveAttrs->SetActionPoints(1.f);
					FTCCellCoord SelfCell = FTCCellCoord::Invalid();
					if (const AActor* ActiveActor = Registry->FindCharacter(ActiveId))
					{
						SelfCell = Grid->WorldToCell(ActiveActor->GetActorLocation() - FVector(0.f, 0.f, 96.f));
					}
					FTCCombatActionProposal PoisonBombNear;
					PoisonBombNear.ActorId = ActiveId;
					PoisonBombNear.AbilityId = FName(TEXT("PoisonBomb"));
					PoisonBombNear.TargetCell = SelfCell;
					const bool bPoisonAccepted = TurnManager->SubmitProposal(PoisonBombNear, 0);
					Check(bPoisonAccepted, TEXT("射程内毒瓶投掷未被受理"));
					Check(ActiveAttrs->GetActionPoints() < 1.f, TEXT("毒瓶投掷后主行动未被消耗"));
					Check(Ledger->GetItemCount(FName(TEXT("Player_Inventory")), FName(TEXT("Bomb_PoisonVial"))) == VialsBefore - 1,
						TEXT("毒瓶投掷后未从背包扣除物品"));
				}

				// 非专注回合状态（回避）：战斗结束后必须清干净
				ActiveAttrs->SetActionPoints(1.f);
				FTCCombatActionProposal Dodge;
				Dodge.ActorId = ActiveId;
				Dodge.AbilityId = FName(TEXT("Dodge"));
				const bool bDodgeAccepted = TurnManager->SubmitProposal(Dodge, 0);
				Check(bDodgeAccepted && ActiveASC->HasMatchingGameplayTag(TCTags::State::Dodging),
					TEXT("回避未挂载 Dodging 状态"));

				TurnManager->EndCombat();

				Check(ActiveASC->GetActiveTurnEffectCount() == 0 && !ActiveASC->HasMatchingGameplayTag(TCTags::State::Dodging),
					TEXT("战斗结束后非专注回合状态（回避）未被清除"));
			}
		}
		if (TurnManager->IsInCombat())
		{
			TurnManager->EndCombat();
		}
	}

	// 5.5 数据化通道自证：内置角色表里 FactionTagName 为空，CSV/资产里才写 Enemy。
	// 能读到即说明 DT_Characters.csv（或 DA_CharacterRoster）确实覆盖了内置表——
	// 否则"策划改表"只是幻觉，实际仍在跑代码里写死的那套。
	{
		const FTCCharacterSeed* GuardSeed = UTCItemCatalog::FindCharacterSeed(GuardId);
		Check(GuardSeed != nullptr, TEXT("找不到守卫角色卡"));
		if (GuardSeed)
		{
			Check(GuardSeed->FactionTagName == TEXT("Enemy"),
				TEXT("角色卡未从 CSV/资产加载（FactionTagName 仍为空，说明仍走内置回退）"));
			Check(GuardSeed->AbilityIds.Num() > 0, TEXT("角色卡未配置动作集（AbilityIds 为空）"));
			Check(GuardSeed->Equipment.Num() > 0, TEXT("角色卡未配置装备栏"));
		}
	}

	// 5.5 数据化通道自证：内置角色表里 FactionTagName 为空，CSV/资产里才写 Enemy。
	// 能读到即说明 DT_Characters.csv（或 DA_CharacterRoster）确实覆盖了内置表——
	// 否则"策划改表"只是幻觉，实际仍在跑代码里写死的那套。
	{
		const FTCCharacterSeed* GuardSeed = UTCItemCatalog::FindCharacterSeed(GuardId);
		Check(GuardSeed != nullptr, TEXT("找不到守卫角色卡"));
		if (GuardSeed)
		{
			Check(GuardSeed->FactionTagName == TEXT("Enemy"),
				TEXT("角色卡未从 CSV/资产加载（FactionTagName 仍为空，说明仍走内置回退）"));
			Check(GuardSeed->AbilityIds.Num() > 0, TEXT("角色卡未配置动作集（AbilityIds 为空）"));
			Check(GuardSeed->Equipment.Num() > 0, TEXT("角色卡未配置装备栏"));
		}
	}

	// 6. 卸甲后 AC 回落到天然 AC，盾牌加值不重复叠加
	{
		const int32 ArmedAC = FMath::RoundToInt(ClericAttrs->GetArmorClass());
		const int32 NaturalAC = 10 + UTCDnDRuleLibrary::GetAbilityModifier(FMath::RoundToInt(ClericAttrs->GetDexterity()));
		const int32 ShieldBonus = 2; // 铁箍圆盾

		Check(Ledger->UnequipSlotToContainer(ClericId, ETCEquipSlot::Armor), TEXT("卸下牧师鳞甲失败"));
		const int32 UnarmedAC = FMath::RoundToInt(ClericAttrs->GetArmorClass());
		Check(UnarmedAC == NaturalAC + ShieldBonus,
			FString::Printf(TEXT("卸甲后 AC 应为天然 AC %d + 盾 %d，实际 %d"), NaturalAC, ShieldBonus, UnarmedAC));
		Check(UnarmedAC < ArmedAC, TEXT("卸甲后 AC 没有下降"));

		Check(Ledger->EquipItemFromContainer(ClericId, ETCEquipSlot::Armor, FName(TEXT("Armor_ScaleMail"))),
			TEXT("重新穿上鳞甲失败"));
		Check(FMath::RoundToInt(ClericAttrs->GetArmorClass()) == ArmedAC,
			FString::Printf(TEXT("重新穿甲后 AC 未回到原值 %d（发生了叠加），实际 %.0f"),
				ArmedAC, ClericAttrs->GetArmorClass()));
	}

	// 7. AoE 只覆盖目标格所在的层：楼下的爆炸不会波及高台
	{
		const FTCCellCoord GroundCell = Grid->WorldToCell(FVector(0.f, 0.f, 0.f));
		const FTCCellCoord PlatformCell = Grid->WorldToCell(FVector(1050.f, 0.f, 200.f));
		Check(GroundCell.IsValid() && PlatformCell.IsValid() && GroundCell.Layer != PlatformCell.Layer,
			TEXT("无法取到地面 / 高台两个不同层的格子"));

		if (GroundCell.IsValid())
		{
			const TArray<FTCCellCoord> GroundAoE = Grid->QueryAoECells(GroundCell, GroundCell, ETCAoEShape::Sphere, 1);
			Check(GroundAoE.Contains(GroundCell) && GroundAoE.Num() > 1, TEXT("地面 1 格球形范围没有覆盖自身与邻格"));
			Check(!GroundAoE.ContainsByPredicate([&PlatformCell](const FTCCellCoord& Cell) { return Cell.Layer == PlatformCell.Layer; }),
				TEXT("地面 AoE 把高台层的格子也算进了范围"));
		}
		if (PlatformCell.IsValid())
		{
			const TArray<FTCCellCoord> PlatformAoE = Grid->QueryAoECells(PlatformCell, PlatformCell, ETCAoEShape::Sphere, 1);
			Check(PlatformAoE.Num() > 0 && !PlatformAoE.ContainsByPredicate([&PlatformCell](const FTCCellCoord& Cell) { return Cell.Layer != PlatformCell.Layer; }),
				TEXT("高台 AoE 把其他层的格子也算进了范围"));
		}
	}

	// 5.6 车卡数据链路：职业卡 → 玩家卡 → 目录覆盖 → 动作集切换；用完立即复位，
	// 避免污染后续套件（套件共用同一个 World 与静态目录）。
	{
		const FTCClassCard* ClericClass = UTCItemCatalog::FindClassCard(FName(TEXT("Cleric")));
		Check(ClericClass != nullptr, TEXT("找不到牧师职业卡（DT_Classes.csv/内置表）"));
		if (ClericClass)
		{
			UTCItemCatalog::ApplyPlayerCharacterCard(
				UTCItemCatalog::MakePlayerCardFromClass(*ClericClass, TEXT("测试牧师")));

			const FTCCharacterSeed* Overridden = UTCItemCatalog::FindCharacterSeed(InvId);
			Check(Overridden && Overridden->DisplayName == TEXT("测试牧师"),
				TEXT("车卡未覆盖玩家角色名"));
			Check(Overridden && Overridden->AbilityScores.Wisdom == 16,
				TEXT("车卡未应用职业六维（感知应为 16）"));

			const TArray<FTCCombatActionDef> ClericActions = UTCCombatActionCatalog::GetActionsForEntity(World, InvId);
			Check(ClericActions.ContainsByPredicate([](const FTCCombatActionDef& Def)
			{
				return Def.AbilityId == FName(TEXT("SacredFlame"));
			}), TEXT("车卡切到牧师后动作集里没有圣火术（动作集未按角色卡切换）"));

			UTCItemCatalog::ResetPlayerCharacterCard();
			Check(!UTCItemCatalog::HasPlayerCharacterCard(), TEXT("车卡覆盖未复位"));
		}
	}

	// 5.6 车卡数据链路：职业卡 → 玩家卡 → 目录覆盖 → 动作集切换；用完立即复位，
	// 避免污染后续套件（套件共用同一个 World 与静态目录）。
	{
		const FTCClassCard* ClericClass = UTCItemCatalog::FindClassCard(FName(TEXT("Cleric")));
		Check(ClericClass != nullptr, TEXT("找不到牧师职业卡（DT_Classes.csv/内置表）"));
		if (ClericClass)
		{
			UTCItemCatalog::ApplyPlayerCharacterCard(
				UTCItemCatalog::MakePlayerCardFromClass(*ClericClass, TEXT("测试牧师")));

			const FTCCharacterSeed* Overridden = UTCItemCatalog::FindCharacterSeed(InvId);
			Check(Overridden && Overridden->DisplayName == TEXT("测试牧师"),
				TEXT("车卡未覆盖玩家角色名"));
			Check(Overridden && Overridden->AbilityScores.Wisdom == 16,
				TEXT("车卡未应用职业六维（感知应为 16）"));

			const TArray<FTCCombatActionDef> ClericActions = UTCCombatActionCatalog::GetActionsForEntity(World, InvId);
			Check(ClericActions.ContainsByPredicate([](const FTCCombatActionDef& Def)
			{
				return Def.AbilityId == FName(TEXT("SacredFlame"));
			}), TEXT("车卡切到牧师后动作集里没有圣火术（动作集未按角色卡切换）"));

			UTCItemCatalog::ResetPlayerCharacterCard();
			Check(!UTCItemCatalog::HasPlayerCharacterCard(), TEXT("车卡覆盖未复位"));
		}
	}

	if (Failures.Num() == 0)
	{
		OutDetails = TEXT("检定优势与抵消 / 攻击骰含攻击者 / 奇袭按阵营 / 专注跨 ASC 清理 / 被拒提案不换骰 / 战后清状态 / 卸甲 AC 回落 / AoE 分层全部通过");
		return true;
	}

	OutDetails = FString::Join(Failures, TEXT("; "));
	return false;
}
