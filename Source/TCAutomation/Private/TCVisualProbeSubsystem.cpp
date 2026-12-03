// Copyright TheChiBaCity. All Rights Reserved.

#include "TCVisualProbeSubsystem.h"
#include "TCLog.h"
#include "Camera/CameraActor.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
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
#include "Engine/SceneCapture2D.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "PixelFormat.h"
#include "ImageUtils.h"
#include "TextureResource.h"

void UTCVisualProbeSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
}

void UTCVisualProbeSubsystem::StartProbes(bool bInUseSceneCapture, bool bInUseWorldExposure)
{
	bUseSceneCapture = bInUseSceneCapture;
	bUseWorldExposure = bInUseWorldExposure;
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

	int32 MeshActorCount = 0;
	int32 MeshWithAssetCount = 0;
	for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
	{
		++MeshActorCount;
		if (It->GetStaticMeshComponent() && It->GetStaticMeshComponent()->GetStaticMesh())
		{
			++MeshWithAssetCount;
		}
	}

	UE_LOG(LogTCAutomation, Log, TEXT("[Probe] 场景静态网格 Actor=%d（有资产 %d）；机位 %d；输出 %s"),
		MeshActorCount, MeshWithAssetCount, ProbeCameras.Num(), *OutputDir);

	// 首次 D3D12 运行需要 PSO 预热，过早截图会拿到全黑帧
	if (bUseSceneCapture)
	{
		World->GetTimerManager().SetTimer(StepTimer, this, &UTCVisualProbeSubsystem::CaptureCurrentViaSceneCapture, 2.0f, false);
		return;
	}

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

void UTCVisualProbeSubsystem::CaptureCurrentViaSceneCapture()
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
	if (!Camera)
	{
		++CurrentIndex;
		World->GetTimerManager().SetTimer(StepTimer, this, &UTCVisualProbeSubsystem::CaptureCurrentViaSceneCapture, 0.1f, false);
		return;
	}

	PendingShotName = FString::Printf(TEXT("Probe_%02d"), CurrentIndex + 1);
	if (Camera->Tags.Num() > 0)
	{
		PendingShotName = Camera->Tags.Last().ToString();
	}

	if (!CaptureActor)
	{
		CaptureTarget = NewObject<UTextureRenderTarget2D>(this);
		CaptureTarget->InitCustomFormat(1280, 720, PF_B8G8R8A8, false);
		CaptureTarget->ClearColor = FLinearColor::Black;
		CaptureTarget->UpdateResourceImmediate(true);

		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		CaptureActor = World->SpawnActor<ASceneCapture2D>(
			ASceneCapture2D::StaticClass(), Camera->GetActorLocation(), Camera->GetActorRotation(), SpawnParams);
	}

	if (CaptureActor && CaptureActor->GetCaptureComponent2D())
	{
		USceneCaptureComponent2D* Capture = CaptureActor->GetCaptureComponent2D();
		Capture->TextureTarget = CaptureTarget;
		Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
		Capture->bCaptureEveryFrame = true;
		Capture->bCaptureOnMovement = true;
		Capture->FOVAngle = 90.f;

		if (bUseWorldExposure)
		{
			// 走世界后处理：验证游戏里真实的自动曝光效果（需要等待眼睛适应）
			Capture->PostProcessBlendWeight = 0.f;
		}
		else
		{
			// 固定手动曝光：避免极端亮度下画面全白/全黑，便于看图
			// 基线 10.8 对应 StarterContent 石板地面 + SkyAtmosphere 天光（实测均值 120~160）；
			// 旧值 11.3 是灰色 WorldGridMaterial 时代标定的，换正式地面后会整体过曝（均值 >190）
			Capture->PostProcessSettings.bOverride_AutoExposureMethod = true;
			Capture->PostProcessSettings.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
			Capture->PostProcessSettings.bOverride_AutoExposureBias = true;
			Capture->PostProcessSettings.AutoExposureBias = 10.8f;
			Capture->PostProcessBlendWeight = 1.f;
		}

		CaptureActor->SetActorLocationAndRotation(Camera->GetActorLocation(), Camera->GetActorRotation());
	}

	World->GetTimerManager().SetTimer(StepTimer, this, &UTCVisualProbeSubsystem::ReadCurrentSceneCapture,
		bUseWorldExposure ? 1.5f : 0.35f, false);
}

void UTCVisualProbeSubsystem::ReadCurrentSceneCapture()
{
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (!World)
	{
		FinishProbes();
		return;
	}

	FlushRenderingCommands();

	FTextureRenderTargetResource* Resource = CaptureTarget ? CaptureTarget->GameThread_GetRenderTargetResource() : nullptr;
	if (Resource)
	{
		TArray<FColor> Pixels;
		if (Resource->ReadPixels(Pixels, FReadSurfaceDataFlags(), FIntRect(0, 0, 1280, 720)) && Pixels.Num() == 1280 * 720)
		{
			int64 LumaSum = 0;
			for (int32 Index = 0; Index < Pixels.Num(); Index += 97)
			{
				LumaSum += Pixels[Index].R + Pixels[Index].G + Pixels[Index].B;
			}
			const int32 SampleCount = FMath::Max(1, Pixels.Num() / 97);
			const float MeanLuma = static_cast<float>(LumaSum) / (3.f * SampleCount);

			// ReadPixels 已是自上而下，不能再翻行（翻行会导致画面上下颠倒）
			TArray64<uint8> Compressed;
			FImageUtils::PNGCompressImageArray(1280, 720, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Compressed);

			const FString ShotPath = FPaths::Combine(OutputDir, PendingShotName + TEXT(".png"));
			FFileHelper::SaveArrayToFile(Compressed, *ShotPath);
			UE_LOG(LogTCAutomation, Log, TEXT("[Probe] %s 平均亮度 %.1f -> %s"), *PendingShotName, MeanLuma, *ShotPath);
		}
	}

	++CurrentIndex;
	World->GetTimerManager().SetTimer(StepTimer, this, &UTCVisualProbeSubsystem::CaptureCurrentViaSceneCapture, 0.1f, false);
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
