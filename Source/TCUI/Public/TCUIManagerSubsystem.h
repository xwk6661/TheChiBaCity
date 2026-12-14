// Copyright TheChiBaCity. All Rights Reserved.
// 本地模态栈与 UI ViewModel 中枢：0-Tick 事件驱动，保障对话/背包/角色/日志/搜刮/系统菜单互斥管理。

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "TCCoreTypes.h"
#include "TCDialogueTypes.h"
#include "TCCharacterRoster.h"
#include "TCUIManagerSubsystem.generated.h"

class STCHUDOverlayWidget;
class SWidget;

UENUM(BlueprintType)
enum class ETCModalType : uint8
{
	None,
	Dialogue,
	Inventory,
	CharacterSheet,
	Journal,
	Loot,
	Pause,
	UnitInspect,
	/** 关卡 / 垂直切片通关结算卡（由 WorldEvent.LevelCompleted 打开） */
	LevelComplete,
	/** 战斗全灭失败结算卡（由 CombatEnded 且小队全灭时打开） */
	Defeat,
	/** 开场车卡（关卡开始前选职业/姓名，确认后关闭且不再打开） */
	CharacterCreation
};

/** 通关结算卡 ViewModel：只读快照，由账本事实汇总 */
USTRUCT(BlueprintType)
struct TCUI_API FTCLevelCompleteView
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) FName ExitId;
	UPROPERTY(BlueprintReadOnly) FString Title;
	UPROPERTY(BlueprintReadOnly) FString Subtitle;
	/** 本次通关走的路线（社交 / 战斗 / 潜行巧手），以及途中解锁的分支 */
	UPROPERTY(BlueprintReadOnly) FString RouteLine;
	UPROPERTY(BlueprintReadOnly) TArray<FString> BranchLines;
	UPROPERTY(BlueprintReadOnly) TArray<FString> StatLines;
	UPROPERTY(BlueprintReadOnly) FString FooterHint;
};

/** 战斗全灭结算卡 ViewModel：只读快照，提供读档/重开入口 */
USTRUCT(BlueprintType)
struct TCUI_API FTCDefeatView
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) FString Title;
	UPROPERTY(BlueprintReadOnly) FString Subtitle;
	/** 本次全灭的原因归纳（例如最后阵亡队员 / 战斗地点） */
	UPROPERTY(BlueprintReadOnly) FString ReasonLine;
	UPROPERTY(BlueprintReadOnly) TArray<FString> StatLines;
	/** 最近的自动存档位（1-3）；0 = 无可用自动存档 */
	UPROPERTY(BlueprintReadOnly) int32 LatestAutoSlot = 0;
	/** 最近自动存档的摘要文本（时间 · 地图），无存档时为空 */
	UPROPERTY(BlueprintReadOnly) FString LatestAutoSummary;
	UPROPERTY(BlueprintReadOnly) FString FooterHint;
};

/** 角色状态列表条目（仅渲染用只读快照） */
USTRUCT(BlueprintType)
struct TCUI_API FTCCombatUnitHUDInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") FTCEntityId EntityId;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") int32 PlayerIndex = -1;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") FString DisplayName;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") FString ClassName;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") int32 Level = 1;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") int32 XPIntoLevel = 0;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") int32 XPToNextLevel = 0;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") float Health = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") float MaxHealth = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") float TempHealth = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") int32 ArmorClass = 10;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") float ActionPoints = 1.f;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") float BonusActionPoints = 1.f;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") float ReactionPoints = 1.f;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") int32 SpellSlotLv1 = 0;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") int32 MaxSpellSlotLv1 = 0;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") bool bAlive = true;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") bool bDowned = false;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") bool bIsActiveTurn = false;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") bool bIsCrouched = false;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") bool bIsConcentrating = false;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") TArray<FString> ActiveConditions;
	/** 与 ActiveConditions 同序的规则强调色，供 HUD 状态 pill 着色 */
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") TArray<FLinearColor> ActiveConditionColors;
};

/** 战斗 HUD 视图（纯数据，UI 只读） */
USTRUCT(BlueprintType)
struct TCUI_API FTCCombatHUDView
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") bool bInCombat = false;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") int32 Round = 0;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") FTCEntityId ActiveEntity;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") FTCEntityId ControlledEntity;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") bool bIsCrouched = false;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") int32 ActivePlayerIndex = -1;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") float MovementBudgetUnits = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") float MaxMovementUnits = 60.f;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") float ActionPoints = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") float BonusActionPoints = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") float ReactionPoints = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") int32 SpellSlotLv1 = 0;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") int32 MaxSpellSlotLv1 = 0;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") bool bActiveConcentrating = false;

	/** -1=无结果, 1=胜利, 0=全灭/败北 */
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") int32 LastCombatOutcome = -1;

	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") FString ObjectiveTitle;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") FString ObjectiveHint;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") int32 PartyGoldGP = 0;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") FName SelectedCombatAbilityId;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") FTCCombatHoverPreview HoverPreview;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") int32 PartyLevel = 1;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") int32 PartyXPIntoLevel = 0;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") int32 PartyXPToNextLevel = 0;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") int32 ShortRestCharges = 0;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") int32 MaxShortRestCharges = 2;

	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") TArray<FTCCombatActionDef> HotbarActions;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") TArray<FTCCombatUnitHUDInfo> Units;
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD") TArray<FString> InventoryItems;
};

/** 背包/搜刮条目只读视图 */
USTRUCT(BlueprintType)
struct TCUI_API FTCInventoryEntryVM
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) FName ItemId;
	UPROPERTY(BlueprintReadOnly) int32 Count = 0;
	UPROPERTY(BlueprintReadOnly) FString DisplayName;
	UPROPERTY(BlueprintReadOnly) FString Description;
	UPROPERTY(BlueprintReadOnly) FString IconBadge;
	UPROPERTY(BlueprintReadOnly) ETCItemCategory Category = ETCItemCategory::Misc;
	UPROPERTY(BlueprintReadOnly) ETCEquipSlot EquipSlot = ETCEquipSlot::None;
	UPROPERTY(BlueprintReadOnly) float WeightLb = 0.f;
	UPROPERTY(BlueprintReadOnly) int32 ValueGP = 0;
	UPROPERTY(BlueprintReadOnly) FString StatsSummary;
	UPROPERTY(BlueprintReadOnly) bool bConsumable = false;
	/** 该物品当前穿在当前查看角色的对应槽位上 */
	UPROPERTY(BlueprintReadOnly) bool bEquipped = false;
};

/**
 * 单位观察面板 ViewModel（右键敌人/自己）。
 * 与小队角色卡同源：属性读 ASC、装备读 WorldLedger、状态读回合 GE 登记表，
 * 因此敌人不是"特化实体"，只是同一套数据被另一视角渲染。
 */
USTRUCT(BlueprintType)
struct TCUI_API FTCUnitInspectView
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) FTCEntityId EntityId;
	UPROPERTY(BlueprintReadOnly) FString DisplayName;
	UPROPERTY(BlueprintReadOnly) FString ClassName;
	UPROPERTY(BlueprintReadOnly) FString FactionLabel;
	UPROPERTY(BlueprintReadOnly) FString Summary;
	UPROPERTY(BlueprintReadOnly) float Health = 0.f;
	UPROPERTY(BlueprintReadOnly) float MaxHealth = 0.f;
	UPROPERTY(BlueprintReadOnly) float TempHealth = 0.f;
	UPROPERTY(BlueprintReadOnly) int32 ArmorClass = 10;
	UPROPERTY(BlueprintReadOnly) bool bAlive = true;
	UPROPERTY(BlueprintReadOnly) bool bHostile = false;
	UPROPERTY(BlueprintReadOnly) TArray<FString> AbilityLines;
	UPROPERTY(BlueprintReadOnly) TArray<FString> StatusLines;
	UPROPERTY(BlueprintReadOnly) TArray<FString> EquipmentLines;
	UPROPERTY(BlueprintReadOnly) TArray<FString> InventoryLines;
};

/** 背包与装备界面完整 ViewModel */USTRUCT(BlueprintType)
struct TCUI_API FTCInventoryPanelView
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) FTCEntityId ActiveCharacterId;
	UPROPERTY(BlueprintReadOnly) FString CharacterName;
	UPROPERTY(BlueprintReadOnly) FString ClassName;
	UPROPERTY(BlueprintReadOnly) float Health = 0.f;
	UPROPERTY(BlueprintReadOnly) float MaxHealth = 0.f;
	UPROPERTY(BlueprintReadOnly) int32 ArmorClass = 10;
	UPROPERTY(BlueprintReadOnly) FString WeaponSummary;
	UPROPERTY(BlueprintReadOnly) int32 GoldGP = 0;
	UPROPERTY(BlueprintReadOnly) float CurrentWeightLb = 0.f;
	UPROPERTY(BlueprintReadOnly) float MaxWeightLb = 150.f;
	/** 背包内物品种类总数（不受分类筛选影响，用于底部统计） */
	UPROPERTY(BlueprintReadOnly) int32 TotalItemCount = 0;

	UPROPERTY(BlueprintReadOnly) FName EquippedMainHand;
	UPROPERTY(BlueprintReadOnly) FName EquippedOffHand;
	UPROPERTY(BlueprintReadOnly) FName EquippedArmor;
	UPROPERTY(BlueprintReadOnly) FName EquippedAccessory;

	UPROPERTY(BlueprintReadOnly) TArray<FTCEntityId> PartyMembers;
	UPROPERTY(BlueprintReadOnly) TArray<FTCInventoryEntryVM> Items;
	UPROPERTY(BlueprintReadOnly) FTCInventoryEntryVM SelectedItem;
	UPROPERTY(BlueprintReadOnly) bool bHasSelectedItem = false;
};

/** 技能列表行 */
USTRUCT(BlueprintType)
struct TCUI_API FTCSkillEntryVM
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) FName SkillId;
	UPROPERTY(BlueprintReadOnly) FString DisplayName;
	UPROPERTY(BlueprintReadOnly) FString InnerVoiceName;
	UPROPERTY(BlueprintReadOnly) FLinearColor PersonalityColor = FLinearColor::White;
	UPROPERTY(BlueprintReadOnly) FString AbilityAbbrev;
	UPROPERTY(BlueprintReadOnly) int32 Modifier = 0;
	UPROPERTY(BlueprintReadOnly) int32 PassiveScore = 10;
	UPROPERTY(BlueprintReadOnly) bool bProficient = false;
};

/** 活跃状态效果条目 */
USTRUCT(BlueprintType)
struct TCUI_API FTCActiveEffectVM
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) FName StatusId;
	UPROPERTY(BlueprintReadOnly) FString DisplayName;
	UPROPERTY(BlueprintReadOnly) int32 RemainingRounds = 1;
	UPROPERTY(BlueprintReadOnly) bool bIsConcentration = false;
};

/** 角色属性表 ViewModel */
USTRUCT(BlueprintType)
struct TCUI_API FTCCharacterSheetView
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) FTCEntityId EntityId;
	UPROPERTY(BlueprintReadOnly) FString DisplayName;
	UPROPERTY(BlueprintReadOnly) FString ClassName;
	UPROPERTY(BlueprintReadOnly) int32 Level = 1;
	UPROPERTY(BlueprintReadOnly) int32 XPIntoLevel = 0;
	UPROPERTY(BlueprintReadOnly) int32 XPToNextLevel = 0;
	UPROPERTY(BlueprintReadOnly) int32 TotalXP = 0;
	UPROPERTY(BlueprintReadOnly) FString BackgroundName;
	UPROPERTY(BlueprintReadOnly) FString Summary;

	UPROPERTY(BlueprintReadOnly) int32 Strength = 10;
	UPROPERTY(BlueprintReadOnly) int32 Dexterity = 10;
	UPROPERTY(BlueprintReadOnly) int32 Constitution = 10;
	UPROPERTY(BlueprintReadOnly) int32 Intelligence = 10;
	UPROPERTY(BlueprintReadOnly) int32 Wisdom = 10;
	UPROPERTY(BlueprintReadOnly) int32 Charisma = 10;

	UPROPERTY(BlueprintReadOnly) float Health = 0.f;
	UPROPERTY(BlueprintReadOnly) float MaxHealth = 0.f;
	UPROPERTY(BlueprintReadOnly) float TempHealth = 0.f;
	UPROPERTY(BlueprintReadOnly) int32 ArmorClass = 10;
	UPROPERTY(BlueprintReadOnly) int32 InitiativeBonus = 0;
	UPROPERTY(BlueprintReadOnly) int32 ProficiencyBonus = 2;
	UPROPERTY(BlueprintReadOnly) int32 SpeedFt = 30;
	UPROPERTY(BlueprintReadOnly) int32 SpellSlotLv1 = 0;
	UPROPERTY(BlueprintReadOnly) int32 MaxSpellSlotLv1 = 0;
	UPROPERTY(BlueprintReadOnly) FString WeaponSummary;

	UPROPERTY(BlueprintReadOnly) TArray<FTCEntityId> PartyMembers;
	UPROPERTY(BlueprintReadOnly) TArray<FTCModifierBreakdown> ACBreakdown;
	UPROPERTY(BlueprintReadOnly) TArray<FTCSkillEntryVM> Skills;
	UPROPERTY(BlueprintReadOnly) TArray<FTCActiveEffectVM> ActiveEffects;
	UPROPERTY(BlueprintReadOnly) TArray<FTCCombatActionDef> KnownActions;
};

/** 日志与线索条目 */
USTRUCT(BlueprintType)
struct TCUI_API FTCJournalFactVM
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) FString Title;
	UPROPERTY(BlueprintReadOnly) FString Detail;
	UPROPERTY(BlueprintReadOnly) bool bCompleted = false;
};

/** 任务日志面板 ViewModel */
USTRUCT(BlueprintType)
struct TCUI_API FTCJournalPanelView
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) FString CurrentObjectiveTitle;
	UPROPERTY(BlueprintReadOnly) FString CurrentObjectiveHint;
	UPROPERTY(BlueprintReadOnly) TArray<FTCJournalFactVM> Quests;
	UPROPERTY(BlueprintReadOnly) TArray<FTCJournalFactVM> Clues;
	UPROPERTY(BlueprintReadOnly) TArray<FTCJournalFactVM> NPCRelations;
};

/** 搜刮面板 ViewModel */
USTRUCT(BlueprintType)
struct TCUI_API FTCLootPanelView
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) FName ContainerId;
	UPROPERTY(BlueprintReadOnly) FText Title;
	UPROPERTY(BlueprintReadOnly) TArray<FTCInventoryEntryVM> Items;
};

/** 暂停菜单存档位 ViewModel */
USTRUCT(BlueprintType)
struct TCUI_API FTCSaveSlotVM
{
	GENERATED_BODY()

	/** 手动位从 0 起；自动位 0 起（对应文件 Auto_01 ~ Auto_03） */
	UPROPERTY(BlueprintReadOnly) int32 SlotIndex = 0;
	UPROPERTY(BlueprintReadOnly) bool bIsAuto = false;
	UPROPERTY(BlueprintReadOnly) bool bExists = false;
	UPROPERTY(BlueprintReadOnly) FText Label;
	/** 本地时间 · 地图名；空位显示"— 空 —" */
	UPROPERTY(BlueprintReadOnly) FText InfoText;
	/** 已有存档的位：覆盖 / 删除需要二次确认 */
	UPROPERTY(BlueprintReadOnly) bool bConfirmSave = false;
	UPROPERTY(BlueprintReadOnly) bool bConfirmDelete = false;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FTCOnModalStackChanged, ETCModalType /*Top*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FTCOnUIDialogueChoiceSelected, int32 /*ChoiceIndex*/);
DECLARE_MULTICAST_DELEGATE(FTCOnUIDialogueContinued);
DECLARE_MULTICAST_DELEGATE_OneParam(FTCOnUIDialogueAssistToggled, FName /*AssistId*/);
DECLARE_MULTICAST_DELEGATE(FTCOnUIEndTurnRequested);
DECLARE_MULTICAST_DELEGATE(FTCOnUIShortRestRequested);
DECLARE_MULTICAST_DELEGATE(FTCOnUILongRestRequested);
DECLARE_MULTICAST_DELEGATE_TwoParams(FTCOnUIVerbSelected, FTCEntityId /*TargetId*/, FName /*VerbId*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FTCOnUIPartyMemberSelected, FTCEntityId /*EntityId*/);
DECLARE_MULTICAST_DELEGATE(FTCOnUIActionRequested);
DECLARE_MULTICAST_DELEGATE_OneParam(FTCOnUICombatActionSelected, FName /*AbilityId*/);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FTCOnUIEquipItemRequested, FTCEntityId /*CharId*/, ETCEquipSlot /*Slot*/, FName /*ItemId*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FTCOnUIUnequipSlotRequested, FTCEntityId /*CharId*/, ETCEquipSlot /*Slot*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FTCOnUIUseItemRequested, FTCEntityId /*CharId*/, FName /*ItemId*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FTCOnUICharacterCreationConfirmed, const FTCCharacterCard& /*Card*/);
DECLARE_MULTICAST_DELEGATE(FTCOnUICharacterCreationSkipped);
DECLARE_MULTICAST_DELEGATE_TwoParams(FTCOnUIDropItemRequested, FName /*ItemId*/, int32 /*Count*/);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FTCOnUILootTakeRequested, FName /*ContainerId*/, FName /*ItemId*/, int32 /*Count*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FTCOnUILootAllRequested, FName /*ContainerId*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FTCOnUICancelConcRequested, FTCEntityId /*CharId*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FTCOnUISaveSlotRequested, int32 /*SlotIndex*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FTCOnUILoadSlotRequested, int32 /*SlotIndex*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FTCOnUILoadAutoSlotRequested, int32 /*AutoSlotIndex 1-3*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FTCOnUIDeleteSlotRequested, int32 /*SlotIndex*/);

UCLASS()
class TCUI_API UTCUIManagerSubsystem : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** 挂载 0-Tick Slate HUD（仅非无头本地视口调用） */
	void AttachViewportHUD();
	void DetachViewportHUD();

	bool OpenModal(ETCModalType Type);
	void CloseModal(ETCModalType Type);
	void CloseAllModals();

	/** 右键敌人/自己：打开只读观察面板（敌我同一套数据源） */
	bool OpenUnitInspect(const FTCEntityId& TargetId);

	void CloseUnitInspect() { CloseModal(ETCModalType::UnitInspect); }

	const FTCUnitInspectView& GetUnitInspectView() const { return UnitInspectView; }

	FTCUnitInspectView BuildUnitInspectView(const FTCEntityId& TargetId) const;

	/** 通关结算卡：由账本事实汇总路线与统计（服务端广播 LevelCompleted 后调用） */
	bool OpenLevelComplete(FName ExitId);

	/** 开场车卡面板（只在关卡开始、无角色卡时打开一次） */
	bool OpenCharacterCreation();

	/** 面板确认：把车卡结果广播给 GameMode（真正写目录与补初始化在那边做） */
	void ConfirmCharacterCreation(const FTCCharacterCard& Card);

	/** 面板"沿用默认"：跳过车卡 */
	void SkipCharacterCreation();

	FTCOnUICharacterCreationConfirmed OnCharacterCreationConfirmed;
	FTCOnUICharacterCreationSkipped OnCharacterCreationSkipped;
	void CloseLevelComplete() { CloseModal(ETCModalType::LevelComplete); }
	const FTCLevelCompleteView& GetLevelCompleteView() const { return LevelCompleteView; }

	/** 战斗全灭结算卡：由 CombatEnded 且小队全灭时自动打开，提供读档 / 重开入口 */
	bool OpenDefeat();
	/** 若小队已全灭则打开失败卡；返回是否处于失败卡状态（供控制器在战斗结束时触发） */
	bool MaybeOpenDefeat();
	void CloseDefeat() { CloseModal(ETCModalType::Defeat); }
	const FTCDefeatView& GetDefeatView() const { return DefeatView; }

	/** 失败卡「重新开始本关」：广播给 GameMode 重新加载当前关卡 */
	FTCOnUIActionRequested OnRestartLevelRequested;

	/** 暂停菜单存档位列表：3 个手动位在前、3 个自动存档位在后 */
	TArray<FTCSaveSlotVM> BuildSaveSlotViews() const;

	/**
	 * 存档位操作入口（两段式确认）：空位立即发起；已有存档的位先进入确认态，
	 * 再点一次才真正覆盖 / 删除。暂停菜单关闭即取消确认。
	 */
	void RequestSaveToSlot(int32 SlotIndex);
	void RequestLoadSlot(int32 SlotIndex);
	void RequestLoadAutoSlot(int32 AutoSlotIndex);
	void RequestDeleteSlot(int32 SlotIndex);

	/** 取消全部覆盖 / 删除确认态（面板关闭或切换面板时自动调用） */
	void CancelSaveSlotConfirm()
	{
		PendingSaveConfirmSlot = INDEX_NONE;
		PendingDeleteConfirmSlot = INDEX_NONE;
	}

	/** 状态短名（日志/状态条共用） */
	static FString FormatStatusShortName(FName StatusId);

	/** 把"UI 是否应吞掉世界输入"同步到 L0 输入闸门（模态/动词菜单/对话） */
	void SyncInputBlockers();
	void ToggleModal(ETCModalType Type);
	void HandleEscapePressed();
	ETCModalType GetTopModal() const;

	/**
	 * 是否有"会挡住世界点击"的模态（对话除外）。
	 * 对话是模态栈成员，但它自带交互面板，不能被整屏 scrim 盖住——
	 * 历史上 scrim 只看 `TopModal != None`，结果对话一开整屏点击被吃掉，
	 * 表现为「选项点不动、只能按 Esc 关掉」。
	 */
	bool HasBlockingModal() const;
	bool IsModalOpen(ETCModalType Type) const;
	int32 GetModalDepth() const { return ModalStack.Num(); }
	/** 当前模态打开时刻（FPlatformTime::Seconds）；0 = 无模态。用于 HUD 重建时保持入场动画不重播。 */
	double GetModalOpenedTimeSeconds() const { return ModalOpenedAtSeconds; }

	FTCDialogueClientView GetDialogueView() const;
	void SetReplicatedDialogueView(const FTCDialogueClientView& View);

	FTCCombatHUDView BuildCombatHUDView() const;
	/** HUD 布局用：当前是否处于战斗（避免每帧构造完整战斗视图）。 */
	bool IsCombatActive() const;
	FTCInventoryPanelView BuildInventoryView() const;
	FTCCharacterSheetView BuildCharacterSheetView() const;
	FTCJournalPanelView BuildJournalView() const;
	FTCLootPanelView BuildLootView() const;

	const TArray<FString>& GetRecentEventLogs() const { return RecentEventLogs; }

	/** 屏幕中央浮动提示（战斗操作反馈/结算结果），到期由世界计时器自动清除 */
	void PushToast(const FText& Text, const FLinearColor& Color, float DurationSeconds = 2.6f);
	bool IsToastActive() const { return bToastActive; }
	const FText& GetToastText() const { return ToastText; }
	const FLinearColor& GetToastColor() const { return ToastColor; }
	double GetToastOpenedTimeSeconds() const { return ToastOpenedAtSeconds; }
	float GetToastDurationSeconds() const { return ToastDurationSeconds; }

	/** HUD 与模态交互状态控制 */
	void NotifyHUDStateChanged() { RefreshHUD(); }
	void ToggleInventoryDrawer();
	void ToggleCombatLog();
	void DismissCombatBanner();
	void SetAttackTargetingMode(bool bEnabled);
	void SetSelectedCombatAbility(FName AbilityId);

	void SetInspectedCharacterId(const FTCEntityId& EntityId);
	FTCEntityId GetInspectedCharacterId() const;

	void SetInventoryCategoryFilter(int32 FilterIndex);
	int32 GetInventoryCategoryFilter() const { return InventoryCategoryFilter; }

	void SetSelectedInventoryItem(FName ItemId);
	FName GetSelectedInventoryItem() const { return SelectedInventoryItemId; }

	void SetCharacterSheetTab(int32 TabIndex);
	int32 GetCharacterSheetTab() const { return CharacterSheetTab; }

	void OpenLootModal(FName ContainerId, const FText& Title);

	bool IsInventoryDrawerOpen() const { return IsModalOpen(ETCModalType::Inventory); }
	bool IsCombatLogCollapsed() const { return bCombatLogCollapsed; }
	bool IsAttackTargetingMode() const { return !SelectedCombatAbilityId.IsNone(); }
	FName GetSelectedCombatAbilityId() const { return SelectedCombatAbilityId; }

	/** 多动词交互弹窗控制 */
	void OpenVerbMenu(const FTCEntityId& TargetId, const FText& DisplayTitle, const TArray<FTCAffordanceOption>& Options);
	void CloseVerbMenu();
	void SelectVerbOption(int32 OptionIndex);
	void HandleChoiceHotkey(int32 Index);
	void HandleCombatHotbarHotkey(int32 SlotIndex);

	/** 借机攻击决策提示（复用动词菜单通道，1/2 热键与点击都可作答） */
	void HandleReactionPrompt(bool bOpened, FText MoverName, int32 ReactorCount);

	/** HUD「短休 [G]」按钮入口：广播给 GameMode → PlayerController Server RPC。 */
	void RequestShortRest();

	/** HUD「长休 [H]」按钮入口：广播给 GameMode → PlayerController Server RPC。 */
	void RequestLongRest();

	bool IsVerbMenuOpen() const { return bVerbMenuOpen; }

	const FTCEntityId& GetVerbMenuTargetId() const { return VerbMenuTargetId; }
	const FText& GetVerbMenuTitle() const { return VerbMenuTitle; }
	const TArray<FTCAffordanceOption>& GetVerbMenuOptions() const { return VerbMenuOptions; }

	FTCOnModalStackChanged OnModalStackChanged;
	FTCOnUIDialogueChoiceSelected OnDialogueChoiceSelected;
	FTCOnUIDialogueContinued OnDialogueContinued;
	FTCOnUIDialogueAssistToggled OnDialogueAssistToggled;
	FTCOnUIShortRestRequested OnShortRestRequested;
	FTCOnUILongRestRequested OnLongRestRequested;
	/** 玩家主动离开当前对话（Esc / 顶部按钮）→ 控制器发 Server_EndDialogue */
	FSimpleMulticastDelegate OnDialogueExitRequested;
	FTCOnUIEndTurnRequested OnEndTurnRequested;
	FTCOnUIVerbSelected OnVerbSelected;
	FTCOnUIPartyMemberSelected OnPartyMemberSelected;
	FTCOnUIActionRequested OnAttackActionRequested;
	FTCOnUIActionRequested OnStealthActionRequested;
	FTCOnUIActionRequested OnFocusCameraRequested;
	FTCOnUICombatActionSelected OnCombatActionSelected;
	FTCOnUIEquipItemRequested OnEquipItemRequested;
	FTCOnUIUnequipSlotRequested OnUnequipSlotRequested;
	FTCOnUIUseItemRequested OnUseItemRequested;
	FTCOnUIDropItemRequested OnDropItemRequested;
	FTCOnUILootTakeRequested OnLootTakeRequested;
	FTCOnUILootAllRequested OnLootAllRequested;
	FTCOnUICancelConcRequested OnCancelConcentrationRequested;
	FTCOnUISaveSlotRequested OnSaveSlotRequested;
	FTCOnUILoadSlotRequested OnLoadSlotRequested;
	FTCOnUILoadAutoSlotRequested OnLoadAutoSlotRequested;
	FTCOnUIDeleteSlotRequested OnDeleteSlotRequested;
	FTCOnUIActionRequested OnQuitGameRequested;

private:
	void RefreshHUD();
	void BindWorldEvents();
	void HandleWorldEvent(const FTCWorldEvent& Event);
	FTCInventoryEntryVM MakeItemVM(FName ItemId, int32 Count) const;

	TArray<ETCModalType> ModalStack;
	double ModalOpenedAtSeconds = 0.0;
	double ToastOpenedAtSeconds = 0.0;
	float ToastDurationSeconds = 2.6f;
	FTCDialogueClientView ReplicatedDialogueView;
	TArray<FString> RecentEventLogs;

	/** 当前观察面板快照 */
	FTCUnitInspectView UnitInspectView;

	/** 当前通关结算卡快照 */
	FTCLevelCompleteView LevelCompleteView;

	/** 当前战斗全灭结算卡快照 */
	FTCDefeatView DefeatView;

	/** 等待二次确认的覆盖 / 删除存档位（INDEX_NONE = 无） */
	int32 PendingSaveConfirmSlot = INDEX_NONE;
	int32 PendingDeleteConfirmSlot = INDEX_NONE;

	bool bVerbMenuOpen = false;
	FTCEntityId VerbMenuTargetId;
	FText VerbMenuTitle;
	TArray<FTCAffordanceOption> VerbMenuOptions;

	FName ActiveLootContainerId;
	FText ActiveLootTitle;

	FTCEntityId InspectedCharacterId;
	int32 InventoryCategoryFilter = 0; // 0=全部, 1=武器防具, 2=消耗品, 3=任务工具
	FName SelectedInventoryItemId;
	int32 CharacterSheetTab = 0; // 0=18项技能, 1=能力与法术

	bool bCombatLogCollapsed = false;
	FName SelectedCombatAbilityId;

	bool bToastActive = false;
	FText ToastText;
	FLinearColor ToastColor = FLinearColor::White;
	FTimerHandle ToastTimerHandle;

	int32 LastCombatOutcome = -1;

	TSharedPtr<STCHUDOverlayWidget> HUDWidget;
	TSharedPtr<SWidget> ViewportHostWidget;
};
