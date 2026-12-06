// Copyright TheChiBaCity. All Rights Reserved.
// 运行时物品目录与角色档案：武器/防具/消耗品/任务道具/初始职业背景（docs/02 §5 数据驱动补充）。

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TCCoreTypes.h"
#include "TCCharacterRoster.h"
#include "TCItemCatalog.generated.h"

/** 物品运行时定义 */
USTRUCT(BlueprintType)
struct TCRPG_API FTCItemDef
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) FName ItemId;
	UPROPERTY(BlueprintReadOnly) FString DisplayName;
	UPROPERTY(BlueprintReadOnly) FString Description;
	UPROPERTY(BlueprintReadOnly) FString IconBadge;
	UPROPERTY(BlueprintReadOnly) ETCItemCategory Category = ETCItemCategory::Misc;
	UPROPERTY(BlueprintReadOnly) ETCEquipSlot EquipSlot = ETCEquipSlot::None;
	UPROPERTY(BlueprintReadOnly) float WeightLb = 0.5f;
	UPROPERTY(BlueprintReadOnly) int32 ValueGP = 1;

	// 武器参数
	UPROPERTY(BlueprintReadOnly) FTCDiceExpr WeaponDice;
	UPROPERTY(BlueprintReadOnly) int32 RangeCells = 1;
	UPROPERTY(BlueprintReadOnly) bool bFinesse = false;
	UPROPERTY(BlueprintReadOnly) bool bRanged = false;

	// 防具/盾牌/饰品参数
	UPROPERTY(BlueprintReadOnly) int32 ArmorBaseAC = 0;
	UPROPERTY(BlueprintReadOnly) int32 MaxDexCap = -1;
	UPROPERTY(BlueprintReadOnly) int32 ACBonus = 0;

	// 消耗品参数
	UPROPERTY(BlueprintReadOnly) bool bConsumable = false;
	UPROPERTY(BlueprintReadOnly) FTCDiceExpr HealDice;
	UPROPERTY(BlueprintReadOnly) FName UseAbilityId;
};

/** 角色职业/背景档案 */
USTRUCT(BlueprintType)
struct TCRPG_API FTCCharacterProfile
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) FString DisplayName;
	UPROPERTY(BlueprintReadOnly) FString ClassName;
	UPROPERTY(BlueprintReadOnly) int32 Level = 1;
	UPROPERTY(BlueprintReadOnly) FName BackgroundId;
	UPROPERTY(BlueprintReadOnly) FString BackgroundName;
	UPROPERTY(BlueprintReadOnly) FString Summary;
};

/**
 * 角色种子：档案 + 初始装备的唯一数据源。
 * 敌我共用同一张表（玩家、队友、守卫都在里面），禁止再按 EntityId 写 if/else 分支，
 * 否则敌人就会退化成"没有背包、没有装备、没有角色卡"的特化实体。
 */
struct TCRPG_API FTCCharacterSeed
{
	FName Id;
	FString DisplayName;
	FString ClassName;
	FString BackgroundName;
	FString Summary;
	FString BadgeChar;
	FString FactionTagName;
	TMap<ETCEquipSlot, FName> Equipment;
	/** 仅持有 Player_Inventory 的角色（小队）真正生效，敌人即便配了也只会进自己的容器 */
	TArray<TPair<FName, int32>> StartingItems;
	bool bUsesPartyInventory = false;

	// ---- 以下由角色卡数据填充（CSV → DA_CharacterRoster），空/默认时回退内置行为 ----

	/** 六维覆盖（bHasAbilityScores=false 时沿用 AttributeSet 默认 10） */
	FTCAbilityScores AbilityScores;
	bool bHasAbilityScores = false;

	/** >0 直接覆盖 AC（穿甲时用显式值，避免初始化时序产生两套结果） */
	float ArmorClassOverride = 0.f;

	/** 熟练技能（标签名，如 `Skill.Insight`） */
	TArray<FName> SkillTags;

	/** 额外散标签（如 `Combat.Range.Ranged`） */
	TArray<FName> LooseTags;

	/** 可用动作集；空则回退 `GetActionsForEntity` 的内置分支 */
	TArray<FName> AbilityIds;

	/** 对话脚本路径（空表示不可交谈） */
	FString DialogueScriptPath;
};

UCLASS()
class TCRPG_API UTCItemCatalog : public UObject
{
	GENERATED_BODY()

public:
	static const TArray<FTCItemDef>& GetAllItems();

	static const FTCItemDef* FindItem(FName ItemId);

	static FString GetItemDisplayName(FName ItemId);

	static FTCCharacterProfile GetCharacterProfile(const FTCEntityId& EntityId);

	/** 全部角色种子（含敌方） */
	static const TArray<FTCCharacterSeed>& GetAllCharacterSeeds();

	/** 按 EntityId 查角色种子；未登记返回 nullptr（调用方走通用兜底） */
	static const FTCCharacterSeed* FindCharacterSeed(const FTCEntityId& EntityId);

	/**
	 * 职业卡表（车卡与角色初始化共用）。
	 * 优先读 `/Game/Data/DA_ClassRoster`；资产缺失时返回内置三职业（战士/游荡者/牧师），
	 * 保证没有生成资产的新检出也能车卡、也能跑回归。
	 */
	static const TArray<FTCClassCard>& GetAllClasses();

	static const FTCClassCard* FindClassCard(FName ClassId);

	/** CSV 装备槽名 → 枚举（MainHand/Armor/OffHand/Accessory，大小写不敏感） */
	static ETCEquipSlot ParseEquipSlotName(const FString& InName);

	/** 界面/日志用的简写徽标字；由种子表决定，不再硬编码守卫前缀 */
	static FString GetCharacterBadgeChar(const FTCEntityId& EntityId);

	/**
	 * 由装备栏（护甲/盾牌/饰品）与敏捷调整值计算最终 AC。
	 * @param BaseFallbackAC 未穿护甲时使用的 AC；传 INDEX_NONE 表示天然 AC（10 + 敏捷修正）。
	 */
	static int32 ComputeArmorClassWithEquipment(
		const UObject* WorldContext,
		const FTCEntityId& EntityId,
		int32 DexMod,
		int32 BaseFallbackAC,
		ETCCoverLevel Cover,
		TArray<FTCModifierBreakdown>* OutBreakdown = nullptr);

	/** 解析角色当前武器骰子/射程/灵巧属性（结合装备栏与默认原型） */
	static void ResolveWeaponProfile(
		const UObject* WorldContext,
		const FTCEntityId& EntityId,
		bool bRequestRanged,
		FTCDiceExpr& OutDice,
		int32& OutRangeCells,
		bool& OutFinesse,
		bool& OutRanged,
		FString& OutWeaponName);
};
