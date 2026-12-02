// Copyright TheChiBaCity. All Rights Reserved.

#include "TCRuleMathSuite.h"
#include "TCDnDRuleLibrary.h"
#include "TCDeterministicRandom.h"
#include "TCLog.h"

bool UTCRuleMathSuite::RunSuite(UWorld* World, FString& OutDetails)
{
	(void)World;

	TArray<FString> Failures;

	auto Check = [&Failures](bool bCondition, const FString& Label)
	{
		if (!bCondition)
		{
			Failures.Add(Label);
		}
	};

	Check(UTCDnDRuleLibrary::GetAbilityModifier(10) == 0, TEXT("mod(10) 应为 0"));
	Check(UTCDnDRuleLibrary::GetAbilityModifier(8) == -1, TEXT("mod(8) 应为 -1"));
	Check(UTCDnDRuleLibrary::GetAbilityModifier(20) == 5, TEXT("mod(20) 应为 5"));
	Check(UTCDnDRuleLibrary::GetProficiencyBonus(1) == 2, TEXT("prof(1) 应为 2"));
	Check(UTCDnDRuleLibrary::GetProficiencyBonus(5) == 3, TEXT("prof(5) 应为 3"));
	Check(UTCDnDRuleLibrary::GetProficiencyBonus(9) == 4, TEXT("prof(9) 应为 4"));
	Check(UTCDnDRuleLibrary::GetPassiveScore(3, false, false) == 13, TEXT("被动分数 10+3"));
	Check(UTCDnDRuleLibrary::GetPassiveScore(3, true, false) == 18, TEXT("被动分数 +5 优势"));
	Check(UTCDnDRuleLibrary::CombineAdvantage(true, true) == ETCAdvantageMode::Normal, TEXT("优势劣势必须抵消"));
	Check(UTCDnDRuleLibrary::GetCoverACBonus(ETCCoverLevel::Half) == 2, TEXT("半掩体 +2"));
	Check(UTCDnDRuleLibrary::GetCoverACBonus(ETCCoverLevel::ThreeQuarters) == 5, TEXT("四分之三掩体 +5"));

	// 确定性：同种子必得同骰面
	const int64 Seed = FTCDeterministicRandom::MakeSeed(12345, FGuid(1, 2, 3, 4), FName(TEXT("UnitTest")));
	const int32 RollA = FTCDeterministicRandom::RollDie(20, Seed);
	const int32 RollB = FTCDeterministicRandom::RollDie(20, Seed);
	Check(RollA == RollB, TEXT("同种子骰面必须一致"));
	Check(RollA >= 1 && RollA <= 20, TEXT("骰面越界"));

	// 反向：红色检定失败必须 bSuccess=false（除非自然 20）
	FTCRollRequest Request;
	Request.DC = 30;
	Request.BaseAdvMode = ETCAdvantageMode::Normal;
	const FTCRollResult Result = UTCDnDRuleLibrary::RollCheck(Request, 0, Seed, TArray<FTCModifierBreakdown>());
	Check(Result.bSuccess == Result.bCritSuccess, TEXT("DC 30 且非自然 20 不应成功"));
	Check(Result.FinalTotal == Result.ChosenDie, TEXT("无加值时总值应等于骰面"));

	if (Failures.Num() == 0)
	{
		OutDetails = FString::Printf(TEXT("规则数学 14 项断言通过（骰面 %d）"), RollA);
		return true;
	}

	OutDetails = FString::Join(Failures, TEXT("; "));
	return false;
}
