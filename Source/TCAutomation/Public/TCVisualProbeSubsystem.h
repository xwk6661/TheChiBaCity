// Copyright TheChiBaCity. All Rights Reserved.
// 多机位视觉探针：遍历关卡内 Tag=ProbeCamera 的相机逐个截图，捕捉自动化测不出的穿模/浮空/遮挡问题。
// 用法：Run_Visual_Probes.bat（内部 -TCVisualProbes），必须真实 RHI，禁止 -nullrhi。
// 退出码：0 = 全部截图通过亮度门禁；3 = 没有探针机位；4 = 有截图过暗 / 过曝 / 读回失败。

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TCVisualProbeSubsystem.generated.h"

class ACameraActor;

UCLASS()
class TCAUTOMATION_API UTCVisualProbeSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	/** 单张探针截图的判定结果 */
	struct FTCProbeShotResult
	{
		FString Name;
		FString Path;
		/** 画面平均亮度（0-255）；未分析为 -1 */
		float MeanLuma = -1.f;
		bool bCaptured = false;
		bool bPassed = false;
		FString Reason;
	};

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** 收集探针机位并开始逐机位截图 */
	void StartProbes(bool bInUseSceneCapture = false, bool bInUseWorldExposure = false);

	bool IsProbing() const { return bRunning; }

	FString GetOutputDir() const { return OutputDir; }

	/** 最近一次探针的逐图结果（探针结束后读取） */
	const TArray<FTCProbeShotResult>& GetShotResults() const { return ShotResults; }

	/**
	 * 亮度门禁：截图平均亮度落在 [MinMeanLuma, MaxMeanLuma] 之外判失败——
	 * 近黑帧意味着 PSO 没预热 / 捕获失败 / 灯光丢失，近白帧意味着过曝，两种都不能当"通过"。
	 * 可用 -TCProbeMinLuma= / -TCProbeMaxLuma= 覆盖。
	 */
	float MinMeanLuma = 12.f;
	float MaxMeanLuma = 210.f;

private:
	void SetNextViewTarget();

	void CaptureCurrent();

	/** SceneCapture2D -> RenderTarget -> PNG，绕开视口截图（视口截图在部分环境返回全黑/纯绿） */
	void CaptureCurrentViaSceneCapture();

	void ReadCurrentSceneCapture();

	void FinishProbes();

	/** 把逐图结果写成 Probe_Summary.json，供 CI / 脚本读取（截图本身仍需人眼复看） */
	bool WriteSummaryJson(int32 FailedShots) const;

	TArray<TWeakObjectPtr<ACameraActor>> ProbeCameras;

	int32 CurrentIndex = 0;

	bool bRunning = false;

	bool bUseSceneCapture = false;

	bool bUseWorldExposure = false;

	FString OutputDir;

	UPROPERTY()
	TObjectPtr<class ASceneCapture2D> CaptureActor;

	UPROPERTY()
	TObjectPtr<class UTextureRenderTarget2D> CaptureTarget;

	FString PendingShotName;

	FTimerHandle StepTimer;

	TArray<FTCProbeShotResult> ShotResults;
};
