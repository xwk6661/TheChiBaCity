// Copyright TheChiBaCity. All Rights Reserved.
// 无头回归 Runner：输出 Saved/TheChiBaCity/Regression_Summary.json（docs/05 Gate 1）。

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TCBenchmarkRunnerSubsystem.generated.h"

USTRUCT()
struct TCAUTOMATION_API FTCSuiteResult
{
	GENERATED_BODY()

	UPROPERTY()
	FString Name;

	UPROPERTY()
	bool bPassed = false;

	UPROPERTY()
	FString Details;
};

UCLASS()
class TCAUTOMATION_API UTCBenchmarkRunnerSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** 运行全部套件；返回失败数（0 = PASS） */
	int32 RunAllSuites();

	const TArray<FTCSuiteResult>& GetLastResults() const { return LastResults; }

	FString GetSummaryPath() const;

	static void RunFromConsole(UWorld* World);

private:
	bool WriteSummary(const TArray<FTCSuiteResult>& Results, int32 FailureCount);

	UPROPERTY()
	TArray<FTCSuiteResult> LastResults;
};
