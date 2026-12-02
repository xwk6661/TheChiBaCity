// Copyright TheChiBaCity. All Rights Reserved.

#include "TCLevelBakeSuite.h"
#include "TCGridSubsystem.h"
#include "TCSceneSetupSubsystem.h"
#include "TCLog.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"

bool UTCLevelBakeSuite::RunSuite(UWorld* World, FString& OutDetails)
{
	if (!World)
	{
		OutDetails = TEXT("无 World 上下文");
		return false;
	}

	UTCGridSubsystem* Grid = World->GetSubsystem<UTCGridSubsystem>();
	UTCSceneSetupSubsystem* SceneSetup = World->GetSubsystem<UTCSceneSetupSubsystem>();
	if (!Grid || !SceneSetup)
	{
		OutDetails = TEXT("网格或场景装配子系统缺失");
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

	const int32 CellCount = Grid->GetCellCount();
	Check(CellCount > 0, TEXT("关卡未烘焙出任何战斗网格单元（检查 ATCGridVolume 覆盖与地面碰撞）"));

	const int32 EntityCount = SceneSetup->GetRegisteredCount();
	Check(EntityCount >= 8, FString::Printf(TEXT("场景实体登记不足：%d（期望 >= 8：2 角色 + 2 NPC + 2 交互物 + 2 门）"), EntityCount));
	Check(SceneSetup->GetDuplicateViolationCount() == 0, TEXT("存在重复 EntityId"));

	int32 CoopStartCount = 0;
	int32 CameraCount = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (!IsValid(Actor))
		{
			continue;
		}

		if (Cast<APlayerStart>(Actor))
		{
			for (const FName& Tag : Actor->Tags)
			{
				if (Tag.ToString().StartsWith(TEXT("CoopStart_")))
				{
					++CoopStartCount;
					break;
				}
			}
		}

		if (Actor->ActorHasTag(FName(TEXT("ProbeCamera"))))
		{
			++CameraCount;
		}
	}

	Check(CoopStartCount >= 4, FString::Printf(TEXT("Co-op 出生点不足：%d（期望 4）"), CoopStartCount));
	Check(CameraCount >= 6, FString::Printf(TEXT("固定探针机位不足：%d（期望 6）"), CameraCount));

	if (Failures.Num() == 0)
	{
		OutDetails = FString::Printf(TEXT("网格 %d 格；实体 %d 个（0 重复）；出生点 %d；探针机位 %d"),
			CellCount, EntityCount, CoopStartCount, CameraCount);
		return true;
	}

	OutDetails = FString::Join(Failures, TEXT("; "));
	return false;
}
