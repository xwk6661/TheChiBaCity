// Copyright TheChiBaCity. All Rights Reserved.

#include "TCGameMode.h"
#include "TCPartyCharacter.h"
#include "TCPlayerController.h"
#include "TCSceneSetupSubsystem.h"
#include "TCBenchmarkRunnerSubsystem.h"
#include "TCVisualProbeSubsystem.h"
#include "TCLog.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/PlatformMisc.h"
#include "TimerManager.h"

ATCGameMode::ATCGameMode()
{
	DefaultPawnClass = ATCPartyCharacter::StaticClass();
	PlayerControllerClass = ATCPlayerController::StaticClass();
	bStartPlayersAsSpectators = false;
}

void ATCGameMode::BeginPlay()
{
	Super::BeginPlay();

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	UE_LOG(LogTCInteraction, Log, TEXT("[GameMode] 关卡开始（Standalone = 1 人服务端）"));

	// 统计延后到所有 Actor BeginPlay 之后，避免 GameMode 先于场景实体 BeginPlay 导致 0 计数
	FTimerHandle SummaryTimer;
	World->GetTimerManager().SetTimer(SummaryTimer, [WeakWorld = TWeakObjectPtr<UWorld>(World)]()
	{
		if (UWorld* CachedWorld = WeakWorld.Get())
		{
			if (UTCSceneSetupSubsystem* SceneSetup = CachedWorld->GetSubsystem<UTCSceneSetupSubsystem>())
			{
				SceneSetup->LogRegistrySummary();
			}
		}
	}, 0.5f, false);

	// 视觉探针入口：-TCVisualProbes 逐机位截图后自动退出（需真实 RHI，禁止 -nullrhi）
	if (FParse::Param(FCommandLine::Get(), TEXT("TCVisualProbes")))
	{
		FTimerHandle ProbeTimer;
		World->GetTimerManager().SetTimer(ProbeTimer, [this]()
		{
			if (UGameInstance* GameInstance = GetGameInstance())
			{
				if (UTCVisualProbeSubsystem* Probes = GameInstance->GetSubsystem<UTCVisualProbeSubsystem>())
				{
					Probes->StartProbes(
						FParse::Param(FCommandLine::Get(), TEXT("TCSceneCapture")),
						FParse::Param(FCommandLine::Get(), TEXT("TCWorldExposure")));
				}
			}
		}, 1.0f, false);
	}

	// 无头回归入口：-TCRunRegression 由命令行触发，跑完按失败数返回退出码（Gate 1 证据）
	if (FParse::Param(FCommandLine::Get(), TEXT("TCRunRegression")))
	{
		FTimerHandle RegressionTimer;
		World->GetTimerManager().SetTimer(RegressionTimer, [this]()
		{
			UGameInstance* GameInstance = GetGameInstance();
			UTCBenchmarkRunnerSubsystem* Runner = GameInstance ? GameInstance->GetSubsystem<UTCBenchmarkRunnerSubsystem>() : nullptr;
			if (!Runner)
			{
				UE_LOG(LogTCAutomation, Error, TEXT("[GameMode] 找不到回归 Runner"));
				FPlatformMisc::RequestExitWithStatus(false, 2);
				return;
			}

			const int32 Failures = Runner->RunAllSuites();
			FPlatformMisc::RequestExitWithStatus(false, Failures == 0 ? 0 : 1);
		}, 0.5f, false);
	}
}
