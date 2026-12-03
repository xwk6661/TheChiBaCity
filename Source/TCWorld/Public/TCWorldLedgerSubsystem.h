// Copyright TheChiBaCity. All Rights Reserved.
// 世界账本：非属性类持久化真相源（事实/任务/警戒/声誉/容器/尸体/检定锁态）。
// 属性与 HP 的唯一权威在 GAS AttributeSet，本账本不重复存血量。

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TCCoreTypes.h"
#include "TCInterfaces.h"
#include "TCWorldLedgerSubsystem.generated.h"

/** 检定账本条目（白色检定的解锁依据） */
USTRUCT(BlueprintType)
struct TCWORLD_API FTCCheckLedgerEntry
{
	GENERATED_BODY()

	UPROPERTY()
	FName CheckId;

	UPROPERTY()
	FTCEntityId EntityId;

	UPROPERTY()
	int32 LastAttemptSkillRank = -1;

	UPROPERTY()
	bool bPassed = false;

	UPROPERTY()
	bool bUnlocked = false;

	UPROPERTY()
	int32 AttemptCount = 0;
};

/** 容器/尸体库存记录 */
USTRUCT(BlueprintType)
struct TCWORLD_API FTCContainerRecord
{
	GENERATED_BODY()

	UPROPERTY()
	TMap<FName, int32> Items;

	UPROPERTY()
	bool bIsCorpse = false;

	UPROPERTY()
	FTCEntityId OwnerEntityId;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FTCOnWorldEventEmitted, const FTCWorldEvent&);

UCLASS()
class TCWORLD_API UTCWorldLedgerSubsystem : public UWorldSubsystem, public ITCWorldLedgerService, public ITCSaveParticipant
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	virtual void Deinitialize() override;

	// ---- ITCWorldLedgerService ----
	virtual void SetFact(FName FactKey, int32 Value) override;
	virtual int32 GetFact(FName FactKey) const override;
	virtual void SetNPCAlertLevel(const FTCEntityId& EntityId, ETCAlertLevel NewLevel) override;
	virtual ETCAlertLevel GetNPCAlertLevel(const FTCEntityId& EntityId) const override;
	virtual void AddPersonaTag(const FTCEntityId& EntityId, FGameplayTag PersonaTag) override;
	virtual void RecordDialogueCheckAttempt(FName CheckId, const FTCEntityId& EntityId, int32 SkillRank, bool bPassed, bool bUnlocked) override;
	virtual bool MoveItem(FName FromContainer, FName ToContainer, FName ItemId, int32 Count) override;
	virtual bool ConvertDeadNPCToCorpse(const FTCEntityId& EntityId) override;
	virtual void AdvanceQuestStage(FName QuestId, FName StageId) override;
	virtual void EmitWorldEvent(const FTCWorldEvent& Event) override;

	// ---- ITCSaveParticipant ----
	virtual FName GetSaveParticipantId() const override;
	virtual bool ExportSaveSection(TSharedPtr<FJsonObject>& OutSection) const override;
	virtual bool ImportSaveSection(const TSharedPtr<FJsonObject>& InSection) override;

	// ---- 查询辅助 ----
	const FTCCheckLedgerEntry* FindCheckEntry(FName CheckId) const;

	bool IsCheckUnlocked(FName CheckId) const;

	FGameplayTagContainer GetPersonaTags(const FTCEntityId& EntityId) const;

	int32 GetItemCount(FName ContainerId, FName ItemId) const;

	const FTCContainerRecord* GetContainer(FName ContainerId) const { return Containers.Find(ContainerId); }

	bool HasCorpse(const FTCEntityId& EntityId) const;

	/** 容器登记（场景装配时由箱子/尸体调用） */
	void RegisterContainer(FName ContainerId, const FTCContainerRecord& Record);

	/** 向已有或新建容器补充物品（掉落/初始物资） */
	void AddItemToContainer(FName ContainerId, FName ItemId, int32 Count);

	/** 将源容器内所有物品一次性转移至目标容器，返回转移种类数 */
	int32 LootAllItems(FName FromContainer, FName ToContainer);

	FTCOnWorldEventEmitted OnWorldEventEmitted;

private:
	UPROPERTY()
	TMap<FName, int32> Facts;

	UPROPERTY()
	TMap<FTCEntityId, ETCAlertLevel> AlertLevels;

	UPROPERTY()
	TMap<FTCEntityId, FGameplayTagContainer> PersonaTags;

	UPROPERTY()
	TMap<FName, FTCCheckLedgerEntry> CheckLedger;

	UPROPERTY()
	TMap<FName, FTCContainerRecord> Containers;

	UPROPERTY()
	TMap<FName, FName> QuestStages;

	UPROPERTY()
	TSet<FTCEntityId> Corpses;
};
