// Copyright TheChiBaCity. All Rights Reserved.

#include "TCSceneSetupSubsystem.h"
#include "TCLog.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

bool UTCSceneSetupSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}

	const UWorld* World = Cast<UWorld>(Outer);
	return World != nullptr
		&& (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

bool UTCSceneSetupSubsystem::RegisterEntity(AActor* Actor, const FTCEntityId& EntityId)
{
	if (!IsValid(Actor) || !EntityId.IsValid())
	{
		UE_LOG(LogTCWorld, Error, TEXT("[SceneSetup] 非法登记：Actor=%s EntityId=%s"),
			*GetNameSafe(Actor), *EntityId.ToString());
		return false;
	}

	if (TObjectPtr<AActor>* Existing = Entities.Find(EntityId))
	{
		if (Existing->Get() != Actor)
		{
			++DuplicateViolations;
			UE_LOG(LogTCWorld, Error,
				TEXT("[SceneSetup] EntityId 重复：%s 已被 %s 占用，%s 登记被拒（检查 Alt+拖拽 复制后未改 ID）"),
				*EntityId.ToString(), *GetNameSafe(Existing->Get()), *GetNameSafe(Actor));
			return false;
		}
		return true;
	}

	Entities.Add(EntityId, Actor);
	return true;
}

AActor* UTCSceneSetupSubsystem::FindEntity(const FTCEntityId& EntityId) const
{
	const TObjectPtr<AActor>* Found = Entities.Find(EntityId);
	return Found ? Found->Get() : nullptr;
}

AActor* UTCSceneSetupSubsystem::FindOrSpawnEntity(UClass* ActorClass, const FTCEntityId& EntityId, const FTransform& FallbackTransform)
{
	if (AActor* Existing = FindEntity(EntityId))
	{
		return Existing;
	}

	UWorld* World = GetWorld();
	if (!World || !ActorClass)
	{
		return nullptr;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	AActor* Spawned = World->SpawnActor<AActor>(ActorClass, FallbackTransform, Params);
	if (Spawned)
	{
		RegisterEntity(Spawned, EntityId);
		UE_LOG(LogTCWorld, Log, TEXT("[SceneSetup] Find-Or-Spawn 兜底生成 %s (%s)"),
			*EntityId.ToString(), *ActorClass->GetName());
	}
	return Spawned;
}

void UTCSceneSetupSubsystem::LogRegistrySummary() const
{
	UE_LOG(LogTCWorld, Log, TEXT("[SceneSetup] 已登记实体 %d 个，重复 ID 违规 %d 次"),
		Entities.Num(), DuplicateViolations);
}
