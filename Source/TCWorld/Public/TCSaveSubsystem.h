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

UCLASS()
class TCWORLD_API UTCSaveSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** 仅 Host/Server 可调用；客户端调用直接失败 */
	bool SaveToSlot(int32 SlotIndex, FString& OutError);

	bool LoadFromSlot(int32 SlotIndex, FString& OutError);

	/** 3 槽 FIFO 滚动自动存档 */
	bool AutoSave(FString& OutError);

	int64 GetSaveSeed() const { return SaveSeed; }

	void SetSaveSeed(int64 InSeed) { SaveSeed = InSeed; }

	void ResetSeedFromClock();

	int32 GetLastLoadedSlot() const { return LastLoadedSlot; }

	static constexpr int32 CurrentSaveVersion = 1;

	static FString MakeSlotPath(int32 SlotIndex);

	static FString MakeAutoSlotPath(int32 SlotIndex);

	/** 供自动化反向用例调用：校验载荷与声明 Checksum 是否一致 */
	static bool VerifyPayloadChecksum(const FString& Payload, const FString& ExpectedChecksum, FString& OutError);

private:
	TArray<UObject*> CollectParticipants() const;

	bool SaveToPath(const FString& PrimaryPath, FString& OutError);

	static FString SerializeParticipants(const TSharedPtr<FJsonObject>& Participants);

	static FString ComputeChecksum(const TSharedPtr<FJsonObject>& Participants);

	int64 SaveSeed = 0;

	int32 AutoSaveCursor = 0;

	int32 LastLoadedSlot = INDEX_NONE;
};
