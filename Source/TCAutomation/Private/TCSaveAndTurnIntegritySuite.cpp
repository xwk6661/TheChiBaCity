// Copyright TheChiBaCity. All Rights Reserved.

#include "TCSaveAndTurnIntegritySuite.h"
#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCCharacterBase.h"
#include "TCDialogueManagerSubsystem.h"
#include "TCDoorActor.h"
#include "TCExitZone.h"
#include "TCInteractableActor.h"
#include "TCPlayerController.h"
#include "TCQuestSubsystem.h"
#include "TCSceneSetupSubsystem.h"
#include "TCSaveSubsystem.h"
#include "TCTurnManagerSubsystem.h"
#include "TCUIManagerSubsystem.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCGameplayTags.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"

namespace
{
	/** 清掉某个手动存档位的主档与备份，避免污染玩家的真实存档目录 */
	void DeleteSlotFiles(int32 SlotIndex)
	{
		IFileManager::Get().Delete(*UTCSaveSubsystem::MakeSlotPath(SlotIndex), false, true, true);
		IFileManager::Get().Delete(*(UTCSaveSubsystem::MakeSlotPath(SlotIndex) + TEXT(".bak")), false, true, true);
	}

	void DeleteAutoSlotFiles()
	{
		for (int32 Index = 1; Index <= 3; ++Index)
		{
			IFileManager::Get().Delete(*UTCSaveSubsystem::MakeAutoSlotPath(Index), false, true, true);
			IFileManager::Get().Delete(*(UTCSaveSubsystem::MakeAutoSlotPath(Index) + TEXT(".bak")), false, true, true);
		}
	}
}

bool UTCSaveAndTurnIntegritySuite::RunSuite(UWorld* World, FString& OutDetails)
{
	if (!World)
	{
		OutDetails = TEXT("无 World 上下文");
		return false;
	}

	UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>();
	UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>();
	UTCTurnManagerSubsystem* TurnManager = World->GetSubsystem<UTCTurnManagerSubsystem>();
	UTCSceneSetupSubsystem* SceneSetup = World->GetSubsystem<UTCSceneSetupSubsystem>();
	UTCDialogueManagerSubsystem* DialogueManager = World->GetSubsystem<UTCDialogueManagerSubsystem>();
	UTCSaveSubsystem* SaveSys = World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UTCSaveSubsystem>() : nullptr;
	if (!Registry || !Ledger || !TurnManager || !SceneSetup || !DialogueManager || !SaveSys)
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

	ATCCharacterBase* InvestigatorActor = Cast<ATCCharacterBase>(Registry->FindCharacter(InvId));
	ATCCharacterBase* ClericActor = Cast<ATCCharacterBase>(Registry->FindCharacter(ClericId));
	ATCCharacterBase* GuardActor = Cast<ATCCharacterBase>(Registry->FindCharacter(GuardId));
	ATCCharacterBase* Guard2Actor = Cast<ATCCharacterBase>(Registry->FindCharacter(Guard2Id));
	UTCAttributeSet* ClericAttrs = Registry->FindAttributeSet(ClericId);
	UTCAttributeSet* Guard2Attrs = Registry->FindAttributeSet(Guard2Id);

	Check(InvestigatorActor && ClericActor && GuardActor && Guard2Actor && ClericAttrs && Guard2Attrs,
		TEXT("小队 / 守卫角色或属性集缺失"));
	if (Failures.Num() > 0)
	{
		OutDetails = FString::Join(Failures, TEXT("; "));
		return false;
	}

	const FTCEntityId InvEntity = InvestigatorActor->GetEntityId();
	// 其余套件占用 98 / 99 号槽，这里错开，避免互相删文件
	constexpr int32 TempSlot = 96;
	constexpr int32 BaselineSlot = 95;
	FString Error;

	// 0. 基线：把完整原始状态存到独立槽位，涉及死亡 / 账本回滚的用例结束后读回，世界恢复原状
	auto RestoreBaseline = [&]()
	{
		FString RestoreError;
		if (!SaveSys->LoadFromSlot(BaselineSlot, RestoreError))
		{
			Failures.Add(FString::Printf(TEXT("读回基线失败：%s"), *RestoreError));
		}
	};
	{
		ClericAttrs->SetHealth(ClericAttrs->GetMaxHealth());
		ClericActor->GetTCAbilitySystem()->RemoveLooseGameplayTag(TCTags::State::Dead);
		Check(SaveSys->SaveToSlot(BaselineSlot, Error), FString::Printf(TEXT("基线存档失败：%s"), *Error));
	}

	// 1. 死亡 → 读档：死亡是标签状态，必须随存档走
	{
		Check(SaveSys->SaveToSlot(TempSlot, Error), FString::Printf(TEXT("阵亡前存档失败：%s"), *Error));

		// 牧师阵亡
		ClericAttrs->SetHealth(0.f);
		ClericActor->HandleDeath();
		Check(!ClericActor->IsCombatAlive(), TEXT("HandleDeath 后仍判定为存活"));

		// 读回死亡之前的档：必须复活并恢复移动
		Check(SaveSys->LoadFromSlot(TempSlot, Error), FString::Printf(TEXT("死亡后读档失败：%s"), *Error));
		Check(ClericActor->IsCombatAlive(), TEXT("读回阵亡前的存档后，角色仍是尸体"));
		if (UCharacterMovementComponent* Movement = ClericActor->GetCharacterMovement())
		{
			Check(Movement->MovementMode == MOVE_Walking, TEXT("读档复活后移动未恢复"));
		}

		// 反向：死亡状态本身也要入档——读回后不能变成 0 HP 的"活人"
		ClericAttrs->SetHealth(0.f);
		ClericActor->HandleDeath();
		Check(SaveSys->SaveToSlot(TempSlot, Error), FString::Printf(TEXT("死亡状态存档失败：%s"), *Error));
		ClericActor->GetTCAbilitySystem()->RemoveLooseGameplayTag(TCTags::State::Dead);
		ClericAttrs->SetHealth(ClericAttrs->GetMaxHealth());
		Check(ClericActor->IsCombatAlive(), TEXT("测试前置错误：手动复活未生效"));
		Check(SaveSys->LoadFromSlot(TempSlot, Error), FString::Printf(TEXT("死亡存档读回失败：%s"), *Error));
		Check(!ClericActor->IsCombatAlive(), TEXT("死亡存档读回后角色以活人身份出现"));

		DeleteSlotFiles(TempSlot);
		RestoreBaseline();
	}

	// 2. 主档损坏（文件存在且非空）时回退 .bak；内容被改动则按防篡改口径拒绝
	{
		const FString PrimaryPath = UTCSaveSubsystem::MakeSlotPath(TempSlot);
		const int64 SeedBefore = SaveSys->GetSaveSeed();

		Check(SaveSys->SaveToSlot(TempSlot, Error), FString::Printf(TEXT("首次存档失败：%s"), *Error));
		Check(SaveSys->SaveToSlot(TempSlot, Error), FString::Printf(TEXT("二次存档（生成 .bak）失败：%s"), *Error));

		// 2a. 截断的 JSON：非空但无法解析
		FFileHelper::SaveStringToFile(TEXT("{ \"Header\": { \"SaveVersion\": 1, \"Chec"), *PrimaryPath,
			FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		SaveSys->SetSaveSeed(111);
		Check(SaveSys->LoadFromSlot(TempSlot, Error), FString::Printf(TEXT("主档损坏时未回退 .bak：%s"), *Error));
		Check(SaveSys->GetSaveSeed() == SeedBefore, TEXT("回退 .bak 后存档种子未恢复"));

		// 恢复有效的主档与备份（截断文件先被挪到 .bak，再被下一次存档覆盖）
		Check(SaveSys->SaveToSlot(TempSlot, Error) && SaveSys->SaveToSlot(TempSlot, Error),
			FString::Printf(TEXT("恢复有效主档失败：%s"), *Error));

		// 2b. 结构完好的存档、仅校验和被改（等价于内容被改动后未重算）：
		//     必须拒绝，且不回退备份、不回灌任何状态
		FString TamperedPayload;
		FFileHelper::LoadFileToString(TamperedPayload, *PrimaryPath);
		const int32 ChecksumKeyIndex = TamperedPayload.Find(TEXT("\"Checksum\""));
		const int32 ChecksumValueIndex = ChecksumKeyIndex == INDEX_NONE ? INDEX_NONE
			: TamperedPayload.Find(TEXT("\""), ESearchCase::CaseSensitive, ESearchDir::FromStart, ChecksumKeyIndex + 10);
		const bool bTampered = ChecksumValueIndex != INDEX_NONE && ChecksumValueIndex + 1 < TamperedPayload.Len();
		if (bTampered)
		{
			TamperedPayload[ChecksumValueIndex + 1] = TamperedPayload[ChecksumValueIndex + 1] == TEXT('0') ? TEXT('1') : TEXT('0');
			FFileHelper::SaveStringToFile(TamperedPayload, *PrimaryPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		}
		SaveSys->SetSaveSeed(SeedBefore + 7);
		Check(bTampered && !SaveSys->LoadFromSlot(TempSlot, Error), TEXT("校验和不符的存档没有被拒绝"));
		Check(SaveSys->GetSaveSeed() == SeedBefore + 7, TEXT("存档被拒绝后仍回灌了状态（或回退了备份）"));

		SaveSys->SetSaveSeed(SeedBefore);
		DeleteSlotFiles(TempSlot);
		RestoreBaseline();
	}

	// 3. 对话进度随存档恢复：重新开始同一段对话时回到保存时的节点
	{
		const FString ScriptPath = TEXT("/Game/Dialogue/D_VS_GateGuard.D_VS_GateGuard");
		const FName DialogueId(TEXT("D_VS_GateGuard"));

		Check(DialogueManager->StartDialogueByPath(ScriptPath, DialogueId, GuardId, InvId), TEXT("对话启动失败"));
		DialogueManager->ContinueDialogue(InvId);
		DialogueManager->ContinueDialogue(InvId); // 推进到主选项菜单

		const FTCDialogueClientView SavedView = DialogueManager->GetClientView();
		const FString SavedLine = SavedView.LineText.ToString();
		const int32 SavedChoiceCount = SavedView.Choices.Num();
		Check(SavedChoiceCount > 0, TEXT("未推进到带选项的对话节点，无法验证进度恢复"));

		Check(SaveSys->SaveToSlot(TempSlot, Error), FString::Printf(TEXT("对话中存档失败：%s"), *Error));
		DialogueManager->EndDialogue();

		Check(SaveSys->LoadFromSlot(TempSlot, Error), FString::Printf(TEXT("对话存档读回失败：%s"), *Error));
		Check(!DialogueManager->IsDialogueActive(), TEXT("读档后对话不应自动重新打开"));

		const bool bRestarted = DialogueManager->StartDialogueByPath(ScriptPath, DialogueId, GuardId, InvId);
		const FTCDialogueClientView RestoredView = DialogueManager->GetClientView();
		Check(bRestarted && RestoredView.LineText.ToString() == SavedLine && RestoredView.Choices.Num() == SavedChoiceCount,
			TEXT("重新开始对话后没有回到存档时的节点"));
		DialogueManager->EndDialogue();
		DeleteSlotFiles(TempSlot);
	}

	// 4. 交互距离校验 / 撬锁需要盗贼工具 / 放行后无需钥匙可开铁门
	{
		const FTransform SavedInvestigatorTransform = InvestigatorActor->GetTransform();
		const float InvestigatorZ = InvestigatorActor->GetActorLocation().Z;

		// 4a. 隔空交谈 / 扒窃必须被服务端拒绝；贴身后交谈可用（证明被拒的原因确实是距离，而不是别的分支）
		const FVector GuardLocation = GuardActor->GetActorLocation();
		InvestigatorActor->SetActorLocation(GuardLocation + FVector(2000.f, 0.f, 0.f),
			false, nullptr, ETeleportType::TeleportPhysics);
		Check(!GuardActor->Server_ExecuteAffordance(InvEntity, FName(TEXT("Talk"))), TEXT("隔空交谈未被拒绝"));
		Check(!GuardActor->Server_ExecuteAffordance(InvEntity, FName(TEXT("Pickpocket"))), TEXT("隔空扒窃未被拒绝"));

		if (GuardActor->IsCombatAlive())
		{
			InvestigatorActor->SetActorLocation(GuardLocation + FVector(-150.f, 0.f, 0.f),
				false, nullptr, ETeleportType::TeleportPhysics);
			Check(GuardActor->Server_ExecuteAffordance(InvEntity, FName(TEXT("Talk"))), TEXT("贴身后仍无法与守卫交谈"));
			DialogueManager->EndDialogue();
		}

		// 4b. 撬锁必须有盗贼工具
		ATCDoorActor* SideDoor = Cast<ATCDoorActor>(SceneSetup->FindEntity(FTCEntityId::FromString(TEXT("Door_Side_01"))));
		Check(SideDoor != nullptr, TEXT("关卡缺少侧门 Door_Side_01"));
		if (SideDoor)
		{
			const bool bSideDoorWasLocked = SideDoor->bIsLocked;
			const bool bSideDoorWasOpen = SideDoor->IsOpen();
			SideDoor->ResetDoorState(true, false);

			const FVector SideDoorLocation = SideDoor->GetActorLocation();
			InvestigatorActor->SetActorLocation(FVector(SideDoorLocation.X + 120.f, SideDoorLocation.Y, InvestigatorZ),
				false, nullptr, ETeleportType::TeleportPhysics);

			const int32 ToolCount = Ledger->GetItemCount(FName(TEXT("Player_Inventory")), FName(TEXT("Tool_ThievesTools")));
			Ledger->ConsumeItem(FName(TEXT("Player_Inventory")), FName(TEXT("Tool_ThievesTools")), FMath::Max(1, ToolCount));

			bool bFoundLockpick = false;
			bool bLockpickEnabled = true;
			for (const FTCAffordanceOption& Option : SideDoor->GetAffordanceOptions(InvEntity))
			{
				if (Option.VerbId == FName(TEXT("Lockpick")))
				{
					bFoundLockpick = true;
					bLockpickEnabled = Option.bEnabled;
				}
			}
			Check(bFoundLockpick && !bLockpickEnabled, TEXT("没有盗贼工具时撬锁选项仍可用"));
			Check(!SideDoor->Server_ExecuteAffordance(InvEntity, FName(TEXT("Lockpick"))), TEXT("没有盗贼工具仍执行了撬锁"));

			Ledger->AddItemToContainer(FName(TEXT("Player_Inventory")), FName(TEXT("Tool_ThievesTools")), FMath::Max(0, ToolCount));
			SideDoor->ResetDoorState(bSideDoorWasLocked, bSideDoorWasOpen);
		}

		// 4c. 守卫放行（DockGate_Passed）后无需钥匙可开铁门；未放行且无钥匙则拒绝
		ATCDoorActor* MainGate = Cast<ATCDoorActor>(SceneSetup->FindEntity(FTCEntityId::FromString(TEXT("Gate_Dock_01"))));
		Check(MainGate != nullptr, TEXT("关卡缺少铁门 Gate_Dock_01"));
		if (MainGate)
		{
			const FName KeyId(TEXT("Key_DockGate"));
			const FName PartyInventory(TEXT("Player_Inventory"));
			const int32 KeyCount = Ledger->GetItemCount(PartyInventory, KeyId);
			if (KeyCount > 0)
			{
				Ledger->ConsumeItem(PartyInventory, KeyId, KeyCount);
			}

			const FVector GateLocation = MainGate->GetActorLocation();
			InvestigatorActor->SetActorLocation(FVector(GateLocation.X - 150.f, GateLocation.Y, InvestigatorZ),
				false, nullptr, ETeleportType::TeleportPhysics);

			MainGate->ResetDoorState(true, false);
			Ledger->SetFact(FName(TEXT("DockGate_Open")), 0);
			Ledger->SetFact(FName(TEXT("DockGate_Passed")), 0);
			Check(!MainGate->Server_ExecuteAffordance(InvEntity, FName(TEXT("Open"))),
				TEXT("既没有钥匙也没有放行，却能打开铁门"));

			Ledger->SetFact(FName(TEXT("DockGate_Passed")), 1);
			bool bAuthorizedOpen = false;
			for (const FTCAffordanceOption& Option : MainGate->GetAffordanceOptions(InvEntity))
			{
				if (Option.VerbId == FName(TEXT("Open")) && Option.bEnabled)
				{
					bAuthorizedOpen = true;
				}
			}
			Check(bAuthorizedOpen, TEXT("守卫放行后铁门没有出现可用的开启选项"));
			Check(MainGate->Server_ExecuteAffordance(InvEntity, FName(TEXT("Open"))),
				TEXT("守卫放行后仍无法开启铁门（社交路线不闭环）"));
			Check(Ledger->GetFact(FName(TEXT("DockGate_Open"))) > 0 && !MainGate->bIsLocked && MainGate->IsOpen(),
				TEXT("放行开门后门状态 / DockGate_Open 事实未更新"));

			// 还原：门锁态、事实、钥匙
			MainGate->ResetDoorState(true, false);
			Ledger->SetFact(FName(TEXT("DockGate_Open")), 0);
			Ledger->SetFact(FName(TEXT("DockGate_Passed")), 0);
			if (KeyCount > 0)
			{
				Ledger->AddItemToContainer(PartyInventory, KeyId, KeyCount);
			}
		}

		InvestigatorActor->SetActorTransform(SavedInvestigatorTransform, false, nullptr, ETeleportType::TeleportPhysics);
	}

	// 5. 出口触发区：铁门未开不能通关；开启后进入即结算且只结算一次
	{
		ATCExitZone* ExitZone = Cast<ATCExitZone>(SceneSetup->FindEntity(FTCEntityId::FromString(TEXT("Exit_DockGate"))));
		Check(ExitZone != nullptr, TEXT("关卡缺少出口触发区 Exit_DockGate（需要重烘关卡）"));
		if (ExitZone)
		{
			int32 CompletedEvents = 0;
			const FDelegateHandle EventHandle = Ledger->OnWorldEventEmitted.AddLambda(
				[&CompletedEvents](const FTCWorldEvent& Event)
				{
					if (Event.EventTag == TCTags::WorldEvent::LevelCompleted)
					{
						++CompletedEvents;
					}
				});

			const FName CompletionFact(ExitZone->GetCompletionFactName());
			Ledger->SetFact(FName(TEXT("DockGate_Open")), 0);
			Ledger->SetFact(CompletionFact, 0);

			ExitZone->EvaluateCompletion(InvEntity);
			Check(!ExitZone->HasCompleted() && CompletedEvents == 0, TEXT("铁门未开却能通关"));

			Ledger->SetFact(FName(TEXT("DockGate_Open")), 1);
			ExitZone->EvaluateCompletion(InvEntity);
			Check(ExitZone->HasCompleted() && CompletedEvents == 1 && Ledger->GetFact(CompletionFact) > 0,
				TEXT("铁门开启后进入出口未结算通关"));

			ExitZone->EvaluateCompletion(InvEntity);
			Check(CompletedEvents == 1, TEXT("通关事件被重复触发"));

			Ledger->OnWorldEventEmitted.Remove(EventHandle);
			Ledger->SetFact(FName(TEXT("DockGate_Open")), 0);
			Ledger->SetFact(CompletionFact, 0);
			DeleteAutoSlotFiles();
		}
	}

	// 6. 阵亡单位让出回合：先攻条目即时同步，连续推进不会停在尸体上
	{
		const float Guard2OldHp = Guard2Attrs->GetHealth();

		TurnManager->StartEncounter(FName(TEXT("Enc_VS_DockGate")), InvEntity, false);
		Check(TurnManager->IsInCombat(), TEXT("遭遇未成功启动"));

		if (TurnManager->IsInCombat())
		{
			// 击杀高台弩手（此时不一定是它的回合）
			Guard2Attrs->SetHealth(0.f);
			Guard2Actor->HandleDeath();

			bool bFoundEntry = false;
			bool bEntryAlive = true;
			for (const FTCInitiativeEntry& Entry : TurnManager->GetInitiativeOrder())
			{
				if (Entry.EntityId == Guard2Id)
				{
					bFoundEntry = true;
					bEntryAlive = Entry.bAlive;
				}
			}
			Check(bFoundEntry && !bEntryAlive, TEXT("单位阵亡后先攻条目没有同步 bAlive"));

			// 连续强制结束回合一整圈以上：任何时刻当前行动者都必须是存活单位
			for (int32 Step = 0; Step < 8 && TurnManager->IsInCombat(); ++Step)
			{
				const ATCCharacterBase* ActiveActor = Cast<ATCCharacterBase>(Registry->FindCharacter(TurnManager->GetActiveEntityId()));
				Check(ActiveActor && ActiveActor->IsCombatAlive(), TEXT("回合停在了阵亡单位身上（战斗卡死）"));
				TurnManager->ForceEndActiveTurn();
			}

			TurnManager->EndCombat();

			// 还原弩手
			Guard2Actor->GetTCAbilitySystem()->RemoveLooseGameplayTag(TCTags::State::Dead);
			Guard2Attrs->SetHealth(Guard2OldHp);
		}
	}

	// 7. 暂停菜单存档位：列表 / 空位直接写 / 已有存档需二次确认 / 删除需二次确认；
	//    检查点自动存档只在探索态、小队满员、冷却期外才写
	{
		ATCPlayerController* PlayerController = Cast<ATCPlayerController>(World->GetFirstPlayerController());
		UTCUIManagerSubsystem* UIManager = nullptr;
		if (PlayerController)
		{
			if (ULocalPlayer* LocalPlayer = PlayerController->GetLocalPlayer())
			{
				UIManager = LocalPlayer->GetSubsystem<UTCUIManagerSubsystem>();
			}
		}
		Check(PlayerController && UIManager, TEXT("缺少玩家控制器或 UI 管理器"));

		if (PlayerController && UIManager)
		{
			// 用手动位 2（下标 1）做实验，先清空
			UTCSaveSubsystem::DeleteManualSlot(1);
			UIManager->CancelSaveSlotConfirm();

			const TArray<FTCSaveSlotVM> Slots = UIManager->BuildSaveSlotViews();
			Check(Slots.Num() == UTCSaveSubsystem::ManualSlotCount + UTCSaveSubsystem::AutoSlotCount,
				FString::Printf(TEXT("存档位列表应含 3 手动 + 3 自动，实际 %d"), Slots.Num()));

			int32 SaveRequests = 0;
			int32 LoadRequests = 0;
			int32 DeleteRequests = 0;
			const FDelegateHandle SaveHandle = UIManager->OnSaveSlotRequested.AddLambda([&SaveRequests](int32) { ++SaveRequests; });
			const FDelegateHandle LoadHandle = UIManager->OnLoadSlotRequested.AddLambda([&LoadRequests](int32) { ++LoadRequests; });
			const FDelegateHandle DeleteHandle = UIManager->OnDeleteSlotRequested.AddLambda([&DeleteRequests](int32) { ++DeleteRequests; });

			auto GetSlotFlags = [UIManager](int32 SlotIndex, bool& bOutExists, bool& bOutConfirmSave, bool& bOutConfirmDelete)
			{
				for (const FTCSaveSlotVM& Slot : UIManager->BuildSaveSlotViews())
				{
					if (!Slot.bIsAuto && Slot.SlotIndex == SlotIndex)
					{
						bOutExists = Slot.bExists;
						bOutConfirmSave = Slot.bConfirmSave;
						bOutConfirmDelete = Slot.bConfirmDelete;
					}
				}
			};

			bool bExists = true;
			bool bConfirmSave = false;
			bool bConfirmDelete = false;
			GetSlotFlags(1, bExists, bConfirmSave, bConfirmDelete);
			Check(!bExists, TEXT("已清空的存档位仍显示有存档"));

			// 空位：点一次就发起
			UIManager->RequestLoadSlot(1);
			Check(LoadRequests == 0, TEXT("空存档位也发起了读档"));
			UIManager->RequestSaveToSlot(1);
			Check(SaveRequests == 1, TEXT("空存档位第一次点击没有发起存档"));
			PlayerController->Server_SaveToSlot(1); // Standalone：服务端 RPC 同步落盘
			Check(UTCSaveSubsystem::GetManualSlotInfo(1).bExists, TEXT("存档落盘后摘要仍显示为空"));
			GetSlotFlags(1, bExists, bConfirmSave, bConfirmDelete);
			Check(bExists, TEXT("存档落盘后列表仍显示为空位"));

			// 已有存档：第一次点只进入确认态，第二次才发起覆盖
			UIManager->RequestSaveToSlot(1);
			Check(SaveRequests == 1, TEXT("已有存档的位第一次点击就发起了覆盖"));
			GetSlotFlags(1, bExists, bConfirmSave, bConfirmDelete);
			Check(bConfirmSave && !bConfirmDelete, TEXT("已有存档的位没有进入覆盖确认态"));
			UIManager->RequestSaveToSlot(1);
			Check(SaveRequests == 2, TEXT("二次确认后没有发起覆盖"));
			GetSlotFlags(1, bExists, bConfirmSave, bConfirmDelete);
			Check(!bConfirmSave, TEXT("发起覆盖后确认态没有清除"));

			// 删除：同样两段式；切到另一类确认态会取消前一个
			UIManager->RequestDeleteSlot(1);
			Check(DeleteRequests == 0, TEXT("删除第一次点击就发起了"));
			GetSlotFlags(1, bExists, bConfirmSave, bConfirmDelete);
			Check(bConfirmDelete && !bConfirmSave, TEXT("删除没有进入确认态"));
			UIManager->RequestSaveToSlot(1);
			GetSlotFlags(1, bExists, bConfirmSave, bConfirmDelete);
			Check(bConfirmSave && !bConfirmDelete, TEXT("切换到覆盖确认时删除确认态没有取消"));
			UIManager->CancelSaveSlotConfirm();
			UIManager->RequestDeleteSlot(1);
			UIManager->RequestDeleteSlot(1);
			Check(DeleteRequests == 1, TEXT("二次确认后没有发起删除"));
			PlayerController->Server_DeleteSlot(1);
			Check(!UTCSaveSubsystem::GetManualSlotInfo(1).bExists, TEXT("删除后存档位仍显示存在"));

			UIManager->OnSaveSlotRequested.Remove(SaveHandle);
			UIManager->OnLoadSlotRequested.Remove(LoadHandle);
			UIManager->OnDeleteSlotRequested.Remove(DeleteHandle);

			// ---- 检查点自动存档 ----
			DeleteAutoSlotFiles();
			auto AnyAutoSlotExists = []() -> int32
			{
				for (int32 AutoIndex = 1; AutoIndex <= UTCSaveSubsystem::AutoSlotCount; ++AutoIndex)
				{
					if (UTCSaveSubsystem::GetAutoSlotInfo(AutoIndex).bExists)
					{
						return AutoIndex;
					}
				}
				return 0;
			};

			// 战斗中不写（先清冷却，确保"没写"的原因确实是战斗，而不是上一次自动存档的冷却）
			TurnManager->StartEncounter(FName(TEXT("Enc_VS_DockGate")), InvEntity, false);
			if (TurnManager->IsInCombat())
			{
				SaveSys->ResetAutoSaveCooldown();
				PlayerController->PerformCheckpointAutoSave(TEXT("回归：战斗中"));
				Check(AnyAutoSlotExists() == 0, TEXT("战斗中写出了检查点自动存档"));
				TurnManager->EndCombat();
			}

			// 小队有成员阵亡时不写
			ClericAttrs->SetHealth(0.f);
			ClericActor->HandleDeath();
			SaveSys->ResetAutoSaveCooldown();
			PlayerController->PerformCheckpointAutoSave(TEXT("回归：小队减员"));
			Check(AnyAutoSlotExists() == 0, TEXT("小队减员时写出了检查点自动存档"));
			RestoreBaseline();

			// 探索态 + 小队满员：写出并可读回
			SaveSys->ResetAutoSaveCooldown();
			PlayerController->PerformCheckpointAutoSave(TEXT("回归：检查点"));
			const int32 WrittenAutoSlot = AnyAutoSlotExists();
			Check(WrittenAutoSlot > 0, TEXT("探索态检查点没有写出自动存档"));
			if (WrittenAutoSlot > 0)
			{
				Check(SaveSys->LoadFromAutoSlot(WrittenAutoSlot, Error), FString::Printf(TEXT("自动存档读回失败：%s"), *Error));
				Check(SaveSys->GetLastLoadedSlot() == -WrittenAutoSlot, TEXT("自动位读入后 LastLoadedSlot 编码不对"));
			}

			// 冷却期内不重复写
			DeleteAutoSlotFiles();
			PlayerController->PerformCheckpointAutoSave(TEXT("回归：冷却期"));
			Check(AnyAutoSlotExists() == 0, TEXT("冷却期内又写出了一次自动存档"));
			DeleteAutoSlotFiles();
			RestoreBaseline();
		}
	}

	// 8. 任务阶段机：按账本事实推进并广播 QuestAdvanced、对账幂等、日志取自任务子系统、阶段入档
	{
		UTCQuestSubsystem* Quests = World->GetSubsystem<UTCQuestSubsystem>();
		Check(Quests != nullptr, TEXT("缺少任务子系统"));
		if (Quests)
		{
			const FName MainQuestId = UTCQuestSubsystem::GetMainQuestId();
			const FName SideQuestId(TEXT("Q_VS_NightLedger"));
			const FName GateOpenFact(TEXT("DockGate_Open"));
			const FName ClearedFact(TEXT("VS_DockGate_Cleared"));
			const FName ClueFact(TEXT("Clue_DockLedger"));

			// 两条任务拨回起点（不依赖此前用例留下的进度）
			// 注意：AdvanceStage 会发出 QuestAdvanced 世界事件，事件处理会立即按账本事实对账。
			// 因此必须先把使阶段成立的账本事实清零，再把阶段拨回起点；否则刚拨回的阶段会被
			// 仍然为真的事实立刻再推进（UE 5.9 下读档/事件时序会稳定触发该问题）。
			Ledger->SetFact(GateOpenFact, 0);
			Ledger->SetFact(ClearedFact, 0);
			Ledger->SetFact(ClueFact, 0);
			Quests->AdvanceStage(MainQuestId, FName(TEXT("BreakThrough")));
			Quests->AdvanceStage(SideQuestId, FName(TEXT("FindClue")));
			Quests->ReconcileWithLedger();
			Check(Quests->GetCurrentStage(MainQuestId) == FName(TEXT("BreakThrough")) && !Quests->IsQuestCompleted(MainQuestId),
				TEXT("主线起点阶段不对"));

			// 事实成立 → 对账推进一格，并广播一次 QuestAdvanced
			int32 QuestEvents = 0;
			int32 LastQuestRewardXP = 0;
			FName LastCompletedStage = NAME_None;
			const FDelegateHandle QuestEventHandle = Ledger->OnWorldEventEmitted.AddLambda(
				[&QuestEvents, &LastQuestRewardXP, &LastCompletedStage](const FTCWorldEvent& Event)
				{
					if (Event.EventTag == TCTags::WorldEvent::QuestAdvanced)
					{
						++QuestEvents;
						LastQuestRewardXP = Event.PayloadInt;
						LastCompletedStage = Event.PayloadDetail;
					}
				});
			Ledger->SetFact(GateOpenFact, 1);
			const int32 AdvancedCount = Quests->ReconcileWithLedger();
			Check(AdvancedCount == 1 && QuestEvents == 1, FString::Printf(TEXT("铁门开启后主线应推进 1 个阶段，实际 %d / 事件 %d"), AdvancedCount, QuestEvents));
			Check(LastQuestRewardXP == 150 && LastCompletedStage == FName(TEXT("BreakThrough")),
				FString::Printf(TEXT("QuestAdvanced 的完成阶段奖励不对：%d / %s"),
					LastQuestRewardXP, *LastCompletedStage.ToString()));
			Check(Quests->GetCurrentStage(MainQuestId) == FName(TEXT("LeaveDock")) && !Quests->IsQuestCompleted(MainQuestId),
				TEXT("铁门开启后主线没有走到 LeaveDock"));
			Check(Quests->ReconcileWithLedger() == 0, TEXT("重复对账又推进了阶段（对账不幂等）"));

			// 日志视图取自任务子系统：主线在前，描述是当前阶段文案
			TArray<FTCQuestState> QuestStates;
			Quests->GetQuestStates(QuestStates);
			Check(QuestStates.Num() == 2 && QuestStates[0].QuestId == MainQuestId && QuestStates[0].bIsMainQuest
				&& QuestStates[0].StageId == FName(TEXT("LeaveDock")), TEXT("任务快照顺序 / 阶段不对"));

			UTCUIManagerSubsystem* JournalUI = nullptr;
			if (APlayerController* JournalPC = World->GetFirstPlayerController())
			{
				if (ULocalPlayer* JournalLocalPlayer = JournalPC->GetLocalPlayer())
				{
					JournalUI = JournalLocalPlayer->GetSubsystem<UTCUIManagerSubsystem>();
				}
			}
			if (JournalUI)
			{
				const FTCJournalPanelView Journal = JournalUI->BuildJournalView();
				Check(Journal.Quests.Num() == 2 && Journal.Quests[0].Title.Contains(TEXT("主线"))
					&& !Journal.Quests[0].bCompleted && Journal.Quests[1].Title.Contains(TEXT("支线")),
					TEXT("任务日志没有从任务子系统取到任务条目"));
			}

			// 走到终点：通关事实 → Done（已完成）；支线独立推进
			Ledger->SetFact(ClearedFact, 1);
			Ledger->SetFact(ClueFact, 1);
			Quests->ReconcileWithLedger();
			Check(Quests->GetCurrentStage(MainQuestId) == FName(TEXT("Done")) && Quests->IsQuestCompleted(MainQuestId),
				TEXT("通关后主线没有走到终点阶段"));
			Check(Quests->GetCurrentStage(SideQuestId) == FName(TEXT("Obtained")) && Quests->IsQuestCompleted(SideQuestId),
				TEXT("取得线索后支线没有走到终点阶段"));

			Ledger->OnWorldEventEmitted.Remove(QuestEventHandle);

			// 阶段入档：读回后保持
			Check(SaveSys->SaveToSlot(TempSlot, Error), FString::Printf(TEXT("任务进度存档失败：%s"), *Error));
			Quests->AdvanceStage(MainQuestId, FName(TEXT("BreakThrough")));
			Check(SaveSys->LoadFromSlot(TempSlot, Error), FString::Printf(TEXT("任务进度读回失败：%s"), *Error));
			Check(Quests->GetCurrentStage(MainQuestId) == FName(TEXT("Done")) && Quests->GetCurrentStage(SideQuestId) == FName(TEXT("Obtained")),
				TEXT("读档后任务阶段没有恢复"));

			DeleteSlotFiles(TempSlot);
			RestoreBaseline();
		}
	}

	DeleteSlotFiles(BaselineSlot);

	if (Failures.Num() == 0)
	{
		OutDetails = TEXT("死亡读档复活/保持 / 主档损坏回退 .bak / 防篡改拒绝 / 对话进度恢复 / 交互距离 / 撬锁需工具 / 放行开门 / 出口结算一次 / 阵亡让出回合 / 存档位菜单与检查点自动存档 / 任务阶段机全部通过");
		return true;
	}

	OutDetails = FString::Join(Failures, TEXT("; "));
	return false;
}
