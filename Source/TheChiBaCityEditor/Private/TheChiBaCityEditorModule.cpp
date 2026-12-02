// Copyright TheChiBaCity. All Rights Reserved.
// 编辑器巡检入口：TC.EditorAudit 扫描 EntityId 唯一性与空 ID 实体（docs/04 §4 第 1 关）。

#include "Modules/ModuleManager.h"
#include "TCLog.h"
#include "HAL/IConsoleManager.h"
#include "Editor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TCCharacterBase.h"
#include "TCInteractableActor.h"

namespace
{
	void RunEditorAudit()
	{
		UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
		if (!World)
		{
			UE_LOG(LogTCWorld, Error, TEXT("[EditorAudit] 无编辑器世界"));
			return;
		}

		TMap<FString, int32> IdCounts;
		TArray<FString> MissingIdActors;
		int32 Scanned = 0;

		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* Actor = *It;
			if (!IsValid(Actor))
			{
				continue;
			}

			FTCEntityId EntityId;
			if (const ATCCharacterBase* Character = Cast<ATCCharacterBase>(Actor))
			{
				EntityId = Character->EntityId;
			}
			else if (const ATCInteractableActor* Interactable = Cast<ATCInteractableActor>(Actor))
			{
				EntityId = Interactable->EntityId;
			}
			else
			{
				continue;
			}

			++Scanned;

			if (!EntityId.IsValid())
			{
				MissingIdActors.Add(Actor->GetName());
				continue;
			}

			IdCounts.FindOrAdd(EntityId.ToString())++;
		}

		int32 DuplicateCount = 0;
		for (const TPair<FString, int32>& Pair : IdCounts)
		{
			if (Pair.Value > 1)
			{
				++DuplicateCount;
				UE_LOG(LogTCWorld, Error, TEXT("[EditorAudit] EntityId 重复 %s（%d 次）"), *Pair.Key, Pair.Value);
			}
		}

		for (const FString& ActorName : MissingIdActors)
		{
			UE_LOG(LogTCWorld, Warning, TEXT("[EditorAudit] 实体未配置 EntityId：%s"), *ActorName);
		}

		UE_LOG(LogTCWorld, Log, TEXT("[EditorAudit] 扫描 %d 个实体：重复 ID %d 组，空 ID %d 个。Grid<->NavMesh 覆盖率检查需在 PIE/命令行走网格子系统。"),
			Scanned, DuplicateCount, MissingIdActors.Num());
	}

	FAutoConsoleCommand GTCEditorAuditCommand(
		TEXT("TC.EditorAudit"),
		TEXT("扫描当前编辑器关卡的 EntityId 唯一性与空 ID 实体"),
		FConsoleCommandDelegate::CreateStatic(&RunEditorAudit));
}

class FTheChiBaCityEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		UE_LOG(LogTCWorld, Log, TEXT("[Editor] TheChiBaCityEditor 模块启动（TC.EditorAudit 可用）"));
	}
};

IMPLEMENT_MODULE(FTheChiBaCityEditorModule, TheChiBaCityEditor)
