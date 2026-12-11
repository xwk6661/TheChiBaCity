// Copyright TheChiBaCity. All Rights Reserved.
// 小队成长与休整：共享经验 / Lv1-5 升级增益 / 短休与长休资源。服务端权威，随存档持久化。

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TCCoreTypes.h"
#include "TCInterfaces.h"
#include "TCProgressionSubsystem.generated.h"

class FJsonObject;

/**
 * 小队共享经验（BG3 口径：队友与主角同一经验池、同时升级）。
 *
 * 经验来源：
 *  - 击杀敌对实体（每次死亡只记一次）
 *  - 首次通过一段对话/环境检定（按 CheckId 去重，白色检定重试不刷经验）
 *  - 任务阶段推进（RewardXP，按 QuestId + StageId 去重）
 *  - 关卡完成
 *
 * 升级增益：生命上限 + (5 + 体质调整值)，熟练加值按 5e 表（Lv5 起 +3），
 * 有法术位的角色每个新等级 +1 个一环法术位（上限 4）。
 *
 * 休整：短休 2 次/长休，各恢复 50% 生命并回满一环法术位；
 * 长休回满生命与法术位，并把短休次数重置为 2（BG3 口径）。
 */
UCLASS()
class TCRPG_API UTCProgressionSubsystem : public UWorldSubsystem, public ITCSaveParticipant
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	static constexpr int32 MaxLevel = 5;
	static constexpr int32 InitialShortRestCharges = 2;
	static constexpr int32 MaxShortRestCharges = 2;

	/** 达到该等级所需的累计经验（Lv1 = 0）。 */
	static int32 GetXPThresholdForLevel(int32 InLevel);

	int32 GetLevel() const { return Level; }
	int32 GetTotalXP() const { return TotalXP; }

	/** 当前等级内的经验（用于进度条）。 */
	int32 GetXPIntoLevel() const;

	/** 距离下一级还需多少经验；满级返回 0。 */
	int32 GetXPToNextLevel() const;

	/** 小队共享等级：所有队员同一等级；非小队实体返回 1。 */
	int32 GetLevelForEntity(const FTCEntityId& EntityId) const;

	/** 发放经验并处理连续升级；Reason 只进日志，便于归因。 */
	void AwardXP(int32 Amount, const FString& Reason);

	int32 GetShortRestCharges() const { return ShortRestCharges; }

	/** 短休：非战斗、队伍存活成员恢复 50% 生命上限并回满一环法术位。 */
	bool RequestShortRest(const FTCEntityId& RequesterId, FText& OutMessage);

	bool CanShortRest(FText& OutReason) const;

	/** 长休：非战斗、全队回满生命与一环法术位，并把短休次数重置为 2。 */
	bool RequestLongRest(const FTCEntityId& RequesterId, FText& OutMessage);

	bool CanLongRest(FText& OutReason) const;

	// ---- ITCSaveParticipant ----
	virtual FName GetSaveParticipantId() const override;
	virtual bool ExportSaveSection(TSharedPtr<FJsonObject>& OutSection) const override;
	virtual bool ImportSaveSection(const TSharedPtr<FJsonObject>& InSection) override;

private:
	void HandleWorldEvent(const FTCWorldEvent& Event);
	void ApplyLevelBenefits(int32 LevelsGained);
	int32 ComputeKillXP(const FTCEntityId& VictimId) const;
	bool IsHostileEntity(const FTCEntityId& EntityId) const;
	bool IsAnyEntityInCombat() const;
	void EmitLevelUpEvent();

	int32 TotalXP = 0;
	int32 Level = 1;
	int32 ShortRestCharges = InitialShortRestCharges;

	/** 已发放经验的检定 / 任务阶段 / 击杀，防止重试或读档重放刷取。 */
	TSet<FName> AwardedCheckIds;
	TSet<FName> AwardedQuestStages;
	TSet<FName> AwardedKillIds;
};
