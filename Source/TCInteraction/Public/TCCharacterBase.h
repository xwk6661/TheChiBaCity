// Copyright TheChiBaCity. All Rights Reserved.
// 角色基座：ASC + AttributeSet 唯一权威，等距俯视相机，ITCCombatant 实现。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AbilitySystemInterface.h"
#include "TCCoreTypes.h"
#include "TCInterfaces.h"
#include "TCCharacterBase.generated.h"

class UTCAbilitySystemComponent;
class UTCAttributeSet;
class USpringArmComponent;
class UCameraComponent;
class UStaticMeshComponent;
class UAnimInstance;
class UAnimMontage;
class UWidgetComponent;
class SVerticalBox;
struct FOnAttributeChangeData;

UCLASS()
class TCINTERACTION_API ATCCharacterBase : public ACharacter, public IAbilitySystemInterface, public ITCCombatant, public ITCInteractable
{
	GENERATED_BODY()

public:
	ATCCharacterBase();

	/**
	 * 外观档案：一套骨骼网格 + 配套动画资产（全量来自 /Game/Characters/Mixamo 导入管线）。
	 * 解析顺序：EntityId（守卫/队友）→ 车卡职业卡 ClassId（玩家主控）→ 默认 Manny。
	 * 所有路径都带"资产缺失回退默认"，保证旧工程/无头回归永不因缺资产断链。
	 */
	struct FTCVisualProfile
	{
		FName Key;
		const TCHAR* MeshPath;
		const TCHAR* AnimBPPath;
		const TCHAR* CrouchAnimBPPath;
		const TCHAR* AttackAnims[4];
		const TCHAR* HitReactAnims[3];
		const TCHAR* DeathAnimPath;
		const TCHAR* ToCrouchAnimPath;
		const TCHAR* FromCrouchAnimPath;
	};

	static const FTCVisualProfile& ResolveVisualProfile(const FName& VisualKey);
	FName ResolveVisualKey() const;

	virtual void BeginPlay() override;

	virtual void OnConstruction(const FTransform& Transform) override;

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void PossessedBy(AController* NewController) override;

	virtual void OnRep_Controller() override;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// ---- IAbilitySystemInterface ----
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	// ---- ITCCombatant ----
	virtual FTCEntityId GetEntityId() const override { return EntityId; }
	virtual int32 GetInitiativeBonus() const override;
	virtual bool IsCombatAlive() const override;
	virtual bool IsDowned() const override;
	virtual ETCDeathSaveResult RollDeathSave() override;
	virtual int32 GetDeathSaveFailures() const override { return DeathSaveFailures; }
	virtual bool IsDeathSaveStable() const override { return bDeathSaveStable; }
	virtual ETCDeathSaveResult ApplyFinishingBlow(int32 FailureCount) override;
	virtual FGameplayTag GetFactionTag() const override { return FactionTag; }
	virtual int32 GetAssignedPlayerIndex() const override { return AssignedPlayerIndex; }

	// ---- ITCInteractable ----
	virtual TArray<FTCAffordanceOption> GetAffordanceOptions(const FTCEntityId& InteractorId) const override;
	virtual bool Server_ExecuteAffordance(const FTCEntityId& InteractorId, FName VerbId) override;

	/** 可选对话脚本路径（如 /Game/Dialogue/D_VS_GateGuard.D_VS_GateGuard） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Dialogue")
	FString DialogueScriptPath;

	UFUNCTION(BlueprintPure, Category = "TC|Character")
	UTCAttributeSet* GetAttributeSet() const { return AttributeSet; }

	UFUNCTION(BlueprintPure, Category = "TC|Character")
	UTCAbilitySystemComponent* GetTCAbilitySystem() const { return AbilitySystemComponent; }

	/** 死亡分流：转为可搜刮尸体容器（由 TCWorld 账本记账） */
	UFUNCTION(BlueprintCallable, Category = "TC|Character")
	void HandleDeath();

	/**
	 * 倒地濒死（仅小队成员）：HP 归零后转入昏迷，不立即阵亡。
	 * 可在自身回合掷死亡豁免（3 成功→稳定 / 3 失败→阵亡 / 自然 20→以 1 HP 苏醒），或被治疗救起。
	 */
	UFUNCTION(BlueprintCallable, Category = "TC|Character")
	void EnterDowned();

	UFUNCTION(BlueprintPure, Category = "TC|Character")
	int32 GetDeathSaveSuccesses() const { return DeathSaveSuccesses; }

	/**
	 * 潜行/蹲伏姿态切换（参考 CausalWorld：胶囊蹲伏 + 切换 ABP_Crouch + 过渡蒙太奇）。
	 * 仅 Server 调用；姿态在过渡期间锁定移动速度，避免"边起身边漂移"。
	 */
	UFUNCTION(BlueprintCallable, Category = "TC|Stealth")
	void SetStealthMode(bool bEnable);

	UFUNCTION(BlueprintPure, Category = "TC|Stealth")
	bool IsStealthMode() const { return bIsStealthMode; }

	UFUNCTION(BlueprintPure, Category = "TC|Stealth")
	bool IsStanceTransitioning() const { return bIsStanceTransitioning; }

	/** 编辑器/烘焙脚本入口：由稳定字符串写入 EntityId 与确定性 Guid */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "TC|Identity")
	void SetEntityIdFromString(const FString& InId);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "TC|Identity")
	FTCEntityId EntityId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "TC|Identity")
	FGameplayTag FactionTag;

	/** -1 = AI/中立 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "TC|Identity")
	int32 AssignedPlayerIndex = -1;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TC|Character")
	TObjectPtr<UTCAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY()
	TObjectPtr<UTCAttributeSet> AttributeSet;

	/** 白盒占位体（M2 无骨骼网格时用于确认站位/吸格/遮挡，接入正式美术后移除） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TC|Character")
	TObjectPtr<UStaticMeshComponent> PlaceholderMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TC|Camera")
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TC|Camera")
	TObjectPtr<UCameraComponent> TopDownCamera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TC|UI")
	TObjectPtr<UWidgetComponent> OverheadPlateComponent;

	/** 事件驱动刷新头顶血条/状态条（0-Tick，无头/探针模式下跳过创建） */
	void RefreshOverheadPlate();

	/** 战斗沿格移动的行走蒙太奇（本组件用 SetActorLocation 驱动位移，ABP locomotion 不会自动播） */
	UFUNCTION()
	void HandleCombatMoveAnim(bool bMoving);

	// ---- Mixamo 统一动画槽位（/Game/Characters/Mixamo/<Key>/Anims/<Key>_TC_<Slot>） ----

	/** 解析当前外观的某个动画槽位（资产缺失返回 nullptr；Default 档案不使用 Mixamo 槽位） */
	UAnimSequence* LoadAnimSlot(FName Slot) const;

	/** 当前外观是否有完整的 Mixamo 动画库（决定走新状态机还是旧 Manny 回退） */
	bool HasMixamoAnimBank() const;

	/**
	 * 播放一个 Mixamo 槽位动画。
	 * @param bLoop          循环播放（Idle/Walk 等移动态）
	 * @param bHoldLastFrame 定格在最后一帧（死亡），走单节点播放
	 * @return 创建的动态蒙太奇（bHoldLastFrame 或资产缺失时为 nullptr）
	 */
	UAnimMontage* PlayAnimSlot(FName Slot, float PlayRate = 1.f, bool bLoop = false, bool bHoldLastFrame = false);

	/** 攻击动作轮换序号：连续攻击不再永远同一个空手直拳 */
	int32 AttackAnimCycle = 0;

	/** 已应用的外观档案 Key（Default / Fighter / Rogue / Cleric / GuardCaptain / GuardCrossbow） */
	FName ActiveVisualKey;

	/** 当前战斗行走蒙太奇 */
	UPROPERTY()
	TObjectPtr<UAnimMontage> CombatMoveMontage;

	bool bCombatMoveAnimActive = false;

	/** 当前移动循环蒙太奇（Mixamo 状态机） */
	UPROPERTY()
	TObjectPtr<UAnimMontage> LocomotionMontage;

	/** 当前一次性动作蒙太奇（攻击/施法/受击）；播放期间不切移动循环 */
	UPROPERTY()
	TObjectPtr<UAnimMontage> ActionMontage;

	/** 当前循环槽位名，避免每帧重播 */
	FName CurrentLocomotionSlot;

	/** 0.1s 心跳，替代 Actor Tick（角色基类保持 0-Tick） */
	FTimerHandle AnimStateTimer;

	/** 当前外观有完整 Mixamo 动画库（否则走旧 Manny ABP/资产回退） */
	bool bMixamoAnimBank = false;

	/** 近战三连击轮换序号（Mixamo 槽位） */
	int32 MixamoMeleeCycle = 0;

	/** 死亡动画已接管表现（阻止移动循环覆盖尸体姿态） */
	bool bDeadAnimState = false;

	/** 倒地濒死：死亡豁免进度（仅小队成员有意义） */
	UPROPERTY(Replicated)
	int32 DeathSaveSuccesses = 0;

	UPROPERTY(Replicated)
	int32 DeathSaveFailures = 0;

	UPROPERTY(Replicated)
	bool bDeathSaveStable = false;

	/** 每次掷死亡豁免递增，参与确定性骰面派生（同档同序可复现） */
	int32 DeathSaveRollIndex = 0;

	/**
	 * 禁用动画根运动（幂等）。
	 * 本项目的位移一律由代码驱动（NavMesh / 战斗沿格移动），蒙太奇里的根运动位移会让胶囊
	 * 脱离格心、造成"人物实体与格子错位"，因此任何动画播放入口都先调用它。
	 */
	void DisableAnimRootMotion();

	/** 倒地/起身表现（由 State.Prone 标签变化驱动，敌我通用） */
	void ApplyKnockedDownPose(bool bKnockedDown);

	bool IsKnockedDown() const { return bKnockedDownVisual; }

	/** 根据当前装备栏（护甲/盾牌/饰品）重算并同步 AttributeSet::ArmorClass */
	void SyncArmorClassFromEquipment();

	/** 低多边形武器挂件：按装备主手/副手把代理网格挂到 Mixamo 手骨（无武器资产时的占位） */
	void RefreshWeaponVisuals();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TC|Weapon")
	TObjectPtr<UStaticMeshComponent> MainHandProp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TC|Weapon")
	TObjectPtr<UStaticMeshComponent> OffHandProp;

protected:
	/** 生成时灌入 5e 属性基值（M2 由 DataTable 驱动） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Character")
	int32 BaseStrength = 10;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Character")
	int32 BaseDexterity = 10;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Character")
	int32 BaseConstitution = 10;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Character")
	int32 BaseIntelligence = 10;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Character")
	int32 BaseWisdom = 10;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Character")
	int32 BaseCharisma = 10;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Character")
	float BaseWalkSpeed = 300.f;

	/** 车卡期间延后初始化（等玩家选定职业后再补属性与装备） */
	bool bInitDeferred = false;

	/** 根据 EntityId/职业绑定外观档案（Mesh + ABP + 战斗动画），资产缺失时回退默认 Manny */
	UFUNCTION(BlueprintCallable, Category = "TC|Character")
	void ApplyCharacterVisuals();

	/** 播放攻击/受击/死亡动作（缺骨骼资产时安全跳过） */
	void PlayCombatAnimAsset(const TCHAR* AssetPath, bool bFreezeFinalPose = false);

	/** 状态机心跳：按速度/姿态/战斗态选移动动画并循环播放（仅 Mixamo 档案） */
	void TickAnimState();

	/** 重算并切换移动循环动画（bForce=true 时即使槽位相同也重播） */
	void RefreshLocomotionAnim(bool bForce = false);

	/** 根据局部速度/战斗态/潜行态选择移动槽位 */
	FName ResolveLocomotionSlot(float Speed2D, const FVector& LocalVelocity, bool bCombat, bool bCrouched, bool bRanged) const;

	/** 动作蒙太奇结束/被中断：清空动作态并恢复移动循环 */
	UFUNCTION()
	void HandleActionMontageEnded(UAnimMontage* Montage, bool bInterrupted);

	/** 回合机广播的动作已受理：按 AbilityId 选播攻击/施法/投掷/闪避动画 */
	void HandleCombatActionPerformed(FTCEntityId ActorId, FName AbilityId);

	/** 绑定当前 AnimInstance 的蒙太奇结束回调（换模型后需重绑） */
	void BindAnimInstanceEvents();

	/** 当前 AnimInstance（Mesh 为空时返回 nullptr） */
	UAnimInstance* GetAnimInstanceForPlayback() const;

	/** 按潜行状态切换移动动画蓝图（站立 ABP_Unarmed <-> 蹲伏 ABP_Crouch） */
	void UpdateLocomotionAnimInstance();

	/** 播放起身/下蹲过渡蒙太奇（0.5s 左右，过渡期锁速） */
	void PlayStanceTransition(bool bToCrouch);

	/** 潜行状态（Server 权威；复制给客户端用于 UI 与动画） */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "TC|Stealth")
	bool bIsStealthMode = false;

	/** 起身/下蹲过渡中：期间锁定水平输入，杜绝"蹲着滑行" */
	UPROPERTY(BlueprintReadOnly, Category = "TC|Stealth")
	bool bIsStanceTransitioning = false;

	/** 站立默认移动动画蓝图（BeginPlay 缓存，用于退出潜行时还原） */
	UPROPERTY()
	TSubclassOf<UAnimInstance> DefaultLocomotionAnimClass;

	/** 蹲伏移动动画蓝图（首次进入潜行时懒加载） */
	UPROPERTY()
	TSubclassOf<UAnimInstance> CrouchLocomotionAnimClass;

	FTimerHandle StanceTransitionTimer;

	/** 倒地表现状态：记录站立时的网格相对变换用于还原 */
	bool bKnockedDownVisual = false;

	FRotator StandingMeshRelRotation = FRotator::ZeroRotator;

	FVector StandingMeshRelLocation = FVector::ZeroVector;

	/** State.Prone 标签变化回调（挂载 = 倒地，解除 = 起身） */
	void HandleProneTagChanged(FGameplayTag Tag, int32 NewCount);

	/** State.Dead 标签变化回调（挂载 = 死亡表现，解除 = 复活 / 读档回滚） */
	void HandleDeadTagChanged(FGameplayTag Tag, int32 NewCount);

	/** State.Unconscious 标签变化回调（挂载 = 倒地昏迷表现，解除 = 被救起站立） */
	void HandleUnconsciousTagChanged(FGameplayTag Tag, int32 NewCount);

	/**
	 * 应用或解除死亡状态（移动、胶囊碰撞、动画表现）。
	 * 账本侧的尸体转换与掉落仍只由 HandleDeath 执行一次，这里不做，避免读档回滚时重复发放掉落。
	 */
	void ApplyDeadState(bool bDead);

	/** 生命/临时生命/上限变化（伤害、治疗、复活都走这里）→ 刷新头顶铭牌 */
	void HandleHealthAttributeChanged(const FOnAttributeChangeData& Data);

	FDelegateHandle ProneTagDelegateHandle;

	FDelegateHandle DeadTagDelegateHandle;

	FDelegateHandle UnconsciousTagDelegateHandle;

	TSharedPtr<SVerticalBox> OverheadPlateBox;

	void InitOverheadPlate();
	void InitStarterEquipmentAndInventory();

	/** 注册进 Registry / SceneSetup（BeginPlay 自动执行） */
	virtual void RegisterWithSubsystems();

	void ApplyBaseAttributes();

public:
	/** 车卡流程：角色是否被延后初始化（等开场面板选定职业） */
	bool IsInitDeferred() const { return bInitDeferred; }

	/** 车卡确认（或跳过）后补做属性与装备初始化 */
	void FinalizeDeferredInitialization();
};
