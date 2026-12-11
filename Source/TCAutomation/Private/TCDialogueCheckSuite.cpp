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
		// 1. 连续推进到主选项：剧本会依次插入 Insight / Perception 两条人格化内心旁白。
		bool bReachedChoices = false;
		bool bSawActiveMindVoice = false;
		for (int32 Step = 0; Step < 8; ++Step)
		{
			DialogueManager->ContinueDialogue(Investigator);
			const FTCDialogueClientView StepView = DialogueManager->GetClientView();
			if (StepView.MindVoices.ContainsByPredicate([](const FTCDialogueVoiceVM& Voice)
				{
					return Voice.bActive;
				}))
			{
				bSawActiveMindVoice = true;
			}
			if (StepView.Choices.ContainsByPredicate([](const FTCDialogueChoiceVM& Choice)
				{
					return !Choice.bIsImplicitContinue;
				}))
			{
				bReachedChoices = true;
				break;
			}
		}
		Check(bReachedChoices, TEXT("推进至选项节点失败"));
		Check(bSawActiveMindVoice, TEXT("心智内阁未在内心旁白出现时高亮当前声线"));

		const FTCDialogueClientView MenuView = DialogueManager->GetClientView();
		Check(MenuView.MindVoices.Num() == 18, FString::Printf(TEXT("心智内阁应包含 18 项技能声线，实际 %d"), MenuView.MindVoices.Num()));
		Check(MenuView.MindVoices.Num() >= 2
			&& MenuView.MindVoices[0].PassiveScore >= MenuView.MindVoices.Last().PassiveScore,
			TEXT("心智内阁未按被动值降序排列"));
		const FTCDialogueVoiceVM* InsightVoice = MenuView.MindVoices.FindByPredicate([](const FTCDialogueVoiceVM& Voice)
			{
				return Voice.SkillTag == FName(TEXT("Skill.Insight"));
			});
		const FTCDialogueVoiceVM* PerceptionVoice = MenuView.MindVoices.FindByPredicate([](const FTCDialogueVoiceVM& Voice)
			{
				return Voice.SkillTag == FName(TEXT("Skill.Perception"));
			});
		Check(InsightVoice && InsightVoice->VoiceName == TEXT("读心") && InsightVoice->PassiveScore >= 11,
			TEXT("心智内阁缺少「读心」或被动值错误"));
		Check(PerceptionVoice && PerceptionVoice->VoiceName == TEXT("余光") && PerceptionVoice->PassiveScore >= 12,
			TEXT("心智内阁缺少「余光」或被动值错误"));
		const int32 PassiveCount = MenuView.History.FilterByPredicate([](const FTCDialogueLine& Line)
			{
				return Line.bIsPassive;
			}).Num();
		Check(PassiveCount >= 4, FString::Printf(TEXT("应出现至少 4 条人格化内心旁白，实际 %d"), PassiveCount));

		const FTCDialogueLine* InsightLine = MenuView.History.FindByPredicate([](const FTCDialogueLine& Line)
			{
				return Line.bIsPassive && Line.SkillTag == FName(TEXT("Skill.Insight"));
			});
		Check(InsightLine && InsightLine->VoiceName == TEXT("读心") && InsightLine->PassiveDC == 11,
			TEXT("Insight 旁白未携带「读心」人格与 DC 11 元数据"));
		const FTCDialogueLine* PerceptionLine = MenuView.History.FindByPredicate([](const FTCDialogueLine& Line)
			{
				return Line.bIsPassive && Line.SkillTag == FName(TEXT("Skill.Perception"));
			});
		Check(PerceptionLine && PerceptionLine->VoiceName == TEXT("余光") && PerceptionLine->PassiveScore >= 12,
			TEXT("Perception 旁白未携带「余光」人格或被动值"));
		const FTCDialogueLine* InvestigationLine = MenuView.History.FindByPredicate([](const FTCDialogueLine& Line)
			{
				return Line.bIsPassive && Line.SkillTag == FName(TEXT("Skill.Investigation"));
			});
		Check(InvestigationLine && InvestigationLine->VoiceName == TEXT("细节癖") && InvestigationLine->PassiveDC == 13,
			TEXT("Investigation 旁白未携带「细节癖」人格与 DC 13 元数据"));
		const FTCDialogueLine* PersuasionLine = MenuView.History.FindByPredicate([](const FTCDialogueLine& Line)
			{
				return Line.bIsPassive && Line.SkillTag == FName(TEXT("Skill.Persuasion"));
			});
		Check(PersuasionLine && PersuasionLine->VoiceName == TEXT("分寸") && PersuasionLine->PassiveDC == 13,
			TEXT("Persuasion 旁白未携带「分寸」人格与 DC 13 元数据"));

		// 2. 主选项应把检定声线人格一并送到 UI。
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
			Check(MenuView.Choices[0].VoiceName == TEXT("分寸"), TEXT("游说选项未标注「分寸」人格"));
			Check(MenuView.Choices[1].VoiceName == TEXT("压迫感"), TEXT("威吓选项未标注「压迫感」人格"));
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
		OutDetails = TEXT("SUDS 导入、4 条技能人格旁白、白检定锁态/线索解锁、越权拦截全通过");
		return true;
	}

	OutDetails = FString::Join(Failures, TEXT("; "));
	return false;
}
