// Copyright TheChiBaCity. All Rights Reserved.

#include "TCCombatHeightLOSOASuite.h"
#include "TCInterfaces.h"
#include "TCServiceRegistry.h"
#include "TCSceneSetupSubsystem.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCCombatMovementComponent.h"
#include "TCAttributeSet.h"
#include "TCAbilitySystemComponent.h"
#include "TCStatusEffects.h"
#include "TCInteractableActor.h"
#include "TCDoorActor.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCLog.h"
#include "Engine/World.h"

bool UTCCombatHeightLOSOASuite::RunSuite(UWorld* World, FString& OutDetails)
{
	if (!World)
	{
		OutDetails = TEXT("无 World 上下文");
		return false;
	}

	ITCGridQueryService* Grid = TCGetGridQueryService(World);
	UTCSceneSetupSubsystem* SceneSetup = World->GetSubsystem<UTCSceneSetupSubsystem>();
	UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>();
	UTCCharacterRegistrySubsystem* CharRegistry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	if (!Grid || !SceneSetup || !Ledger || !CharRegistry)
	{
		OutDetails = TEXT("网格/场景/账本/角色注册子系统缺失");
		return false;
	}

	TArray<FString> Failures;
	auto Check = [&Failures](bool bCondition, const FString& Label)
	{
		if (!bCondition)
		{
			Failures.Add(Label);
		}
	};

	// 1. 高地 +2 判定（高台 Z=200 vs 地面 Z=0）
	const FTCVisionResult HighToLow = Grid->QueryVisionAndCover(FVector(1050.f, 0.f, 200.f), FVector(0.f, 0.f, 0.f));
	Check(HighToLow.bHighGroundBonus, TEXT("Z=200 高台对地面未触发高地加成"));

	// 2. 全掩体砖墙（Cover_Full_Wall_00 在 X=-750, Y=0, H=240）必须阻断 LOS
	const FTCVisionResult WallBlocked = Grid->QueryVisionAndCover(FVector(-950.f, 0.f, 0.f), FVector(-550.f, 0.f, 0.f));
	Check(!WallBlocked.bHasLineOfSight && WallBlocked.Cover == ETCCoverLevel::Total,
		TEXT("240cm 全掩体砖墙未阻断 LOS"));

	// 3. 主线铁门禁撬 & 钥匙开锁；侧门允许撬锁
	ATCDoorActor* MainGate = Cast<ATCDoorActor>(SceneSetup->FindEntity(FTCEntityId::FromString(TEXT("Gate_Dock_01"))));
	ATCDoorActor* SideDoor = Cast<ATCDoorActor>(SceneSetup->FindEntity(FTCEntityId::FromString(TEXT("Door_Side_01"))));
	const FTCEntityId Investigator = FTCEntityId::FromString(TEXT("Party_Investigator"));

	Check(MainGate != nullptr && SideDoor != nullptr, TEXT("关卡门实体缺失"));
	if (MainGate && SideDoor)
	{
		Check(!MainGate->Server_ExecuteAffordance(Investigator, FName(TEXT("Lockpick"))),
			TEXT("主线防逃课铁门允许了撬锁"));

		AActor* InvestigatorActor = CharRegistry->FindCharacter(Investigator);
		const FTransform SavedInvestigatorTransform = InvestigatorActor ? InvestigatorActor->GetTransform() : FTransform::Identity;

		Ledger->AddItemToContainer(FName(TEXT("Player_Inventory")), FName(TEXT("Key_DockGate")), 1);

		// 服务端距离校验：交互者还站在出生点（远离铁门）时，持有钥匙也必须被拒绝——不能隔空开门
		Check(!MainGate->Server_ExecuteAffordance(Investigator, FName(TEXT("Open"))),
			TEXT("距离校验失效：隔着半张地图也能打开 Gate_Dock_01"));

		// 走到门边（真实流程由控制器的接近移动完成）后再开门
		if (InvestigatorActor)
		{
			InvestigatorActor->SetActorLocation(MainGate->GetActorLocation() + FVector(-150.f, 0.f, 0.f),
				false, nullptr, ETeleportType::TeleportPhysics);
		}
		Check(MainGate->Server_ExecuteAffordance(Investigator, FName(TEXT("Open"))),
			TEXT("贴近后持有 Key_DockGate 无法打开 Gate_Dock_01"));
		Check(!MainGate->bIsLocked && MainGate->IsOpen(), TEXT("Gate_Dock_01 解锁状态未更新"));
		// 还原门锁态以便其他流程干净
		MainGate->ResetDoorState(true, false);
		if (InvestigatorActor)
		{
			InvestigatorActor->SetActorTransform(SavedInvestigatorTransform, false, nullptr, ETeleportType::TeleportPhysics);
		}
	}

	// 4. 借机攻击反应窗口断点：到达威胁格后必须挂起，调用 ResumeAfterReactionWindow 后恢复
	if (AActor* PartyActor = CharRegistry->FindCharacter(Investigator))
	{
		if (UTCCombatMovementComponent* MoveComp = PartyActor->FindComponentByClass<UTCCombatMovementComponent>())
		{
			const FTCCellCoord C0(0, 0, 0), C1(1, 0, 0), C2(2, 0, 0);
			MoveComp->StartPathMove({ C0, C1, C2 }, { C1 },
				{ PartyActor->GetActorLocation(), PartyActor->GetActorLocation() + FVector(150.f, 0.f, 0.f), PartyActor->GetActorLocation() + FVector(300.f, 0.f, 0.f) },
				300.f);
			// 推进两帧模拟到达第一个路径点触发断点（StartPathMove 起始 WaypointIndex=0，AdvanceWaypoint 切到 1 即 C1）
			MoveComp->TickComponent(0.01f, LEVELTICK_All, nullptr);
			Check(MoveComp->IsAwaitingReaction(), TEXT("借机攻击离开威胁格未挂起移动断点"));
			MoveComp->ResumeAfterReactionWindow();
			Check(!MoveComp->IsAwaitingReaction(), TEXT("ResumeAfterReactionWindow 未恢复移动"));
			MoveComp->StopMovement();

			// 4b. 回归盲区（2026-12-05 实机反馈）：只走一格时同样必须挂起。
			// 旧实现把"到达威胁格"的判定放在 `WaypointIndex >= Waypoints.Num()` 之后，
			// 单格移动会在判定前就 FinishPath，表现为"当着敌人的面跑开也不会被借机"。
			const FTCCellCoord D0(0, 0, 0), D1(1, 0, 0);
			// 单格移动：路径 2 格 → 路点只有 1 个（路点 = 路径去掉起点）。
			// 路点坐标取角色当前位置，让首帧即判定"已到达"，从而触发 AdvanceWaypoint（与 3 格用例同法）。
			MoveComp->StartPathMove({ D0, D1 }, { D1 },
				{ PartyActor->GetActorLocation() },
				300.f);
			MoveComp->TickComponent(0.01f, LEVELTICK_All, nullptr);
			Check(MoveComp->IsAwaitingReaction(), TEXT("单格移动离开威胁格未挂起借机断点"));

			MoveComp->ResumeAfterReactionWindow();
			Check(!MoveComp->IsAwaitingReaction() && !MoveComp->IsMoving(),
				TEXT("单格移动在反应窗口后未正常结束（Resume 不得二次前进路径索引）"));
			MoveComp->StopMovement();
		}
	}

	// 5. 专注受损打断检查：挂 Infinite GE 并标记 bIsConcentration，高伤害低 CON 触发豁免失败移除
	if (UTCAbilitySystemComponent* ClericASC = CharRegistry->FindAbilitySystem(FTCEntityId::FromString(TEXT("Party_Cleric"))))
	{
		if (UTCAttributeSet* ClericAttrs = CharRegistry->FindAttributeSet(FTCEntityId::FromString(TEXT("Party_Cleric"))))
		{
			const float OldCon = ClericAttrs->GetConstitution();
			const float OldMaxHp = ClericAttrs->GetMaxHealth();
			const float OldHp = ClericAttrs->GetHealth();
			ClericAttrs->SetConstitution(2.f); // -4 CON 调整值
			ClericAttrs->SetMaxHealth(100.f);
			ClericAttrs->SetHealth(80.f);

			const FGameplayEffectContextHandle Ctx = ClericASC->MakeEffectContext();
			const FActiveGameplayEffectHandle Handle = ClericASC->ApplyGameplayEffectToSelf(
				UTCGE_Status_Poisoned::StaticClass()->GetDefaultObject<UGameplayEffect>(), 1.f, Ctx);

			FTCTurnEffectSpec Spec;
			Spec.StatusId = FName(TEXT("Test_Concentration"));
			Spec.TargetId = FTCEntityId::FromString(TEXT("Party_Cleric"));
			Spec.SourceId = Spec.TargetId;
			Spec.RemainingRounds = 5;
			Spec.bIsConcentration = true;
			ClericASC->RegisterTurnEffect(Spec, Handle);

			ClericAttrs->ApplyDirectDamage(40.f, Ctx); // DC = 20, roll + (-4) <= 16 < 20 -> 必失败打断
			Check(ClericASC->GetActiveTurnEffectCount() == 0, TEXT("专注 CON 豁免失败后未移除关联 Infinite GE"));

			ClericAttrs->SetConstitution(OldCon);
			ClericAttrs->SetMaxHealth(OldMaxHp);
			ClericAttrs->SetHealth(OldHp);
		}
	}

	if (Failures.Num() == 0)
	{
		OutDetails = TEXT("高地+2 / 全墙阻断LOS / 主线门禁防撬与钥匙开门 / 借机断点（含单格移动）/ 专注CON打断全部通过");
		return true;
	}

	OutDetails = FString::Join(Failures, TEXT("; "));
	return false;
}
