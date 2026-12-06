// Copyright TheChiBaCity. All Rights Reserved.
// 增量原子存档（见 docs/03 §5）：.tmp -> 校验 -> .bak -> 原子替换；Checksum 读时强校验；3 槽滚动自动存档。

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TCCoreTypes.h"
#include "TCSaveSubsystem.generated.h"

class FJsonObject;

/** 存档头（Checksum 覆盖 Participants 的规范化序列化） */
USTRUCT(BlueprintType)
struct TCWORLD_API FTCSaveHeader
{
	GENERATED_BODY()

	UPROPERTY()
	int32 SaveVersion = 1;

	UPROPERTY()
	FString Checksum;

	UPROPERTY()
	FString SaveSeed;

	UPROPERTY()
	FString Timestamp;

	UPROPERTY()
	FString MapName;
};

/** 存档位摘要（暂停菜单展示用）：只读 Header，不回灌任何状态 */
USTRUCT(BlueprintType)
struct TCWORLD_API FTCSaveSlotInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	bool bExists = false;

	/** 存档头里的 ISO-8601 时间戳原文（FDateTime::Now，本地时间） */
	UPROPERTY(BlueprintReadOnly)
	FString Timestamp;

	UPROPERTY(BlueprintReadOnly)
	FString MapName;

	/** 存在 .bak 备份（主档损坏时读档可回退） */
	UPROPERTY(BlueprintReadOnly)
	bool bHasBackup = false;
};

UCLASS()
class TCWORLD_API UTCSaveSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** 仅 Host/Server 可调用；客户端调用直接失败 */
	bool SaveToSlot(int32 SlotIndex, FString& OutError);

	bool LoadFromSlot(int32 SlotIndex, FString& OutError);

	/** 读取自动存档位（1 ~ AutoSlotCount）：与手动位同一套校验与回灌流程 */
	bool LoadFromAutoSlot(int32 AutoSlotIndex, FString& OutError);

	/**
	 * 3 槽 FIFO 滚动自动存档。
	 * MinIntervalSeconds > 0 时距上一次自动存档不足该间隔直接跳过（返回 false，OutError 说明原因）：
	 * 通关结算、任务推进等多个检查点挤在一起时只落一档。无论走哪个入口写入，都会刷新冷却计时。
	 */
	bool AutoSave(FString& OutError, float MinIntervalSeconds = 0.f);

	/** 距上一次自动存档是否还不足 MinIntervalSeconds（从未写过则为 false） */
	bool IsAutoSaveOnCooldown(float MinIntervalSeconds) const;

	/** 清除自动存档冷却（回归用例 / 新关卡开始时调用） */
	void ResetAutoSaveCooldown() { LastAutoSaveTime = -1.f; }

	int64 GetSaveSeed() const { return SaveSeed; }

	void SetSaveSeed(int64 InSeed) { SaveSeed = InSeed; }

	void ResetSeedFromClock();

	/** 最近一次读入的位：手动位为 0 起；自动位记为负数（-1 = Auto_01）；未读过为 INDEX_NONE */
	int32 GetLastLoadedSlot() const { return LastLoadedSlot; }

	static constexpr int32 CurrentSaveVersion = 1;

	/** 暂停菜单提供的手动存档位数（文件名 TC_Slot_00 ~ 02） */
	static constexpr int32 ManualSlotCount = 3;

	/** 滚动自动存档位数（文件名 TC_Auto_01 ~ 03） */
	static constexpr int32 AutoSlotCount = 3;

	static FString MakeSlotPath(int32 SlotIndex);

	static FString MakeAutoSlotPath(int32 SlotIndex);

	/** 存档根目录；带 -TCRunRegression 启动时重定向到 SaveGames_Regression（回归不碰玩家真实存档） */
	static FString GetSaveRootDir();

	/** 手动位（0 ~ ManualSlotCount-1）/ 自动位（1 ~ AutoSlotCount）的摘要；文件缺失或不可读时 bExists=false */
	static FTCSaveSlotInfo GetManualSlotInfo(int32 SlotIndex);
	static FTCSaveSlotInfo GetAutoSlotInfo(int32 AutoSlotIndex);

	/** 删除手动存档位的主档与备份；越界返回 false */
	static bool DeleteManualSlot(int32 SlotIndex);

	/** 供自动化反向用例调用：校验载荷与声明 Checksum 是否一致 */
	static bool VerifyPayloadChecksum(const FString& Payload, const FString& ExpectedChecksum, FString& OutError);

private:
	TArray<UObject*> CollectParticipants() const;

	bool SaveToPath(const FString& PrimaryPath, FString& OutError);

	/** 主档与 .bak 依次校验后回灌；SlotId 只用于 LastLoadedSlot / SaveLoaded 事件载荷 */
	bool LoadFromPath(const FString& PrimaryPath, int32 SlotId, FString& OutError);

	static FTCSaveSlotInfo ReadSlotInfo(const FString& PrimaryPath);

	static FString SerializeParticipants(const TSharedPtr<FJsonObject>& Participants);

	static FString ComputeChecksum(const TSharedPtr<FJsonObject>& Participants);

	int64 SaveSeed = 0;

	int32 AutoSaveCursor = 0;

	/** 最近一次自动存档写入成功时的世界时间（秒）；-1 = 本次进程还没写过 */
	float LastAutoSaveTime = -1.f;

	int32 LastLoadedSlot = INDEX_NONE;
};
