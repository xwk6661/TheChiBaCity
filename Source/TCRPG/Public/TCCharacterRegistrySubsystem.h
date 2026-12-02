// Copyright TheChiBaCity. All Rights Reserved.
// 实体 -> ASC 索引：EntityId 是跨系统唯一键，本注册表把 Actor 与 GAS 权威源对上号，
// 同时承担 TCRPG 侧的存档分片（PartyAndEntities 属性基值与技能熟练）。

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TCCoreTypes.h"
#include "TCInterfaces.h"
#include "TCCharacterRegistrySubsystem.generated.h"

class UTCAbilitySystemComponent;
class UTCAttributeSet;

UCLASS()
class TCRPG_API UTCCharacterRegistrySubsystem : public UWorldSubsystem, public ITCSaveParticipant
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	bool RegisterCharacter(AActor* Actor, const FTCEntityId& EntityId);

	void UnregisterCharacter(const FTCEntityId& EntityId);

	AActor* FindCharacter(const FTCEntityId& EntityId) const;

	UTCAbilitySystemComponent* FindAbilitySystem(const FTCEntityId& EntityId) const;

	UTCAttributeSet* FindAttributeSet(const FTCEntityId& EntityId) const;

	TArray<FTCEntityId> GetAllEntityIds() const;

	int32 GetRegisteredCount() const { return Characters.Num(); }

	// ---- ITCSaveParticipant ----
	virtual FName GetSaveParticipantId() const override;
	virtual bool ExportSaveSection(TSharedPtr<FJsonObject>& OutSection) const override;
	virtual bool ImportSaveSection(const TSharedPtr<FJsonObject>& InSection) override;

private:
	UPROPERTY()
	TMap<FTCEntityId, TObjectPtr<AActor>> Characters;
};
