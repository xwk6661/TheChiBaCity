// Copyright TheChiBaCity. All Rights Reserved.

#include "TCAntiSaveScumSuite.h"
#include "TCSaveSubsystem.h"
#include "TCInterfaces.h"
#include "TCServiceRegistry.h"
#include "TCGameplayTags.h"
#include "TCLog.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"

bool UTCAntiSaveScumSuite::RunSuite(UWorld* World, FString& OutDetails)
{
	if (!World)
	{
		OutDetails = TEXT("无 World 上下文");
		return false;
	}

	UGameInstance* GameInstance = World->GetGameInstance();
	UTCSaveSubsystem* SaveSubsystem = GameInstance ? GameInstance->GetSubsystem<UTCSaveSubsystem>() : nullptr;
	ITCRuleQueryService* Rules = TCGetRuleQueryService(World);
	if (!SaveSubsystem || !Rules)
	{
		OutDetails = TEXT("存档或规则查询服务缺失");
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

	constexpr int32 TestSlot = 98;
	const int64 LargeSeed = 20261202999999999LL; // 超出 double 精确整数范围，验证 int64 字符串存取
	SaveSubsystem->SetSaveSeed(LargeSeed);

	const FTCEntityId Investigator = FTCEntityId::FromString(TEXT("Party_Investigator"));

	FTCRollRequest BaseRequest;
	BaseRequest.RollerId = Investigator;
	BaseRequest.CheckOrSkillTag = TCTags::Skill::Persuasion;
	BaseRequest.DC = 12;
	BaseRequest.BaseAdvMode = ETCAdvantageMode::Normal;
	BaseRequest.ContextSeedKey = FName(TEXT("AntiSL:Persuade"));

	const FTCRollResult RollBeforeSave = Rules->ExecuteDeterministicRoll(BaseRequest);

	// 保存两次以确保 .bak 存在
	FString Err1, Err2;
	Check(SaveSubsystem->SaveToSlot(TestSlot, Err1), FString::Printf(TEXT("首次存档失败：%s"), *Err1));
	Check(SaveSubsystem->SaveToSlot(TestSlot, Err2), FString::Printf(TEXT("二次存档生成 .bak 失败：%s"), *Err2));

	// 破坏内存种子与主档文件（置空），验证 LoadFromSlot 自动回退 .bak 并精确恢复 int64 种子
	SaveSubsystem->SetSaveSeed(111);
	const FString PrimaryPath = UTCSaveSubsystem::MakeSlotPath(TestSlot);
	FFileHelper::SaveStringToFile(TEXT(""), *PrimaryPath);

	FString LoadErr;
	Check(SaveSubsystem->LoadFromSlot(TestSlot, LoadErr), FString::Printf(TEXT(".bak 自动回退读档失败：%s"), *LoadErr));
	Check(SaveSubsystem->GetSaveSeed() == LargeSeed, TEXT("大整数 int64 SaveSeed 精度丢失"));

	const FTCRollResult RollAfterLoad = Rules->ExecuteDeterministicRoll(BaseRequest);
	Check(RollBeforeSave.RawDie1 == RollAfterLoad.RawDie1 && RollBeforeSave.ChosenDie == RollAfterLoad.ChosenDie,
		TEXT("读档后相同节点骰面变化（防 S/L 失败）"));

	// 切换 Advantage 不应污染第一颗主骰 RawDie1
	FTCRollRequest AdvRequest = BaseRequest;
	AdvRequest.BaseAdvMode = ETCAdvantageMode::Advantage;
	const FTCRollResult AdvRoll = Rules->ExecuteDeterministicRoll(AdvRequest);
	Check(AdvRoll.RawDie1 == RollBeforeSave.RawDie1, TEXT("优势模式污染了原始主骰 RawDie1"));

	IFileManager::Get().Delete(*PrimaryPath, false, true, true);
	IFileManager::Get().Delete(*(PrimaryPath + TEXT(".bak")), false, true, true);

	if (Failures.Num() == 0)
	{
		OutDetails = FString::Printf(TEXT("int64 种子零丢失；主档损坏回退 .bak 通过；读档骰面恒为 %d"), RollAfterLoad.ChosenDie);
		return true;
	}

	OutDetails = FString::Join(Failures, TEXT("; "));
	return false;
}
