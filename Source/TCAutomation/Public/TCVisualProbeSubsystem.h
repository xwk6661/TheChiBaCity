// Copyright TheChiBaCity. All Rights Reserved.
// 多机位视觉探针：遍历关卡内 Tag=ProbeCamera 的相机逐个截图，捕捉自动化测不出的穿模/浮空/遮挡问题。
// 用法：Run_Visual_Probes.bat（内部 -TCVisualProbes），必须真实 RHI，禁止 -nullrhi。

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
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** 收集探针机位并开始逐机位截图 */
	void StartProbes();

	bool IsProbing() const { return bRunning; }

	FString GetOutputDir() const { return OutputDir; }

private:
	void SetNextViewTarget();

	void CaptureCurrent();

	void FinishProbes();

	TArray<TWeakObjectPtr<ACameraActor>> ProbeCameras;

	int32 CurrentIndex = 0;

	bool bRunning = false;

	FString OutputDir;

	FTimerHandle StepTimer;
};
