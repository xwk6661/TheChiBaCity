// Copyright TheChiBaCity. All Rights Reserved.
// L0 冻结契约：跨模块传输值类型（见 docs/02 §2）。任何字段增删须走契约变更流程。

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "TCCoreTypes.generated.h"

class AActor;

/** 检定优势模式（5e 优势/劣势/正常） */
UENUM(BlueprintType)
enum class ETCAdvantageMode : uint8
{
	Normal UMETA(DisplayName = "Normal"),
	Advantage UMETA(DisplayName = "Advantage"),
	Disadvantage UMETA(DisplayName = "Disadvantage")
};

UENUM(BlueprintType)
enum class ETCDeathSaveResult : uint8
{
	None UMETA(DisplayName = "None"),
	Failure UMETA(DisplayName = "Failure"),
	CriticalFailure UMETA(DisplayName = "Critical Failure"),
	Success UMETA(DisplayName = "Success"),
	Stabilized UMETA(DisplayName = "Stabilized"),
	Revived UMETA(DisplayName = "Revived"),
	Dead UMETA(DisplayName = "Dead")
};

/** 3D 掩体分级 */
UENUM(BlueprintType)
enum class ETCCoverLevel : uint8
{
	None UMETA(DisplayName = "None"),
	Half UMETA(DisplayName = "Half (+2 AC)"),
	ThreeQuarters UMETA(DisplayName = "ThreeQuarters (+5 AC)"),
	Total UMETA(DisplayName = "Total")
};

/** NPC 警戒阶梯 */
UENUM(BlueprintType)
enum class ETCAlertLevel : uint8
{
	Calm UMETA(DisplayName = "Calm"),
	Suspicious UMETA(DisplayName = "Suspicious"),
	Hostile UMETA(DisplayName = "Hostile")
};

/** 回合状态结算相位 */
UENUM(BlueprintType)
enum class ETCTurnTickPhase : uint8
{
	OnRoundStart UMETA(DisplayName = "Round Start"),
	OnSourceTurnStart UMETA(DisplayName = "Source Turn Start"),
	OnTargetTurnStart UMETA(DisplayName = "Target Turn Start"),
	OnSourceTurnEnd UMETA(DisplayName = "Source Turn End"),
	OnTargetTurnEnd UMETA(DisplayName = "Target Turn End")
};

/** 双态空间阶段 */
UENUM(BlueprintType)
enum class ETCCombatPhase : uint8
{
	Exploration UMETA(DisplayName = "Exploration (NavMesh)"),
	TransitioningToCombat UMETA(DisplayName = "Transitioning To Combat"),
	Combat UMETA(DisplayName = "Combat (150cm Grid)"),
	TransitioningToExploration UMETA(DisplayName = "Transitioning To Exploration")
};

/** 检定类型：白色（失败可重试）/ 红色（失败即分支代价） */
UENUM(BlueprintType)
enum class ETCCheckType : uint8
{
	White UMETA(DisplayName = "White"),
	Red UMETA(DisplayName = "Red")
};

/** AoE 形状 */
UENUM(BlueprintType)
enum class ETCAoEShape : uint8
{
	None UMETA(DisplayName = "None"),
	Sphere UMETA(DisplayName = "Sphere"),
	Cone UMETA(DisplayName = "Cone"),
	Line UMETA(DisplayName = "Line"),
	Cube UMETA(DisplayName = "Cube")
};

/** 战斗动作资源消耗类型 */
UENUM(BlueprintType)
enum class ETCActionCostType : uint8
{
	Action UMETA(DisplayName = "Action"),
	BonusAction UMETA(DisplayName = "Bonus Action"),
	Reaction UMETA(DisplayName = "Reaction"),
	Free UMETA(DisplayName = "Free")
};

/** 装备槽位 */
UENUM(BlueprintType)
enum class ETCEquipSlot : uint8
{
	None UMETA(DisplayName = "None"),
	MainHand UMETA(DisplayName = "Main Hand"),
	OffHand UMETA(DisplayName = "Off Hand"),
	Armor UMETA(DisplayName = "Armor"),
	Accessory UMETA(DisplayName = "Accessory")
};

/** 物品分类 */
UENUM(BlueprintType)
enum class ETCItemCategory : uint8
{
	Misc UMETA(DisplayName = "Misc"),
	Weapon UMETA(DisplayName = "Weapon"),
	Armor UMETA(DisplayName = "Armor"),
	Consumable UMETA(DisplayName = "Consumable"),
	Quest UMETA(DisplayName = "Quest"),
	Tool UMETA(DisplayName = "Tool"),
	Currency UMETA(DisplayName = "Currency")
};

/** 全场景与跨存档唯一标识 */
USTRUCT(BlueprintType)
struct TCCORE_API FTCEntityId
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC")
	FName Id;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC")
	FGuid DeterministicGuid;

	FTCEntityId() = default;

	explicit FTCEntityId(FName InId)
		: Id(InId)
	{
	}

	FTCEntityId(FName InId, const FGuid& InGuid)
		: Id(InId)
		, DeterministicGuid(InGuid)
	{
	}

	/** 由稳定字符串生成确定性 Guid（同一 ID 重跑脚本/重开存档 Guid 不变） */
	static FGuid MakeDeterministicGuid(const FString& IdString);

	/** 从字符串构造（Guid 由 ID 确定性推导），Python 烘焙与存档共用的唯一入口 */
	static FTCEntityId FromString(const FString& IdString);

	bool IsValid() const { return !Id.IsNone(); }

	bool operator==(const FTCEntityId& Other) const { return Id == Other.Id; }

	friend uint32 GetTypeHash(const FTCEntityId& Value)
	{
		// FName 的 GetTypeHash 是 friend 函数，只能靠 ADL 找到，禁止加 :: 限定
		return GetTypeHash(Value.Id);
	}

	FString ToString() const { return Id.ToString(); }
};

/** 150cm 稀疏多层网格坐标 */
USTRUCT(BlueprintType)
struct TCCORE_API FTCCellCoord
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC")
	int32 X = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC")
	int32 Y = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC")
	int32 Layer = 0;

	FTCCellCoord() = default;

	FTCCellCoord(int32 InX, int32 InY, int32 InLayer = 0)
		: X(InX)
		, Y(InY)
		, Layer(InLayer)
	{
	}

	static FTCCellCoord Invalid()
	{
		FTCCellCoord Result;
		Result.X = INDEX_NONE;
		Result.Y = INDEX_NONE;
		Result.Layer = INDEX_NONE;
		return Result;
	}

	bool IsValid() const { return Layer >= 0; }

	bool operator==(const FTCCellCoord& Other) const
	{
		return X == Other.X && Y == Other.Y && Layer == Other.Layer;
	}

	friend uint32 GetTypeHash(const FTCCellCoord& Value)
	{
		uint32 Hash = GetTypeHash(Value.X);
		Hash = HashCombine(Hash, GetTypeHash(Value.Y));
		Hash = HashCombine(Hash, GetTypeHash(Value.Layer));
		return Hash;
	}

	FString ToString() const
	{
		return FString::Printf(TEXT("(%d,%d,L%d)"), X, Y, Layer);
	}
};

/** 5e 骰子表达（如 1d8 + 3 Slashing） */
USTRUCT(BlueprintType)
struct TCCORE_API FTCDiceExpr
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC")
	int32 Count = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC")
	int32 Sides = 6;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC")
	int32 FlatBonus = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC")
	FGameplayTag DamageTypeTag;

	int32 GetMinRoll() const { return Count + FlatBonus; }
	int32 GetMaxRoll() const { return Count * Sides + FlatBonus; }

	FString ToString() const
	{
		return FString::Printf(TEXT("%dd%d%+d"), Count, Sides, FlatBonus);
	}
};

/** 检定/AC 加值透明拆解条目（UI Tooltip 与日志共用） */
USTRUCT(BlueprintType)
struct TCCORE_API FTCModifierBreakdown
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC")
	FText SourceLabel;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC")
	int32 DeltaValue = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC")
	bool bGrantsAdvantage = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC")
	bool bGrantsDisadvantage = false;

	FTCModifierBreakdown() = default;

	FTCModifierBreakdown(const FText& InLabel, int32 InDelta)
		: SourceLabel(InLabel)
		, DeltaValue(InDelta)
	{
	}
};

/** 统一检定请求（对话、撬锁、偷窃、验尸、战斗豁免） */
USTRUCT(BlueprintType)
struct TCCORE_API FTCRollRequest
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC")
	FTCEntityId RollerId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC")
	FGameplayTag CheckOrSkillTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC")
	int32 DC = 10;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC")
	ETCAdvantageMode BaseAdvMode = ETCAdvantageMode::Normal;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC")
	TArray<FName> AssistIds;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC")
	FName ContextSeedKey;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC")
	bool bIsDeterministic = true;
};

/** 纯数据掷骰结果（全端只读复制展示） */
USTRUCT(BlueprintType)
struct TCCORE_API FTCRollResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	int32 RawDie1 = 0;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	int32 RawDie2 = 0;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	int32 ChosenDie = 0;

	/** 本次检定实际生效的优势模式（UI 据此显示"2d20 取高/取低"，Normal 时不展示第二骰） */
	UPROPERTY(BlueprintReadOnly, Category = "TC")
	ETCAdvantageMode AppliedAdvMode = ETCAdvantageMode::Normal;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	int32 BonusDieTotal = 0;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	int32 TotalBonus = 0;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	int32 FinalTotal = 0;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	int32 DC = 0;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	bool bSuccess = false;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	bool bCritSuccess = false;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	bool bCritFail = false;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	TArray<FTCModifierBreakdown> Breakdown;
};

/** 物体多动词交互选项 */
USTRUCT(BlueprintType)
struct TCCORE_API FTCAffordanceOption
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC")
	FName VerbId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC")
	FText DisplayLabel;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC")
	FName RequiredToolOrKey;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC")
	FGameplayTag SkillTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC")
	int32 DC = 10;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC")
	bool bEnabled = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC")
	FText DisabledReason;
};

/** GAS 回合状态外挂生命周期索引（关联 FActiveGameplayEffectHandle 由 TCCombat 侧持有） */
USTRUCT(BlueprintType)
struct TCCORE_API FTCTurnEffectSpec
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FGuid InstanceId;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FName StatusId;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FGameplayTag ConditionTag;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FTCEntityId SourceId;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FTCEntityId TargetId;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	int32 RemainingRounds = 1;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	ETCTurnTickPhase TickPhase = ETCTurnTickPhase::OnTargetTurnEnd;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FGameplayTag SaveAbility;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	int32 SaveDC = 0;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	bool bIsConcentration = false;
};

/** Client RPC 与 Combat AI 共同产出的唯一合法行动提案 */
USTRUCT(BlueprintType)
struct TCCORE_API FTCCombatActionProposal
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FTCEntityId ActorId;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FName AbilityId;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FTCCellCoord TargetCell;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FTCEntityId TargetEntityId;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	TArray<FTCCellCoord> PlannedPath;
};

/** NavMesh -> Grid 防穿墙吸格分配结果 */
USTRUCT(BlueprintType)
struct TCCORE_API FTCGridSnapResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FTCEntityId EntityId;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FTCCellCoord AssignedCell;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FVector TargetWorldPos = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	bool bUsedFallback = false;
};

/** 吸格候选（由 TCCombat 按确定性排序后提交） */
USTRUCT(BlueprintType)
struct TCCORE_API FTCSnapCandidate
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FTCEntityId EntityId;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FVector WorldLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	float FootZ = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	float CapsuleHalfHeight = 96.f;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	float CapsuleRadius = 42.f;

	/** 候选所属 Actor：防穿墙扫掠必须忽略自身胶囊，否则 100% 撞到自己 -> 全部退化为兜底格 */
	UPROPERTY()
	TObjectPtr<AActor> OwnerActor = nullptr;
};

/** 同步给发起者与观战客户端的选项视图模型 */
USTRUCT(BlueprintType)
struct TCCORE_API FTCDialogueChoiceVM
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	int32 ChoiceIndex = 0;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FText DisplayText;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	bool bIsSkillCheck = false;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	bool bIsRedCheck = false;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	bool bIsLocked = false;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FText LockReason;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FName SkillId;

	/** 技能人格名（如「读心」「分寸」）与人格色；非技能选项为空 / 金色。 */
	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FString VoiceName;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FLinearColor PersonalityColor = FLinearColor(0.870f, 0.690f, 0.290f, 1.f);

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	int32 DC = 0;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	float SuccessChancePct = 0.f;

	/** SUDS 隐式"继续"边（无文本）：UI 不应渲染成选项卡片，改用「继续」按钮推进 */
	UPROPERTY(BlueprintReadOnly, Category = "TC")
	bool bIsImplicitContinue = false;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	TArray<FTCModifierBreakdown> Breakdown;
};

/** 服务端事件总线结构（驱动任务、UI 日志、自动化断言） */
USTRUCT(BlueprintType)
struct TCCORE_API FTCWorldEvent
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FGameplayTag EventTag;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FTCEntityId InstigatorId;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FTCEntityId TargetId;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FName PayloadName;

	/** 事件附加标识：QuestAdvanced 时 = 刚完成的阶段 ID（用于按阶段去重发奖）。 */
	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FName PayloadDetail;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	int32 PayloadInt = 0;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	int64 TurnOrServerTick = 0;
};

/** 可达格信息 */
USTRUCT(BlueprintType)
struct TCCORE_API FTCReachableCellInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FTCCellCoord Cell;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	int32 CostUnits = 0;
};

/** 寻路过滤条件 */
USTRUCT(BlueprintType)
struct TCCORE_API FTCGridPathFilter
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	TArray<FTCEntityId> IgnoredEntities;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	bool bAllowDifficultTerrain = true;
};

/** 网格寻路结果（含触发借机攻击的威胁离开格） */
USTRUCT(BlueprintType)
struct TCCORE_API FTCGridPathResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	bool bSuccess = false;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	TArray<FTCCellCoord> Path;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	int32 TotalCostUnits = 0;
};

/** 3D 视线与掩体结果 */
USTRUCT(BlueprintType)
struct TCCORE_API FTCVisionResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	bool bHasLineOfSight = false;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	ETCCoverLevel Cover = ETCCoverLevel::None;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	float DistanceCm = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	bool bHighGroundBonus = false;
};

/** 潜行视锥检测结果 */
USTRUCT(BlueprintType)
struct TCCORE_API FTCStealthVisionResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	bool bDetected = false;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	bool bInsideCone = false;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	bool bOccluded = false;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	float DistanceCm = 0.f;
};

/** 网格常量（150cm = 5ft 基准） */
namespace TCGridConstants
{
	/** 单元格边长（cm） */
	static constexpr float CellSizeCm = 150.f;

	/** 层高（cm）：用于 Layer 归类与多层净空判定 */
	static constexpr float LayerHeightCm = 200.f;

	/** 正交步距（5ft = 10 单位） */
	static constexpr int32 StepCostOrthogonal = 10;

	/** 对角步距（15 单位，禁切全阻墙角） */
	static constexpr int32 StepCostDiagonal = 15;

	/** 台阶爬坡附加代价 */
	static constexpr int32 StepCostClimbBonus = 10;

	/** 允许直接跨步的最大高差（cm） */
	static constexpr float MaxStepUpCm = 60.f;

	/** 爬坡/翻越高差上限（cm） */
	static constexpr float MaxClimbCm = 150.f;

	/** 同层吸格允许的最大高差（cm） */
	static constexpr float SnapMaxDeltaZCm = 120.f;

	/** 多层重叠最小净空（cm） */
	static constexpr float MinLayerClearanceCm = 220.f;

	/** 高地命中加值触发高差（cm） */
	static constexpr float HighGroundThresholdCm = 200.f;

	/** 回合默认移动预算（60 单位 = 30ft） */
	static constexpr int32 DefaultMovementBudget = 60;

	/**
	 * 困难地形（泥泞/积水/碎石）步进代价倍率：进入该格消耗双倍移动力（5e 规则）。
	 * 只在"进入"方向翻倍，爬坡附加代价不翻倍；来源是 UTCGridSubsystem::GetNeighbors，
	 * 寻路与可达查询共用同一边权，避免两条路径各算一套。
	 */
	static constexpr int32 DifficultTerrainCostMultiplier = 2;
}

/** 战斗技能/动作目标类型 */
UENUM(BlueprintType)
enum class ETCCombatTargetMode : uint8
{
	Self UMETA(DisplayName = "Self"),
	Hostile UMETA(DisplayName = "Hostile"),
	Ally UMETA(DisplayName = "Ally"),
	AnyUnit UMETA(DisplayName = "Any Unit"),
	CellOrAoE UMETA(DisplayName = "Cell or AoE")
};

/** 数据驱动战斗动作的通用结算族：新增同类动作只改表，不再在回合机里加分支 */
UENUM(BlueprintType)
enum class ETCAbilityExecutionKind : uint8
{
	GasAttack UMETA(DisplayName = "GAS Attack"),
	OpposedSkill UMETA(DisplayName = "Opposed Skill"),
	SavingThrowDamage UMETA(DisplayName = "Saving Throw Damage"),
	Heal UMETA(DisplayName = "Heal"),
	PartyStatus UMETA(DisplayName = "Party Status"),
	ThrownAoE UMETA(DisplayName = "Thrown AoE"),
	SelfHeal UMETA(DisplayName = "Self Heal"),
	SelfStatus UMETA(DisplayName = "Self Status"),
	MovementBoost UMETA(DisplayName = "Movement Boost"),
	Finisher UMETA(DisplayName = "Finisher"),
	SavingThrowStatus UMETA(DisplayName = "Saving Throw Status")
};

/** 豁免 DC 公式：固定值 / 施法属性 / 力量（武技） */
UENUM(BlueprintType)
enum class ETCSaveDCFormula : uint8
{
	Fixed UMETA(DisplayName = "Fixed"),
	Spellcasting UMETA(DisplayName = "Spellcasting"),
	Strength UMETA(DisplayName = "Strength")
};

/** 状态挂载对象 */
UENUM(BlueprintType)
enum class ETCStatusApplyTarget : uint8
{
	None UMETA(DisplayName = "None"),
	Source UMETA(DisplayName = "Source"),
	Target UMETA(DisplayName = "Target"),
	Party UMETA(DisplayName = "Party")
};

/** 表现层效果族：仍由统一 VFX 入口播放，动作数据只声明用哪一族 */
UENUM(BlueprintType)
enum class ETCAbilityVfxStyle : uint8
{
	None UMETA(DisplayName = "None"),
	Impact UMETA(DisplayName = "Impact"),
	RangedBolt UMETA(DisplayName = "Ranged Bolt"),
	FireThrow UMETA(DisplayName = "Fire Throw"),
	PoisonThrow UMETA(DisplayName = "Poison Throw"),
	Radiant UMETA(DisplayName = "Radiant"),
	Heal UMETA(DisplayName = "Heal"),
	Buff UMETA(DisplayName = "Buff"),
	Shove UMETA(DisplayName = "Shove")
};

/** 战斗热键栏动作定义（纯数据，供 TurnManager 校验与 UI 渲染共用） */
USTRUCT(BlueprintType)
struct TCCORE_API FTCCombatActionDef
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FName AbilityId;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FText DisplayName;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FText ShortDescription;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FString IconBadge;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	ETCActionCostType CostType = ETCActionCostType::Action;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	int32 SpellLevel = 0;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	int32 RangeCells = 1;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	int32 AoERadiusCells = 0;

	/** 攻击公式是否按远程武器结算（攻击属性、近身劣势、远程掩体统一读取此字段） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	bool bRangedAttack = false;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	ETCCombatTargetMode TargetMode = ETCCombatTargetMode::Hostile;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	bool bRequiresConcentration = false;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	bool bAllowOutOfCombat = false;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FName RequiredItemId;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FString DamageOrEffectText;

	// ---- 数据驱动结算（新动作优先改 DT_CombatActions.csv，代码只处理通用效果族）----
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	ETCAbilityExecutionKind ExecutionKind = ETCAbilityExecutionKind::GasAttack;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	FTCDiceExpr PayloadDice;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	FTCDiceExpr HealDice;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	bool bAddSpellcastingModifier = false;

	/** 目标豁免属性（SavingThrowDamage / ThrownAoE / 命中附加状态） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	FGameplayTag SaveAbilityTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	ETCSaveDCFormula SaveDCFormula = ETCSaveDCFormula::Spellcasting;

	/** Spellcasting 公式使用的施法属性；空时回退感知 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	FGameplayTag SaveDCAbilityTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	int32 FixedSaveDC = 10;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	bool bHalfDamageOnSave = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	FName AppliedStatusId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	int32 StatusRounds = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	ETCTurnTickPhase StatusTickPhase = ETCTurnTickPhase::OnTargetTurnEnd;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	ETCStatusApplyTarget StatusTarget = ETCStatusApplyTarget::Target;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	bool bIgnoreCover = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	FGameplayTag OpposedAttackerSkill;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	TArray<FGameplayTag> OpposedDefenderSkills;

	// ---- 命中后附加状态（GAS 攻击能力统一消费）----
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	FName HitStatusId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	FGameplayTag HitStatusSaveAbilityTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	ETCSaveDCFormula HitStatusSaveDCFormula = ETCSaveDCFormula::Strength;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	FGameplayTag HitStatusSaveDCAbilityTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	int32 HitStatusFixedSaveDC = 10;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	int32 HitStatusRounds = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	ETCTurnTickPhase HitStatusTickPhase = ETCTurnTickPhase::OnTargetTurnEnd;

	// ---- 表现 / UI ----
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	int32 MovementBonusUnits = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	TArray<FName> AnimationSlots;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	bool bCycleAnimationSlots = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	bool bLegacyMeleeFallback = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	float AnimationRate = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	ETCAbilityVfxStyle VfxStyle = ETCAbilityVfxStyle::None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC")
	FLinearColor AccentColor = FLinearColor(0.72f, 0.55f, 0.19f, 1.f);
};

/** 战斗悬停战术预览（只读快照：目标命中/掩体/高地 OR 路径/借机警告） */
USTRUCT(BlueprintType)
struct TCCORE_API FTCCombatHoverPreview
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	bool bValid = false;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	bool bIsMovePreview = false;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FName AbilityId;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FText ActionTitle;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FTCEntityId TargetEntityId;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FTCCellCoord TargetCell;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	bool bExecutable = false;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FText BlockedReason;

	// ---- 攻击/技能预览 ----
	UPROPERTY(BlueprintReadOnly, Category = "TC")
	int32 TargetAC = 10;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	ETCCoverLevel CoverLevel = ETCCoverLevel::None;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	bool bHighGround = false;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	ETCAdvantageMode AdvantageMode = ETCAdvantageMode::Normal;

	/** 是否为「豁免类」效果（圣火术 / 炸弹等）：此时 HitChancePct 表示目标豁免失败率，而非攻击命中率。 */
	UPROPERTY(BlueprintReadOnly, Category = "TC")
	bool bIsSavingThrow = false;

	/** 豁免 DC（0 = 无固定豁免，如纯 AoE 投掷，UI 显示「范围效果」）。 */
	UPROPERTY(BlueprintReadOnly, Category = "TC")
	int32 SaveDC = 0;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	int32 HitChancePct = 0;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	int32 MinEffect = 0;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	int32 MaxEffect = 0;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	FString EffectDiceText;

	// ---- 移动预览 ----
	UPROPERTY(BlueprintReadOnly, Category = "TC")
	int32 MoveCostUnits = 0;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	int32 RemainingBudgetUnits = 0;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	bool bProvokesOpportunityAttack = false;

	UPROPERTY(BlueprintReadOnly, Category = "TC")
	TArray<FTCModifierBreakdown> Modifiers;
};
