// Copyright TheChiBaCity. All Rights Reserved.
// 角色卡与职业卡的数据契约（策划可编辑层）。
//
// 设计目标：把"按 EntityId 写死 if/else"的东西全部搬到数据里——六维、熟练技能、装备、
// 初始物资、可用动作集、对话接线、阵营与散标签。代码只保留一份"内置回退"，
// 保证空仓库（没有生成资产）时无头回归仍然可跑。
//
// 两条编辑通道：
//   1) 编辑器：直接改 `/Game/Data/DA_CharacterRoster` / `DA_ClassRoster`（UPrimaryDataAsset）；
//   2) 外部表：改 `Content/Data/DT_Characters.csv` / `DT_Classes.csv`，跑
//      `Scripts/Data/import_character_roster.py` 重新生成资产（CSV 是唯一权威源）。

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TCCoreTypes.h"
#include "TCCharacterRoster.generated.h"

/** 六维（10 为基准；车卡点购最终也落到这里） */
USTRUCT(BlueprintType)
struct TCRPG_API FTCAbilityScores
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Scores") int32 Strength = 10;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Scores") int32 Dexterity = 10;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Scores") int32 Constitution = 10;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Scores") int32 Intelligence = 10;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Scores") int32 Wisdom = 10;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Scores") int32 Charisma = 10;
};

/** 装备栏一项 */
USTRUCT(BlueprintType)
struct TCRPG_API FTCSlotItemEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Loadout") ETCEquipSlot Slot = ETCEquipSlot::None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Loadout") FName ItemId;
};

/** 初始物资一项 */
USTRUCT(BlueprintType)
struct TCRPG_API FTCItemStackEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Loadout") FName ItemId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Loadout") int32 Count = 1;
};

/**
 * 角色卡：一名角色（玩家/队友/敌人）的完整数据。
 * 敌我同表，不存在"敌人没有角色卡"的特化分支。
 */
USTRUCT(BlueprintType)
struct TCRPG_API FTCCharacterCard
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Identity") FName CharacterId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Identity") FString DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Identity") FName ClassId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Identity") FName BackgroundId;
	/** 展示用职业名（如「战士 · 战地侦探」），避免 UI 直接显示 FName */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Identity") FString ClassName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Identity") FString BackgroundName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Identity") FString Summary;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Identity") FString BadgeChar;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Identity") FString FactionTagName;

	/** 小队成员才持有共享背包 Player_Inventory；敌人的物资进自己的容器（阵亡后可搜刮） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Loadout") bool bUsesPartyInventory = false;

	/** 六维：为 false 时沿用 AttributeSet 默认（10），便于只配装备的敌人 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Scores") bool bOverrideAbilityScores = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Scores") FTCAbilityScores AbilityScores;

	/** >0 时直接覆盖 AC；0 表示由装备栏计算（穿甲时优先看这个，避免初始化时序两套结果） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Scores") float ArmorClassOverride = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Loadout") TArray<FTCSlotItemEntry> Equipment;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Loadout") TArray<FTCItemStackEntry> StartingItems;

	/** 可用动作集（顺序即 UI 槽位顺序）。空则回退到内置默认集 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Abilities") TArray<FName> AbilityIds;

	/** 熟练技能（GameplayTag 名，如 `Skill.Insight`） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Skills") TArray<FName> SkillTags;

	/** 额外散标签（如 `Combat.Range.Ranged`），用于 AI 选招与默认攻击方式 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Tags") TArray<FName> LooseTags;

	/** 对话脚本（`/Game/Dialogue/X.X`）；空则不可交谈 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Dialogue") FString DialogueScriptPath;
};

/** 角色名录资产：一张表容纳全部角色卡 */
UCLASS(BlueprintType)
class TCRPG_API UTCCharacterRosterDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Roster")
	TArray<FTCCharacterCard> Characters;
};

/**
 * 职业卡：车卡时选的"职业"，决定六维模板、熟练、初始装备与动作集。
 * 只开放动作集能支撑的职业（战士 / 游荡者 / 牧师），避免出现选了法师却没有法术的空壳。
 */
USTRUCT(BlueprintType)
struct TCRPG_API FTCClassCard
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Class") FName ClassId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Class") FString DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Class") FString Summary;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Class") FString BadgeChar;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Class") int32 HitDieSides = 10;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Class") FTCAbilityScores AbilityScores;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Class") TArray<FName> AbilityIds;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Class") TArray<FName> SkillTags;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Class") TArray<FTCSlotItemEntry> Equipment;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Class") TArray<FTCItemStackEntry> StartingItems;
};

UCLASS(BlueprintType)
class TCRPG_API UTCClassRosterDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Roster")
	TArray<FTCClassCard> Classes;
};
