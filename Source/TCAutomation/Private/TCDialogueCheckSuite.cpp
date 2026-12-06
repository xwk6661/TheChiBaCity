// Copyright TheChiBaCity. All Rights Reserved.

#include "TCDialogueCheckSuite.h"
#include "TCDialogueManagerSubsystem.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCTurnManagerSubsystem.h"
#include "TCCoreTypes.h"
#include "Engine/World.h"

bool UTCDialogueCheckSuite::RunSuite(UWorld* World, FString& OutDetails)
{
	if (!World)
	{
		OutDetails = TEXT("无 World 上下文");
		return false;
	}

	UTCDialogueManagerSubsystem* DialogueManager = World->GetSubsystem<UTCDialogueManagerSubsystem>();
	UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>();
	UTCTurnManagerSubsystem* TurnManager = World->GetSubsystem<UTCTurnManagerSubsystem>();
	if (!DialogueManager || !Ledger || !TurnManager)
	{
		OutDetails = TEXT("对话/世界账本/回合子系统缺失");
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

	const FTCEntityId Investigator = FTCEntityId::FromString(TEXT("Party_Investigator"));
	const FTCEntityId Cleric = FTCEntityId::FromString(TEXT("Party_Cleric"));
	const FTCEntityId Guard = FTCEntityId::FromString(TEXT("NPC_DockGuard_01"));

	const bool bStarted = DialogueManager->StartDialogueByPath(
		TEXT("/Game/Dialogue/D_VS_GateGuard.D_VS_GateGuard"),
		FName(TEXT("D_VS_GateGuard")),
		Guard,
		Investigator);
	Check(bStarted, TEXT("D_VS_GateGuard 资产未导入或启动失败"));

	if (bStarted)
	{
		// 1. 守卫开场白 -> 推进至被动内心旁白（Investigator Insight 被动 14 >= 11）
		Check(DialogueManager->ContinueDialogue(Investigator), TEXT("推进至被动内心旁白失败"));
		const FTCDialogueClientView PassiveView = DialogueManager->GetClientView();
		const bool bHasPassiveHistory = PassiveView.History.Num() > 0 && PassiveView.History.Last().bIsPassive;
		Check(bHasPassiveHistory, TEXT("被动内心旁白未触发或未标记 bIsPassive"));

		// 2. 推进至 :MainChoices 主选项菜单
		Check(DialogueManager->ContinueDialogue(Investigator), TEXT("推进至选项节点失败"));
		const FTCDialogueClientView MenuView = DialogueManager->GetClientView();
		// 对话优先改造后多了"顺手牵羊"（对话内扒窃），主选项由 3 变 4；
		// 前 3 项语义不变（白检定 / 红检定 / 后退），第 4 项是动作而非检定。
		Check(MenuView.Choices.Num() == 4, FString::Printf(TEXT("主选项数量应为 4，实际 %d"), MenuView.Choices.Num()));
		if (MenuView.Choices.Num() >= 4)
		{
			Check(!MenuView.Choices[3].bIsSkillCheck, TEXT("第 4 项（顺手牵羊）不应被标记为检定选项"));
		}
		if (MenuView.Choices.Num() >= 2)
		{
			Check(MenuView.Choices[0].bIsSkillCheck && !MenuView.Choices[0].bIsRedCheck, TEXT("选项 0 应为白色检定"));
			Check(MenuView.Choices[1].bIsSkillCheck && MenuView.Choices[1].bIsRedCheck, TEXT("选项 1 应为红色检定"));
		}

		// 3. 反向：非决策者（Cleric）试图选择必须被拒
		Check(!DialogueManager->SelectChoice(2, Cleric), TEXT("越权对话选择未被拦截"));

		// 4. 模拟白色检定失败记账 -> 刷新后选项 0 必须显式置灰锁定且不能被选择
		Ledger->RecordDialogueCheckAttempt(FName(TEXT("Persuade_DockGate")), Investigator, 99, false, false);
		DialogueManager->ToggleAssist(FName(TEXT("Help")), Investigator);
		DialogueManager->ToggleAssist(FName(TEXT("Help")), Investigator); // 关回无辅助，触发 RebuildView
		const FTCDialogueClientView LockedView = DialogueManager->GetClientView();
		Check(LockedView.Choices.Num() > 0 && LockedView.Choices[0].bIsLocked, TEXT("白色检定失败后未置灰锁定"));
		Check(!DialogueManager->SelectChoice(0, Investigator), TEXT("锁定的白色检定仍允许点击"));

		// 5. 正向：获得线索 Fact(Clue_DockLedger=1) 后白色检定必须解锁
		Ledger->SetFact(FName(TEXT("Clue_DockLedger")), 1);
		DialogueManager->ToggleAssist(FName(TEXT("Guidance")), Investigator); // 开启 Guidance 顺便刷新视图
		const FTCDialogueClientView UnlockedView = DialogueManager->GetClientView();
		Check(UnlockedView.Choices.Num() > 0 && !UnlockedView.Choices[0].bIsLocked, TEXT("获得 Clue_DockLedger 后白色检定未解锁"));

		// 6. 退出对话并重置状态，避免污染后续回归
		DialogueManager->SelectChoice(2, Investigator);
		DialogueManager->EndDialogue();
	}

	if (TurnManager->IsInCombat())
	{
		TurnManager->EndCombat();
	}
	Ledger->SetFact(FName(TEXT("Clue_DockLedger")), 0);

	if (Failures.Num() == 0)
	{
		OutDetails = TEXT("SUDS 导入、被动内心旁白、白检定锁态/线索解锁、越权拦截全通过");
		return true;
	}

	OutDetails = FString::Join(Failures, TEXT("; "));
	return false;
}
