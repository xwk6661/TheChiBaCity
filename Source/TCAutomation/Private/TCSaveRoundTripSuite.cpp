// Copyright TheChiBaCity. All Rights Reserved.

#include "TCSaveRoundTripSuite.h"
#include "TCSaveSubsystem.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCLog.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "HAL/FileManager.h"

bool UTCSaveRoundTripSuite::RunSuite(UWorld* World, FString& OutDetails)
{
	if (!World)
	{
		OutDetails = TEXT("无 World 上下文");
		return false;
	}

	UGameInstance* GameInstance = World->GetGameInstance();
	UTCSaveSubsystem* SaveSubsystem = GameInstance ? GameInstance->GetSubsystem<UTCSaveSubsystem>() : nullptr;
	UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>();

	if (!SaveSubsystem || !Ledger)
	{
		OutDetails = TEXT("存档或账本子系统缺失");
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

	constexpr int32 TestSlot = 99;

	SaveSubsystem->SetSaveSeed(987654321);
	Ledger->SetFact(FName(TEXT("Test_Fact")), 7);
	Ledger->SetNPCAlertLevel(FTCEntityId(FName(TEXT("NPC_Test"))), ETCAlertLevel::Suspicious);

	FString Error;
	const bool bSaved = SaveSubsystem->SaveToSlot(TestSlot, Error);
	Check(bSaved, FString::Printf(TEXT("存档写入失败：%s"), *Error));

	if (bSaved)
	{
		// 篡改内存状态后读档，验证回灌
		Ledger->SetFact(FName(TEXT("Test_Fact")), 0);
		Ledger->SetNPCAlertLevel(FTCEntityId(FName(TEXT("NPC_Test"))), ETCAlertLevel::Calm);

		FString LoadError;
		const bool bLoaded = SaveSubsystem->LoadFromSlot(TestSlot, LoadError);
		Check(bLoaded, FString::Printf(TEXT("读档失败：%s"), *LoadError));
		Check(Ledger->GetFact(FName(TEXT("Test_Fact"))) == 7, TEXT("Fact 未正确回灌"));
		Check(Ledger->GetNPCAlertLevel(FTCEntityId(FName(TEXT("NPC_Test")))) == ETCAlertLevel::Suspicious, TEXT("警戒等级未回灌"));
		Check(SaveSubsystem->GetSaveSeed() == 987654321, TEXT("SaveSeed 精度丢失"));
	}

	// 反向：Checksum 被篡改必须拒绝
	FString VerifyError;
	const bool bTamperRejected = !UTCSaveSubsystem::VerifyPayloadChecksum(
		TEXT("{\"Participants\":{\"A\":{\"Value\":1}}}"),
		TEXT("DEADBEEF"),
		VerifyError);
	Check(bTamperRejected, TEXT("篡改载荷未被 Checksum 拦截"));

	// 清理测试槽
	IFileManager::Get().Delete(*UTCSaveSubsystem::MakeSlotPath(TestSlot), false, true, true);
	IFileManager::Get().Delete(*(UTCSaveSubsystem::MakeSlotPath(TestSlot) + TEXT(".bak")), false, true, true);

	if (Failures.Num() == 0)
	{
		OutDetails = TEXT("增量存档往返一致 + Checksum 反向拦截通过");
		return true;
	}

	OutDetails = FString::Join(Failures, TEXT("; "));
	return false;
}
