// Copyright TheChiBaCity. All Rights Reserved.
// 场景装配：静态入图 + Find-Or-Spawn（见 docs/04 §2），唯一 EntityId 注册与重复断言。

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TCCoreTypes.h"
#include "TCSceneSetupSubsystem.generated.h"

class AActor;

UCLASS()
class TCWORLD_API UTCSceneSetupSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	/** 登记场景实体；重复 EntityId 记 Error 并计入违规数（不静默覆盖） */
	bool RegisterEntity(AActor* Actor, const FTCEntityId& EntityId);

	AActor* FindEntity(const FTCEntityId& EntityId) const;

	/** 静态实例优先；仅在无头最小世界（无 .umap 静态实例）时动态生成 */
	AActor* FindOrSpawnEntity(UClass* ActorClass, const FTCEntityId& EntityId, const FTransform& FallbackTransform);

	int32 GetRegisteredCount() const { return Entities.Num(); }

	int32 GetDuplicateViolationCount() const { return DuplicateViolations; }

	void LogRegistrySummary() const;

private:
	UPROPERTY()
	TMap<FTCEntityId, TObjectPtr<AActor>> Entities;

	int32 DuplicateViolations = 0;
};
