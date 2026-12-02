// Copyright TheChiBaCity. All Rights Reserved.

#include "TCVisualProbeSubsystem.h"
#include "TCLog.h"
#include "Camera/CameraActor.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "UnrealClient.h"
#include "RenderCommandFence.h"
#include "RenderingThread.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "TimerManager.h"

void UTCVisualProbeSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
}

void UTCVisualProbeSubsystem::StartProbes()
{
	if (bRunning)
	{
		return;
	}

	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (!World)
	{
		UE_LOG(LogTCAutomation, Error, TEXT("[Probe] 无 World，无法执行视觉探针"));
		return;
	}

	ProbeCameras.Reset();
	for (TActorIterator<ACameraActor> It(World); It; ++It)
	{
		ACameraActor* Camera = *It;
		if (IsValid(Camera) && Camera->ActorHasTag(FName(TEXT("ProbeCamera"))))
		{
			ProbeCameras.Add(Camera);
		}
	}

	if (ProbeCameras.Num() == 0)
	{
		UE_LOG(LogTCAutomation, Error, TEXT("[Probe] 未找到 Tag=ProbeCamera 的机位（检查 bake_vs_dockyard.py）"));
		FPlatformMisc::RequestExitWithStatus(false, 3);
		return;
	}

	// 按 Tag 名（Probe_01_...）排序，保证多机位顺序稳定
	ProbeCameras.Sort([](const TWeakObjectPtr<ACameraActor>& A, const TWeakObjectPtr<ACameraActor>& B)
	{
		return A.Get()->Tags.Num() > 0 && B.Get()->Tags.Num() > 0
			? A.Get()->Tags.Last().ToString() < B.Get()->Tags.Last().ToString()
			: false;
	});

	OutputDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Screenshots"), World->GetMapName());
	IFileManager::Get().MakeDirectory(*OutputDir, true);

	bRunning = true;
	CurrentIndex = 0;

	UE_LOG(LogTCAutomation, Log, TEXT("[Probe] 开始视觉探针：%d 个机位，输出 %s"), ProbeCameras.Num(), *OutputDir);

	// 首次 D3D12 运行需要 PSO 预热，过早截图会拿到全黑帧
	World->GetTimerManager().SetTimer(StepTimer, this, &UTCVisualProbeSubsystem::SetNextViewTarget, 4.0f, false);
}

void UTCVisualProbeSubsystem::SetNextViewTarget()
{
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (!World)
	{
		FinishProbes();
		return;
	}

	if (!ProbeCameras.IsValidIndex(CurrentIndex))
	{
		FinishProbes();
		return;
	}

	ACameraActor* Camera = ProbeCameras[CurrentIndex].Get();
	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(World, 0);

	if (Camera && PlayerController)
	{
		PlayerController->SetViewTargetWithBlend(Camera, 0.f);
		UE_LOG(LogTCAutomation, Log, TEXT("[Probe] 机位 %d/%d -> %s"),
			CurrentIndex + 1, ProbeCameras.Num(), *Camera->GetName());
	}

	World->GetTimerManager().SetTimer(StepTimer, this, &UTCVisualProbeSubsystem::CaptureCurrent, 0.8f, false);
}

void UTCVisualProbeSubsystem::CaptureCurrent()
{
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (!World)
	{
		FinishProbes();
		return;
	}

	ACameraActor* Camera = ProbeCameras.IsValidIndex(CurrentIndex) ? ProbeCameras[CurrentIndex].Get() : nullptr;

	FString ShotName = FString::Printf(TEXT("Probe_%02d"), CurrentIndex + 1);
	if (Camera && Camera->Tags.Num() > 0)
	{
		ShotName = Camera->Tags.Last().ToString();
	}

	FlushRenderingCommands();

	const FString ShotPath = FPaths::Combine(OutputDir, ShotName + TEXT(".png"));
	FScreenshotRequest::RequestScreenshot(ShotPath, false, false);

	if (APlayerController* PlayerController = UGameplayStatics::GetPlayerController(World, 0))
	{
		UE_LOG(LogTCAutomation, Log, TEXT("[Probe] 当前 ViewTarget=%s"),
			*GetNameSafe(PlayerController->GetViewTarget()));
	}

	UE_LOG(LogTCAutomation, Log, TEXT("[Probe] 截图 %s"), *ShotPath);

	++CurrentIndex;
	World->GetTimerManager().SetTimer(StepTimer, this, &UTCVisualProbeSubsystem::SetNextViewTarget, 0.4f, false);
}

void UTCVisualProbeSubsystem::FinishProbes()
{
	bRunning = false;

	UE_LOG(LogTCAutomation, Log, TEXT("[Probe] 完成：%d 张截图写入 %s"), CurrentIndex, *OutputDir);

	// 留出写盘时间后退出，避免最后一张丢失
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (World)
	{
		FTimerHandle ExitTimer;
		World->GetTimerManager().SetTimer(ExitTimer, []()
		{
			FPlatformMisc::RequestExitWithStatus(false, 0);
		}, 0.8f, false);
	}
	else
	{
		FPlatformMisc::RequestExitWithStatus(false, 0);
	}
}
