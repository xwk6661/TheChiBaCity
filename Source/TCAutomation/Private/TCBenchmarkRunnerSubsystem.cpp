// Copyright TheChiBaCity. All Rights Reserved.

#include "TCBenchmarkRunnerSubsystem.h"
#include "TCRegressionSuite.h"
#include "TCRuleMathSuite.h"
#include "TCSaveRoundTripSuite.h"
#include "TCGridSnapSuite.h"
#include "TCLevelBakeSuite.h"
#include "TCDialogueCheckSuite.h"
#include "TCAntiSaveScumSuite.h"
#include "TCCombatHeightLOSOASuite.h"
#include "TCPlayerPawnSuite.h"
#include "TCCombatAndUISuite.h"
#include "TCRulesIntegritySuite.h"
#include "TCSaveAndTurnIntegritySuite.h"
#include "TCProgressionSuite.h"
#include "TCDownedSuite.h"
#include "TCStatusRulesAndActionsSuite.h"
#include "TCLog.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Policies/PrettyJsonPrintPolicy.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Misc/DateTime.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"

void UTCBenchmarkRunnerSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	UE_LOG(LogTCAutomation, Log, TEXT("[Automation] Runner 就绪，可用控制台命令 TC.RunRegression"));
}

FString UTCBenchmarkRunnerSubsystem::GetSummaryPath() const
{
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("TheChiBaCity"), TEXT("Regression_Summary.json"));
}

int32 UTCBenchmarkRunnerSubsystem::RunAllSuites()
{
	LastResults.Reset();

	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (!World)
	{
		UE_LOG(LogTCAutomation, Error, TEXT("[Automation] 无 World，回归中止"));
		return 1;
	}

	const TArray<UClass*> SuiteClasses = {
		UTCRuleMathSuite::StaticClass(),
		UTCGridSnapSuite::StaticClass(),
		UTCSaveRoundTripSuite::StaticClass(),
		UTCLevelBakeSuite::StaticClass(),
		UTCDialogueCheckSuite::StaticClass(),
		UTCAntiSaveScumSuite::StaticClass(),
		UTCCombatHeightLOSOASuite::StaticClass(),
		UTCPlayerPawnSuite::StaticClass(),
		UTCCombatAndUISuite::StaticClass(),
		UTCRulesIntegritySuite::StaticClass(),
		UTCSaveAndTurnIntegritySuite::StaticClass(),
		UTCProgressionSuite::StaticClass(),
		UTCDownedSuite::StaticClass(),
		UTCStatusRulesAndActionsSuite::StaticClass()
	};

	int32 FailureCount = 0;

	for (UClass* SuiteClass : SuiteClasses)
	{
		if (!SuiteClass)
		{
			continue;
		}

		UObject* SuiteObject = NewObject<UObject>(this, SuiteClass);
		ITCRegressionSuite* Suite = Cast<ITCRegressionSuite>(SuiteObject);
		if (!Suite)
		{
			continue;
		}

		FString Details;
		const bool bPassed = Suite->RunSuite(World, Details);

		FTCSuiteResult Result;
		Result.Name = Suite->GetSuiteName();
		Result.bPassed = bPassed;
		Result.Details = Details;
		LastResults.Add(Result);

		if (!bPassed)
		{
			++FailureCount;
		}

		UE_LOG(LogTCAutomation, Log, TEXT("[Automation] %s : %s — %s"),
			*Result.Name, bPassed ? TEXT("PASS") : TEXT("FAIL"), *Details);
	}

	WriteSummary(LastResults, FailureCount);

	UE_LOG(LogTCAutomation, Log, TEXT("[Automation] 回归结束：%d 套件，失败 %d，摘要 %s"),
		LastResults.Num(), FailureCount, *GetSummaryPath());

	return FailureCount;
}

bool UTCBenchmarkRunnerSubsystem::WriteSummary(const TArray<FTCSuiteResult>& Results, int32 FailureCount)
{
	TSharedPtr<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("Status"), FailureCount == 0 ? TEXT("PASS") : TEXT("FAIL"));
	Root->SetStringField(TEXT("Timestamp"), FDateTime::Now().ToIso8601());
	Root->SetNumberField(TEXT("SuiteCount"), Results.Num());
	Root->SetNumberField(TEXT("FailureCount"), FailureCount);

	TArray<TSharedPtr<FJsonValue>> SuiteArray;
	for (const FTCSuiteResult& Result : Results)
	{
		TSharedPtr<FJsonObject> Item = MakeShared<FJsonObject>();
		Item->SetStringField(TEXT("Name"), Result.Name);
		Item->SetBoolField(TEXT("Passed"), Result.bPassed);
		Item->SetStringField(TEXT("Details"), Result.Details);
		SuiteArray.Add(MakeShared<FJsonValueObject>(Item));
	}
	Root->SetArrayField(TEXT("Suites"), SuiteArray);

	FString Payload;
	const TSharedRef<TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&Payload);

	if (!FJsonSerializer::Serialize(Root.ToSharedRef(), Writer))
	{
		return false;
	}

	const FString Path = GetSummaryPath();
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);

	if (!FFileHelper::SaveStringToFile(Payload, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		UE_LOG(LogTCAutomation, Error, TEXT("[Automation] 摘要写入失败：%s"), *Path);
		return false;
	}

	return true;
}

void UTCBenchmarkRunnerSubsystem::RunFromConsole(UWorld* World)
{
	if (!World)
	{
		return;
	}

	UGameInstance* GameInstance = World->GetGameInstance();
	UTCBenchmarkRunnerSubsystem* Runner = GameInstance ? GameInstance->GetSubsystem<UTCBenchmarkRunnerSubsystem>() : nullptr;
	if (!Runner)
	{
		UE_LOG(LogTCAutomation, Error, TEXT("[Automation] 找不到 BenchmarkRunner 子系统"));
		return;
	}

	Runner->RunAllSuites();
}
