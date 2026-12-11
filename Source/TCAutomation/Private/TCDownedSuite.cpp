// Copyright TheChiBaCity. All Rights Reserved.

#include "TCDownedSuite.h"

#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCCharacterBase.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCGridSubsystem.h"
#include "TCCoreTypes.h"
#include "TCGameplayTags.h"
#include "TCSaveSubsystem.h"
#include "TCTurnManagerSubsystem.h"
#include "GameplayEffectTypes.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "GameFramework/Character.h"
#include "HAL/FileManager.h"

bool UTCDownedSuite::RunSuite(UWorld* World, FString& OutDetails)
{
	if (!World)
	{
		OutDetails = TEXT("无 World 上下文");
		return false;
	}

	UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	UTCSaveSubsystem* SaveSys = World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UTCSaveSubsystem>() : nullptr;
	if (!Registry || !SaveSys)
	{
		OutDetails = TEXT("缺少注册表或存档子系统");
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
	ATCCharacterBase* InvActor = Cast<ATCCharacterBase>(Registry->FindCharacter(InvId));
	UTCAttributeSet* InvAttrs = Registry->FindAttributeSet(InvId);
	UTCAbilitySystemComponent* InvASC = Registry->FindAbilitySystem(InvId);
	Check(InvActor && InvAttrs && InvASC, TEXT("主角角色/GAS 组件缺失"));
	if (Failures.Num() > 0)
	{
		OutDetails = FString::Join(Failures, TEXT("; "));
		return false;
	}

	// 记录原始状态，结束时完全还原（本套件不污染其它用例/战斗）
	const float SavedHealth = InvAttrs->GetHealth();
	const float SavedMaxHealth = InvAttrs->GetMaxHealth();
	auto CleanupDownedState = [InvActor, InvAttrs, InvASC, SavedHealth]()
	{
		if (InvASC->HasMatchingGameplayTag(TCTags::State::Dead))
		{
			InvASC->RemoveLooseGameplayTag(TCTags::State::Dead);
		}
		if (InvASC->HasMatchingGameplayTag(TCTags::State::Unconscious))
		{
			InvASC->RemoveLooseGameplayTag(TCTags::State::Unconscious);
		}
		InvAttrs->SetHealth(SavedHealth > 0.f ? SavedHealth : InvAttrs->GetMaxHealth());
	};

	FGameplayEffectContextHandle Ctx;

	// 1) 小队成员受到致命伤害 → 倒地濒死（而非立即阵亡 / 转尸体）
	{
		CleanupDownedState();
		InvAttrs->SetHealth(InvAttrs->GetMaxHealth());
		Check(InvActor->IsCombatAlive() && !InvActor->IsDowned(), TEXT("用例前置：主角应处于满血存活"));

		InvAttrs->ApplyDirectDamage(InvAttrs->GetMaxHealth() + 50.f, Ctx);
		Check(!InvActor->IsCombatAlive(), TEXT("致命伤害后主角仍判定为存活"));
		Check(InvActor->IsDowned(), TEXT("小队成员致命伤害后未进入倒地濒死"));
		Check(!InvASC->HasMatchingGameplayTag(TCTags::State::Dead), TEXT("倒地濒死被误设为阵亡(State.Dead)"));
		Check(InvAttrs->GetHealth() <= 0.f, TEXT("倒地濒死后生命未归零"));
	}

	// 2) 治疗救起：生命回到正值即解除濒死、恢复可行动
	{
		InvAttrs->ApplyDirectHealing(8.f);
		Check(InvActor->IsCombatAlive(), TEXT("治疗后主角未恢复存活"));
		Check(!InvActor->IsDowned(), TEXT("治疗后仍停留在倒地濒死"));
		Check(InvAttrs->GetHealth() > 0.f, TEXT("治疗后生命未转正"));
		Check(!InvASC->HasMatchingGameplayTag(TCTags::State::Unconscious), TEXT("治疗后未清除昏迷标签"));
	}

	// 3) 死亡豁免：每回合推进计数，有限次数内必收敛到 稳定 / 阵亡 / 自然20苏醒
	{
		CleanupDownedState();
		InvAttrs->SetHealth(InvAttrs->GetMaxHealth());
		InvAttrs->ApplyDirectDamage(InvAttrs->GetMaxHealth() + 50.f, Ctx);
		Check(InvActor->IsDowned(), TEXT("死亡豁免用例：未进入倒地"));

		bool bTerminal = false;
		int32 PrevProgress = InvActor->GetDeathSaveSuccesses() + InvActor->GetDeathSaveFailures();
		for (int32 Guard = 0; Guard < 20 && InvActor->IsDowned(); ++Guard)
		{
			const ETCDeathSaveResult Result = InvActor->RollDeathSave();
			const int32 Progress = InvActor->GetDeathSaveSuccesses() + InvActor->GetDeathSaveFailures();

			if (Result == ETCDeathSaveResult::Revived)
			{
				Check(InvActor->IsCombatAlive(), TEXT("自然 20 苏醒后未恢复存活"));
				bTerminal = true;
				break;
			}
			if (Result == ETCDeathSaveResult::Dead)
			{
				Check(InvASC->HasMatchingGameplayTag(TCTags::State::Dead), TEXT("死亡豁免失败 3 次后未阵亡"));
				bTerminal = true;
				break;
			}
			if (InvActor->IsDeathSaveStable())
			{
				Check(InvActor->IsDowned(), TEXT("稳定后不应恢复为可行动"));
				bTerminal = true;
				break;
			}

			Check(Progress > PrevProgress, TEXT("死亡豁免未推进计数（成功/失败均未增加）"));
			PrevProgress = Progress;
		}
		Check(bTerminal, TEXT("死亡豁免在 20 次内未收敛到任何终局"));
		Check(InvActor->GetDeathSaveSuccesses() <= 3, TEXT("死亡豁免成功计数越界"));
		Check(InvActor->GetDeathSaveFailures() <= 4, TEXT("死亡豁免失败计数越界（自然1最多 +2）"));
	}

	// 3.5) 补刀：AI 只会在倒地目标已两次豁免失败时调用；再次命中直接触发阵亡
	{
		CleanupDownedState();
		InvAttrs->SetHealth(InvAttrs->GetMaxHealth());
		InvAttrs->ApplyDirectDamage(InvAttrs->GetMaxHealth() + 50.f, Ctx);
		Check(InvActor->IsDowned(), TEXT("补刀用例：未进入倒地"));

		const ETCDeathSaveResult FirstBlow = InvActor->ApplyFinishingBlow(1);
		Check(FirstBlow == ETCDeathSaveResult::Failure, TEXT("首次补刀应只增加一次失败而非直接阵亡"));
		Check(InvActor->GetDeathSaveFailures() == 1, TEXT("首次补刀后的死亡豁免失败计数错误"));
		Check(!InvASC->HasMatchingGameplayTag(TCTags::State::Dead), TEXT("首次补刀误杀倒地单位"));

		const ETCDeathSaveResult FatalBlow = InvActor->ApplyFinishingBlow(2);
		Check(FatalBlow == ETCDeathSaveResult::Dead, TEXT("补刀达到 3 次失败后未阵亡"));
		Check(InvASC->HasMatchingGameplayTag(TCTags::State::Dead), TEXT("补刀阵亡未挂载 State.Dead"));
		Check(!InvActor->IsDowned(), TEXT("补刀阵亡后仍保留濒死状态"));
	}

	// 4) 存档还原：倒地濒死状态随存档往返（读档后仍是昏迷待救，而非满血清醒或尸体）
	{
		CleanupDownedState();
		InvAttrs->SetHealth(InvAttrs->GetMaxHealth());
		InvAttrs->ApplyDirectDamage(InvAttrs->GetMaxHealth() + 50.f, Ctx);
		Check(InvActor->IsDowned(), TEXT("存档用例：未进入倒地"));

		constexpr int32 TempSlot = 97;
		FString Error;
		const bool bSaved = SaveSys->SaveToSlot(TempSlot, Error);
		Check(bSaved, FString::Printf(TEXT("倒地状态存档失败：%s"), *Error));

		// 本地先救起，再从档里读回 → 应重新变回倒地濒死
		InvAttrs->ApplyDirectHealing(999.f);
		Check(!InvActor->IsDowned(), TEXT("本地治疗后仍倒地"));

		if (bSaved)
		{
			Check(SaveSys->LoadFromSlot(TempSlot, Error), FString::Printf(TEXT("倒地状态读档失败：%s"), *Error));
			Check(InvActor->IsDowned(), TEXT("读档后倒地濒死状态未还原"));
			Check(!InvASC->HasMatchingGameplayTag(TCTags::State::Dead), TEXT("读档把倒地错误还原成阵亡"));
			Check(InvAttrs->GetHealth() <= 0.f, TEXT("读档还原倒地后生命未为 0"));
		}

		IFileManager::Get().Delete(*UTCSaveSubsystem::MakeSlotPath(TempSlot), false, true, true);
		IFileManager::Get().Delete(*(UTCSaveSubsystem::MakeSlotPath(TempSlot) + TEXT(".bak")), false, true, true);
	}

	// 5) 敌方 AI 补刀的真实回合机门槛：相邻近战可处决、非相邻/远程/无主行动一律拒绝，
	//    成功补刀必须扣除主行动并把目标推进到第 3 次失败。使用真实遭遇与网格位置，
	//    避免只测 ApplyFinishingBlow 规则层而绕过 TryFinishDownedTarget 的服务端校验。
	{
		CleanupDownedState();
		InvAttrs->SetHealth(InvAttrs->GetMaxHealth());

		UTCTurnManagerSubsystem* TurnManager = World->GetSubsystem<UTCTurnManagerSubsystem>();
		UTCGridSubsystem* GridSub = World->GetSubsystem<UTCGridSubsystem>();
		const FTCEntityId GuardId = FTCEntityId::FromString(TEXT("NPC_DockGuard_01"));
		const FTCEntityId ClericId = FTCEntityId::FromString(TEXT("Party_Cleric"));
		ATCCharacterBase* GuardActor = Cast<ATCCharacterBase>(Registry->FindCharacter(GuardId));
		UTCAttributeSet* GuardAttrs = Registry->FindAttributeSet(GuardId);
		UTCAbilitySystemComponent* GuardASC = Registry->FindAbilitySystem(GuardId);
		ATCCharacterBase* ClericActor = Cast<ATCCharacterBase>(Registry->FindCharacter(ClericId));
		UTCAttributeSet* ClericAttrs = Registry->FindAttributeSet(ClericId);
		UTCAbilitySystemComponent* ClericASC = Registry->FindAbilitySystem(ClericId);

		Check(TurnManager && GridSub && GuardActor && GuardAttrs && GuardASC && ClericActor && ClericAttrs && ClericASC,
			TEXT("补刀服务端用例：回合机/网格/守卫或牧师实体缺失"));

		if (TurnManager && GridSub && GuardActor && GuardAttrs && GuardASC && ClericActor && ClericAttrs && ClericASC)
		{
			struct FCombatSnapshot
			{
				FTCEntityId Id;
				FTransform Transform;
				float Health = 0.f;
				float MaxHealth = 0.f;
				float ActionPoints = 0.f;
				float BonusActionPoints = 0.f;
				float ReactionPoints = 0.f;
				float MovementBudget = 0.f;
				bool bDead = false;
				bool bUnconscious = false;
				bool bRanged = false;
			};

			TArray<FCombatSnapshot> Snapshots;
			for (const FTCEntityId& Id : Registry->GetAllEntityIds())
			{
				AActor* Actor = Registry->FindCharacter(Id);
				UTCAttributeSet* Attrs = Registry->FindAttributeSet(Id);
				UTCAbilitySystemComponent* ASC = Registry->FindAbilitySystem(Id);
				if (!Actor || !Attrs || !ASC)
				{
					continue;
				}

				FCombatSnapshot Snapshot;
				Snapshot.Id = Id;
				Snapshot.Transform = Actor->GetTransform();
				Snapshot.Health = Attrs->GetHealth();
				Snapshot.MaxHealth = Attrs->GetMaxHealth();
				Snapshot.ActionPoints = Attrs->GetActionPoints();
				Snapshot.BonusActionPoints = Attrs->GetBonusActionPoints();
				Snapshot.ReactionPoints = Attrs->GetReactionPoints();
				Snapshot.MovementBudget = Attrs->GetMovementBudgetUnits();
				Snapshot.bDead = ASC->HasMatchingGameplayTag(TCTags::State::Dead);
				Snapshot.bUnconscious = ASC->HasMatchingGameplayTag(TCTags::State::Unconscious);
				Snapshot.bRanged = ASC->HasMatchingGameplayTag(TCTags::Combat::Ranged);
				Snapshots.Add(Snapshot);
			}

			auto RestoreCombatSnapshot = [&Snapshots, Registry]()
			{
				for (const FCombatSnapshot& Snapshot : Snapshots)
				{
					AActor* Actor = Registry->FindCharacter(Snapshot.Id);
					UTCAttributeSet* Attrs = Registry->FindAttributeSet(Snapshot.Id);
					UTCAbilitySystemComponent* ASC = Registry->FindAbilitySystem(Snapshot.Id);
					if (!Actor || !Attrs || !ASC)
					{
						continue;
					}

					Attrs->SetMaxHealth(Snapshot.MaxHealth);
					Attrs->SetHealth(Snapshot.Health);
					Attrs->SetActionPoints(Snapshot.ActionPoints);
					Attrs->SetBonusActionPoints(Snapshot.BonusActionPoints);
					Attrs->SetReactionPoints(Snapshot.ReactionPoints);
					Attrs->SetMovementBudgetUnits(Snapshot.MovementBudget);
					ASC->RemoveLooseGameplayTag(TCTags::State::Dead);
					ASC->RemoveLooseGameplayTag(TCTags::State::Unconscious);
					if (Snapshot.bRanged)
					{
						ASC->AddLooseGameplayTag(TCTags::Combat::Ranged);
					}
					else
					{
						ASC->RemoveLooseGameplayTag(TCTags::Combat::Ranged);
					}
					if (Snapshot.bDead)
					{
						ASC->AddLooseGameplayTag(TCTags::State::Dead);
					}
					else if (Snapshot.bUnconscious)
					{
						ASC->AddLooseGameplayTag(TCTags::State::Unconscious);
					}
					Actor->SetActorTransform(Snapshot.Transform, false, nullptr, ETeleportType::TeleportPhysics);
				}
			};

			// 守卫生效前清理可能由前置套件留下的死亡/昏迷标签；快照会在结束时恢复原状。
			GuardASC->RemoveLooseGameplayTag(TCTags::State::Dead);
			GuardASC->RemoveLooseGameplayTag(TCTags::State::Unconscious);
			ClericASC->RemoveLooseGameplayTag(TCTags::State::Dead);
			ClericASC->RemoveLooseGameplayTag(TCTags::State::Unconscious);
			GuardAttrs->SetHealth(GuardAttrs->GetMaxHealth());
			ClericAttrs->SetHealth(ClericAttrs->GetMaxHealth());

			if (TurnManager->IsInCombat())
			{
				TurnManager->AbortCombat();
			}

			const bool bEncounterStarted = TurnManager->StartEncounter(FName(TEXT("Enc_VS_DockGate")), InvId, false);
			Check(bEncounterStarted && TurnManager->IsInCombat(), TEXT("补刀服务端用例：遭遇战未成功启动"));
			Check(TurnManager->IsEntityInCombat(GuardId), TEXT("补刀服务端用例：守卫队长未进入战斗"));

			if (bEncounterStarted && TurnManager->IsInCombat())
			{
				// 轮到守卫队长：保持同步执行，AI 的定时器不会在本套件内抢先动作。
				int32 TurnSafety = 16;
				while (TurnManager->IsInCombat() && TurnManager->GetActiveEntityId() != GuardId && TurnSafety-- > 0)
				{
					TurnManager->ForceEndActiveTurn();
				}
				Check(TurnManager->GetActiveEntityId() == GuardId, TEXT("补刀服务端用例：未能推进到守卫队长回合"));
			}

			auto GetHalfHeight = [](const AActor* Actor) -> float
			{
				if (const ACharacter* Character = Cast<ACharacter>(Actor))
				{
					if (const UCapsuleComponent* Capsule = Character->GetCapsuleComponent())
					{
						return Capsule->GetUnscaledCapsuleHalfHeight();
					}
				}
				return 96.f;
			};
			auto GetFoot = [&GetHalfHeight](const AActor* Actor) -> FVector
			{
				return Actor ? Actor->GetActorLocation() - FVector(0.f, 0.f, GetHalfHeight(Actor)) : FVector::ZeroVector;
			};
			auto PlaceAtCell = [&GridSub, &GetHalfHeight](AActor* Actor, const FTCCellCoord& Cell)
			{
				if (Actor && Cell.IsValid())
				{
					Actor->SetActorLocation(
						GridSub->CellToWorld(Cell) + FVector(0.f, 0.f, GetHalfHeight(Actor)),
						false, nullptr, ETeleportType::TeleportPhysics);
				}
			};

			if (TurnManager->IsInCombat() && TurnManager->GetActiveEntityId() == GuardId)
			{
				FGameplayEffectContextHandle TargetCtx;
				ClericAttrs->SetHealth(ClericAttrs->GetMaxHealth());
				ClericAttrs->ApplyDirectDamage(ClericAttrs->GetMaxHealth() + 50.f, TargetCtx);
				Check(ClericActor->IsDowned(), TEXT("补刀服务端用例：牧师未进入倒地濒死"));
				ClericActor->ApplyFinishingBlow(1);
				ClericActor->ApplyFinishingBlow(1);
				Check(ClericActor->GetDeathSaveFailures() == 2 && !ClericASC->HasMatchingGameplayTag(TCTags::State::Dead),
					TEXT("补刀服务端用例：目标未稳定停在 2 次失败"));

				FTCCellCoord TargetCell = GridSub->WorldToCell(GetFoot(ClericActor));
				if (!TargetCell.IsValid())
				{
					TargetCell = GridSub->FindNearestWalkableCell(GetFoot(ClericActor), 3);
					PlaceAtCell(ClericActor, TargetCell);
				}
				Check(TargetCell.IsValid(), TEXT("补刀服务端用例：找不到倒地目标的网格格"));

				FTCCellCoord AdjacentCell = FTCCellCoord::Invalid();
				FTCCellCoord DistantCell = FTCCellCoord::Invalid();
				if (TargetCell.IsValid())
				{
					const FVector TargetCenter = GridSub->CellToWorld(TargetCell);
					TArray<FTCGridNeighbor> Neighbors;
					GridSub->GetNeighbors(TargetCell, Neighbors);
					for (const FTCGridNeighbor& Neighbor : Neighbors)
					{
						const FTCGridCellData* Cell = GridSub->GetCell(Neighbor.Coord);
						if (Cell && Cell->bWalkable
							&& GridSub->QueryVisionAndCover(Cell->Center, TargetCenter).bHasLineOfSight)
						{
							AdjacentCell = Neighbor.Coord;
							break;
						}
					}

					for (const TPair<FTCCellCoord, FTCGridCellData>& Pair : GridSub->GetAllCells())
					{
						const FTCGridCellData& Cell = Pair.Value;
						if (!Cell.bWalkable || Pair.Key.Layer != TargetCell.Layer)
						{
							continue;
						}
						const int32 Cheb = FMath::Max(FMath::Abs(Pair.Key.X - TargetCell.X), FMath::Abs(Pair.Key.Y - TargetCell.Y));
						if (Cheb < 2 || !GridSub->QueryVisionAndCover(Cell.Center, TargetCenter).bHasLineOfSight)
						{
							continue;
						}
						DistantCell = Pair.Key;
						break;
					}
				}
				Check(AdjacentCell.IsValid(), TEXT("补刀服务端用例：找不到有视线的相邻格"));
				Check(DistantCell.IsValid(), TEXT("补刀服务端用例：找不到有视线的非相邻格"));

				if (AdjacentCell.IsValid() && DistantCell.IsValid())
				{
					// 远程 AI 不得隔空处决：临时挂 Ranged 标签，拒绝且不扣主行动。
					const bool bGuardWasRanged = GuardASC->HasMatchingGameplayTag(TCTags::Combat::Ranged);
					GuardASC->AddLooseGameplayTag(TCTags::Combat::Ranged);
					PlaceAtCell(GuardActor, AdjacentCell);
					GuardAttrs->SetActionPoints(1.f);
					Check(!TurnManager->TryFinishDownedTarget(GuardId, ClericId), TEXT("远程单位对相邻倒地目标补刀未被拒绝"));
					Check(GuardAttrs->GetActionPoints() >= 1.f, TEXT("远程补刀被拒后仍消耗了主行动"));
					Check(ClericActor->GetDeathSaveFailures() == 2, TEXT("远程补刀被拒后目标失败计数被改变"));
					GuardASC->RemoveLooseGameplayTag(TCTags::Combat::Ranged);

					// 距离门槛：有视线但 Chebyshev > 1 必须拒绝。
					PlaceAtCell(GuardActor, DistantCell);
					GuardAttrs->SetActionPoints(1.f);
					Check(!TurnManager->TryFinishDownedTarget(GuardId, ClericId), TEXT("非相邻单位对倒地目标补刀未被拒绝"));
					Check(GuardAttrs->GetActionPoints() >= 1.f, TEXT("非相邻补刀被拒后仍消耗了主行动"));
					Check(ClericActor->GetDeathSaveFailures() == 2, TEXT("非相邻补刀被拒后目标失败计数被改变"));

					// 资源门槛：0 主行动必须拒绝。
					PlaceAtCell(GuardActor, AdjacentCell);
					GuardAttrs->SetActionPoints(0.f);
					Check(!TurnManager->TryFinishDownedTarget(GuardId, ClericId), TEXT("无主行动时仍可补刀"));
					Check(ClericActor->GetDeathSaveFailures() == 2, TEXT("无主行动补刀被拒后目标失败计数被改变"));

					// 正向：相邻近战 + 1 主行动 → 处决，失败计数 2→3，主行动清零。
					GuardAttrs->SetActionPoints(1.f);
					const bool bFinished = TurnManager->TryFinishDownedTarget(GuardId, ClericId);
					Check(bFinished, TEXT("相邻近战补刀未被受理"));
					Check(GuardAttrs->GetActionPoints() < 1.f, TEXT("补刀成功后未消耗主行动"));
					Check(ClericActor->GetDeathSaveFailures() == 3, TEXT("补刀成功后失败计数未达到 3"));
					Check(ClericASC->HasMatchingGameplayTag(TCTags::State::Dead), TEXT("补刀成功后目标未阵亡"));
					Check(!ClericActor->IsDowned(), TEXT("补刀成功后目标仍保留倒地濒死"));

					if (bGuardWasRanged)
					{
						GuardASC->AddLooseGameplayTag(TCTags::Combat::Ranged);
					}
				}
			}

			if (TurnManager->IsInCombat())
			{
				TurnManager->AbortCombat();
			}
			RestoreCombatSnapshot();
		}
	}

	CleanupDownedState();

	if (Failures.Num() == 0)
	{
		OutDetails = TEXT("致命伤害→倒地非阵亡 / 治疗救起解除濒死 / 死亡豁免计数推进并在有限次收敛 / 补刀失败累积与阵亡 / 补刀服务端门槛（远程、距离、行动点、处决） / 倒地状态存档往返还原 全部通过");
		return true;
	}

	OutDetails = FString::Join(Failures, TEXT("; "));
	return false;
}
