// Copyright TheChiBaCity. All Rights Reserved.

#include "Modules/ModuleManager.h"
#include "TCBenchmarkRunnerSubsystem.h"
#include "TCLog.h"
#include "HAL/IConsoleManager.h"
#include "Engine/World.h"

namespace
{
	void RunRegressionCommand(const TArray<FString>& Args, UWorld* World)
	{
		(void)Args;
		UTCBenchmarkRunnerSubsystem::RunFromConsole(World);
	}

	FAutoConsoleCommandWithWorldAndArgs GTCRunRegressionCommand(
		TEXT("TC.RunRegression"),
		TEXT("运行 TheChiBaCity 无头回归套件，输出 Saved/TheChiBaCity/Regression_Summary.json"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&RunRegressionCommand));
}

class FTCAutomationModule : public FDefaultModuleImpl
{
public:
	virtual void StartupModule() override
	{
		UE_LOG(LogTCAutomation, Log, TEXT("[Automation] 模块启动（L3）"));
	}
};

IMPLEMENT_MODULE(FTCAutomationModule, TCAutomation)
