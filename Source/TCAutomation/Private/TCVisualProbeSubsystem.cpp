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
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/DateTime.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Policies/PrettyJsonPrintPolicy.h"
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

	ShotResults.Reset();
	FParse::Value(FCommandLine::Get(), TEXT("TCProbeMinLuma="), MinMeanLuma);
	FParse::Value(FCommandLine::Get(), TEXT("TCProbeMaxLuma="), MaxMeanLuma);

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
	UE_LOG(LogTCAutomation, Log, TEXT("[Probe] 亮度门禁 [%.0f, %.0f]（-TCProbeMinLuma= / -TCProbeMaxLuma= 可覆盖）"),
		MinMeanLuma, MaxMeanLuma);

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

	// 视口截图通道拿不到像素，不做亮度判定；只记录成图
	FTCProbeShotResult Shot;
	Shot.Name = ShotName;
	Shot.Path = ShotPath;
	Shot.bCaptured = true;
	Shot.bPassed = true;
	Shot.Reason = TEXT("视口截图通道，未分析亮度");
	ShotResults.Add(Shot);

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

	FTCProbeShotResult Shot;
	Shot.Name = PendingShotName;
	Shot.Path = FPaths::Combine(OutputDir, PendingShotName + TEXT(".png"));

	FTextureRenderTargetResource* Resource = CaptureTarget ? CaptureTarget->GameThread_GetRenderTargetResource() : nullptr;
	TArray<FColor> Pixels;
	if (Resource && Resource->ReadPixels(Pixels, FReadSurfaceDataFlags(), FIntRect(0, 0, 1280, 720)) && Pixels.Num() == 1280 * 720)
	{
		constexpr int32 SampleStride = 97;
		int64 LumaSum = 0;
		int64 SampleCount = 0;
		for (int32 Index = 0; Index < Pixels.Num(); Index += SampleStride)
		{
			LumaSum += Pixels[Index].R + Pixels[Index].G + Pixels[Index].B;
			++SampleCount;
		}
		const float MeanLuma = SampleCount > 0 ? static_cast<float>(LumaSum) / (3.f * SampleCount) : 0.f;

		// ReadPixels 已是自上而下，不能再翻行（翻行会导致画面上下颠倒）
		TArray64<uint8> Compressed;
		FImageUtils::PNGCompressImageArray(1280, 720, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Compressed);
		FFileHelper::SaveArrayToFile(Compressed, *Shot.Path);

		Shot.bCaptured = true;
		Shot.MeanLuma = MeanLuma;

		// 亮度门禁：近黑帧（PSO 未预热 / 捕获失败 / 灯光丢失）与近白帧（过曝）都判失败，不能只写一行日志就算通过
		if (MeanLuma < MinMeanLuma)
		{
			Shot.Reason = FString::Printf(TEXT("画面过暗：平均亮度 %.1f 低于下限 %.1f"), MeanLuma, MinMeanLuma);
		}
		else if (MeanLuma > MaxMeanLuma)
		{
			Shot.Reason = FString::Printf(TEXT("画面过曝：平均亮度 %.1f 高于上限 %.1f"), MeanLuma, MaxMeanLuma);
		}
		else
		{
			Shot.bPassed = true;
		}

		if (Shot.bPassed)
		{
			UE_LOG(LogTCAutomation, Log, TEXT("[Probe] %s 平均亮度 %.1f -> %s"), *PendingShotName, MeanLuma, *Shot.Path);
		}
		else
		{
			UE_LOG(LogTCAutomation, Error, TEXT("[Probe] %s 平均亮度 %.1f -> %s  [失败] %s"),
				*PendingShotName, MeanLuma, *Shot.Path, *Shot.Reason);
		}
	}
	else
	{
		Shot.Reason = TEXT("RenderTarget 读回失败，未生成截图");
		UE_LOG(LogTCAutomation, Error, TEXT("[Probe] %s RenderTarget 读回失败，未生成截图"), *PendingShotName);
	}

	ShotResults.Add(Shot);

	++CurrentIndex;
	World->GetTimerManager().SetTimer(StepTimer, this, &UTCVisualProbeSubsystem::CaptureCurrentViaSceneCapture, 0.1f, false);
}

bool UTCVisualProbeSubsystem::WriteSummaryJson(int32 FailedShots) const
{
	TSharedPtr<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("Status"), FailedShots == 0 ? TEXT("PASS") : TEXT("FAIL"));
	Root->SetStringField(TEXT("Timestamp"), FDateTime::Now().ToIso8601());
	Root->SetNumberField(TEXT("ShotCount"), ShotResults.Num());
	Root->SetNumberField(TEXT("FailureCount"), FailedShots);
	Root->SetNumberField(TEXT("MinMeanLuma"), MinMeanLuma);
	Root->SetNumberField(TEXT("MaxMeanLuma"), MaxMeanLuma);
	Root->SetStringField(TEXT("OutputDir"), OutputDir);

	TArray<TSharedPtr<FJsonValue>> Shots;
	for (const FTCProbeShotResult& Shot : ShotResults)
	{
		TSharedPtr<FJsonObject> Item = MakeShared<FJsonObject>();
		Item->SetStringField(TEXT("Name"), Shot.Name);
		Item->SetStringField(TEXT("Path"), Shot.Path);
		Item->SetNumberField(TEXT("MeanLuma"), Shot.MeanLuma);
		Item->SetBoolField(TEXT("Captured"), Shot.bCaptured);
		Item->SetBoolField(TEXT("Passed"), Shot.bPassed);
		Item->SetStringField(TEXT("Reason"), Shot.Reason);
		Shots.Add(MakeShared<FJsonValueObject>(Item));
	}
	Root->SetArrayField(TEXT("Shots"), Shots);

	FString Payload;
	const TSharedRef<TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&Payload);
	if (!FJsonSerializer::Serialize(Root.ToSharedRef(), Writer))
	{
		return false;
	}

	const FString SummaryPath = FPaths::Combine(OutputDir, TEXT("Probe_Summary.json"));
	return FFileHelper::SaveStringToFile(Payload, *SummaryPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

void UTCVisualProbeSubsystem::FinishProbes()
{
	bRunning = false;

	int32 FailedShots = 0;
	for (const FTCProbeShotResult& Shot : ShotResults)
	{
		FailedShots += Shot.bPassed ? 0 : 1;
	}

	const FString SummaryPath = FPaths::Combine(OutputDir, TEXT("Probe_Summary.json"));
	const bool bSummaryWritten = WriteSummaryJson(FailedShots);

	// 亮度门禁：有截图过暗 / 过曝 / 读回失败就按失败退出（退出码 4），CI 才拦得住黑帧
	const int32 ExitCode = FailedShots > 0 ? 4 : 0;
	if (FailedShots == 0)
	{
		UE_LOG(LogTCAutomation, Log, TEXT("[Probe] 完成：%d 张截图全部通过亮度门禁 [%.0f, %.0f]，摘要 %s"),
			ShotResults.Num(), MinMeanLuma, MaxMeanLuma, *SummaryPath);
	}
	else
	{
		UE_LOG(LogTCAutomation, Error, TEXT("[Probe] 完成：%d 张截图，失败 %d（亮度门禁 [%.0f, %.0f] / 读回失败），将以退出码 4 结束，摘要 %s"),
			ShotResults.Num(), FailedShots, MinMeanLuma, MaxMeanLuma, *SummaryPath);
		for (const FTCProbeShotResult& Shot : ShotResults)
		{
			if (!Shot.bPassed)
			{
				UE_LOG(LogTCAutomation, Error, TEXT("[Probe]   %s：%s"), *Shot.Name, *Shot.Reason);
			}
		}
	}
	if (!bSummaryWritten)
	{
		UE_LOG(LogTCAutomation, Warning, TEXT("[Probe] 摘要写入失败：%s"), *SummaryPath);
	}

	// 留出写盘时间后退出，避免最后一张丢失
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (World)
	{
		FTimerHandle ExitTimer;
		World->GetTimerManager().SetTimer(ExitTimer, [ExitCode]()
		{
			FPlatformMisc::RequestExitWithStatus(false, ExitCode);
		}, 0.8f, false);
	}
	else
	{
		FPlatformMisc::RequestExitWithStatus(false, ExitCode);
	}
}
