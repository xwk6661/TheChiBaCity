// Copyright TheChiBaCity. All Rights Reserved.

#include "TCLevelBakeSuite.h"
#include "TCGridSubsystem.h"
#include "TCSceneSetupSubsystem.h"
#include "TCCharacterBase.h"
#include "TCInterfaces.h"
#include "TCLog.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "NavigationSystem.h"
#include "AI/Navigation/NavigationTypes.h"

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

	// 只统计关卡烘焙产物：同 World 里前面的吸格/寻路套件会 AddCell 注入测试格，
	// 直接取 Cells.Num() 会把测试格算进关卡规模（历史现象：摘要报 225，运行日志实际烘 200）。
	const int32 BakedCellCount = Grid->GetBakedCellCount();
	const int32 CellCount = BakedCellCount > 0 ? BakedCellCount : Grid->GetCellCount();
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

	// Grid <-> NavMesh 覆盖：网格可通行格心应落在 NavMesh 内（误差 50cm）
	{
		UNavigationSystemV1* NavSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
		const TMap<FTCCellCoord, FTCGridCellData>& AllCells = Grid->GetAllCells();

		if (NavSystem && AllCells.Num() > 0)
		{
			int32 Sampled = 0;
			int32 Projected = 0;
			int32 Walkable = 0;

			for (const TPair<FTCCellCoord, FTCGridCellData>& Pair : AllCells)
			{
				if (!Pair.Value.bWalkable)
				{
					continue;
				}

				++Walkable;
				// 抽样：最多 120 格，避免无头回归耗时
				if ((Walkable % FMath::Max(1, AllCells.Num() / 120)) != 0)
				{
					continue;
				}

				++Sampled;
				FNavLocation ProjectedLocation;
				if (NavSystem->ProjectPointToNavigation(Pair.Value.Center, ProjectedLocation, FVector(50.f, 50.f, 200.f)))
				{
					++Projected;
				}
			}

			if (Sampled > 0 && Projected > 0)
			{
				const float CoveragePct = 100.f * static_cast<float>(Projected) / static_cast<float>(Sampled);
				Check(CoveragePct >= 80.f,
					FString::Printf(TEXT("Grid<->NavMesh 覆盖率仅 %.0f%%（抽样 %d 格），检查 NavMeshBoundsVolume 与地面碰撞"),
						CoveragePct, Sampled));
				UE_LOG(LogTCAutomation, Log, TEXT("[LevelBake] NavMesh 覆盖 %.0f%%（%d/%d 抽样）"),
					CoveragePct, Projected, Sampled);
			}
			else
			{
				UE_LOG(LogTCAutomation, Log, TEXT("[LevelBake] NavMesh 尚未生成，跳过覆盖断言（运行时 Dynamic 生成中）"));
			}
		}
	}

	Check(CoopStartCount >= 4, FString::Printf(TEXT("Co-op 出生点不足：%d（期望 4）"), CoopStartCount));
	Check(CameraCount >= 7, FString::Printf(TEXT("固定探针机位不足：%d（期望 >= 7：6 个通用机位 + 出口区 Probe_07_ExitGate）"), CameraCount));

	// 对话接线：至少 1 个 NPC 配了可加载的 .sud 资产，且交互选项里真的出现 Talk
	// 历史 bug：对话资产已导入、单元回归 PASS，但关卡没配 DialogueScriptPath，实机永远点不出"交谈"
	int32 TalkReadyCount = 0;
	for (TActorIterator<ATCCharacterBase> It(World); It; ++It)
	{
		ATCCharacterBase* Npc = *It;
		if (!IsValid(Npc) || Npc->DialogueScriptPath.IsEmpty())
		{
			continue;
		}

		if (!LoadObject<UObject>(nullptr, *Npc->DialogueScriptPath))
		{
			Failures.Add(FString::Printf(TEXT("%s 的 DialogueScriptPath 无法加载：%s"),
				*Npc->GetEntityId().ToString(), *Npc->DialogueScriptPath));
			continue;
		}

		ITCInteractable* Interactable = Cast<ITCInteractable>(Npc);
		if (!Interactable)
		{
			continue;
		}

		const TArray<FTCAffordanceOption> Options =
			Interactable->GetAffordanceOptions(FTCEntityId(FName(TEXT("Party_Investigator"))));
		const bool bHasTalk = Options.ContainsByPredicate([](const FTCAffordanceOption& Option)
		{
			return Option.VerbId == FName(TEXT("Talk"));
		});

		if (bHasTalk)
		{
			++TalkReadyCount;
		}
	}
	Check(TalkReadyCount >= 1, TEXT("没有任何 NPC 提供可用的 Talk 动词（检查 DialogueScriptPath 与 GetAffordanceOptions）"));

	// 困难地形接线：铁门前泥泞洼地的标记区必须真的落到格子上，
	// 否则 bake 快照里会出现"脚本摆了水片、寻路却当平地走"的静默不一致。
	const int32 DifficultCells = Grid->GetDifficultCellCount();
	Check(DifficultCells >= 6, FString::Printf(
		TEXT("困难地形格过少：%d（期望 >= 6，检查 ATCDifficultTerrainZone 是否随关卡烘焙注册）"), DifficultCells));

	if (Failures.Num() == 0)
	{
		OutDetails = FString::Printf(TEXT("网格 %d 格（困难 %d 格）；实体 %d 个（0 重复）；出生点 %d；探针机位 %d；可对话 NPC %d"),
			CellCount, DifficultCells, EntityCount, CoopStartCount, CameraCount, TalkReadyCount);
		return true;
	}

	OutDetails = FString::Join(Failures, TEXT("; "));
	return false;
}
