// Copyright TheChiBaCity. All Rights Reserved.
// 数据驱动资产 Schema（docs/02 §5）。

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/DataTable.h"
#include "GameplayTagContainer.h"
#include "TCCoreTypes.h"
#include "TCDataAssets.generated.h"

class UGameplayAbility;
class UGameplayEffect;

/** DT_Skills 行 */
USTRUCT(BlueprintType)
struct TCRPG_API FTCDTSkillRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName SkillId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FGameplayTag AbilityTag;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FText DisplayName;
	/** DE 式技能人格色（内心旁白配色） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FLinearColor SkillPersonalityColor = FLinearColor::White;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FText InnerVoiceName;
};

/** DT_BaseClasses 行 */
USTRUCT(BlueprintType)
struct TCRPG_API FTCDTBaseClassRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName ClassId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 HitDieSides = 8;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FGameplayTagContainer PrimarySaveTags;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<int32> SpellSlotsByLevel;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FGameplayTagContainer GrantedFeatureTagsByLevel;
};

/** DT_Backgrounds 行 */
USTRUCT(BlueprintType)
struct TCRPG_API FTCDTBackgroundRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName BackgroundId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FGameplayTagContainer GrantedSkillTags;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FGameplayTag BackgroundTag;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> StartingItems;
};

/** 物品数据资产 */
UCLASS(BlueprintType)
class TCRPG_API UTCItemDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Item") FName ItemId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Item") FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Item") FName Category;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Item") float WeightLb = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Item") int32 BaseValueGP = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Item") int32 MaxStack = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Item") FTCDiceExpr WeaponDamage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Item") FGameplayTagContainer WeaponTags;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Item") int32 RangeCells = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Item") int32 ArmorBaseAC = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Item") int32 MaxDexCap = -1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Item") FGameplayTag RequiredToolTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Item") TArray<TSoftClassPtr<UGameplayAbility>> GrantedAbilityClasses;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Item") TSoftClassPtr<UGameplayEffect> EquipStatusGE;
};

/** 能力数据资产 */
UCLASS(BlueprintType)
class TCRPG_API UTCAbilityDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Ability") FName AbilityId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Ability") FGameplayTag AbilityTag;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Ability") TSoftClassPtr<UGameplayAbility> GASAbilityClass;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Ability") FGameplayTag ActionCost;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Ability") int32 SpellLevel = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Ability") bool bAllowOutOfCombat = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Ability") bool bRequiresConcentration = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Ability") int32 RangeCells = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Ability") ETCAoEShape AoEShape = ETCAoEShape::None;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Ability") int32 AoESizeCells = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Ability") FGameplayTag SaveAbilityTag;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Ability") FTCDiceExpr PayloadDice;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Ability") TSoftClassPtr<UGameplayEffect> AppliedStatusGE;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Ability") int32 DefaultRounds = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Ability") ETCTurnTickPhase TickPhase = ETCTurnTickPhase::OnTargetTurnEnd;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Ability") FGameplayTag GameplayCueTag;
};

/** 状态效果数据资产（GE 必须为 Infinite） */
UCLASS(BlueprintType)
class TCRPG_API UTCStatusEffectDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Status") FName StatusId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Status") FGameplayTag ConditionTag;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Status") TSoftClassPtr<UGameplayEffect> GameplayEffectClass;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Status") int32 DefaultRounds = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Status") ETCTurnTickPhase TickPhase = ETCTurnTickPhase::OnTargetTurnEnd;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Status") FGameplayTag SaveAbilityToEnd;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Status") int32 SaveDC = 0;
};
