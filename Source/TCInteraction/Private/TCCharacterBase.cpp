// Copyright TheChiBaCity. All Rights Reserved.

#include "TCCharacterBase.h"
#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCSceneSetupSubsystem.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCDialogueManagerSubsystem.h"
#include "TCTurnManagerSubsystem.h"
#include "TCGameplayAbility_Attack.h"
#include "TCCombatActionCatalog.h"
#include "TCInteractableActor.h"
#include "TCCharacterCreationSubsystem.h"
#include "TCItemCatalog.h"
#include "TCRuleResolver.h"
#include "TCServiceRegistry.h"
#include "TCGameplayTags.h"
#include "TCDeterministicRandom.h"
#include "TCSaveSubsystem.h"
#include "TCLog.h"
#include "TCCombatEffectActor.h"
#include "TCFloatingCombatText.h"
#include "TCCombatMovementComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimEnums.h"
#include "GameplayEffectTypes.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Styling/AppStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "Net/UnrealNetwork.h"
#include "Engine/World.h"

// ============================================================================
// 外观档案（2026-12-06 全量换装）：五个 Mixamo 角色替代 UE Manny/Quinn。
// 资产由 Scripts/Assets/{import_characters,retarget_anims}.py 导入与重定向：
//   /Game/Characters/Mixamo/<Key>/...（网格）与 .../<Key>/Anims/<Key>_（动画/ABP）。
// 每个档案都可独立回退到默认 Manny：缺资产时只影响观感，不影响逻辑与回归。
// ============================================================================
namespace
{
	const TCHAR* DefaultMeshPath = TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple");
	const TCHAR* DefaultABPPath = TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed.ABP_Unarmed");
	const TCHAR* DefaultCrouchABPPath = TEXT("/Game/Combat/Animations/Crouch/ABP_Crouch.ABP_Crouch");
	const TCHAR* DefaultAttackAnims[4] = {
		TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_01.MM_Attack_01"),
		TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_02.MM_Attack_02"),
		TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_03.MM_Attack_03"),
		TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Attack/MM_ChargedAttack.MM_ChargedAttack"),
	};
	const TCHAR* DefaultHitReactAnims[3] = {
		TEXT("/Game/Characters/Mannequins/Anims/Rifle/HitReact/MM_HitReact_Front_Lgt_01.MM_HitReact_Front_Lgt_01"),
		TEXT("/Game/Characters/Mannequins/Anims/Rifle/HitReact/MM_HitReact_Front_Med_01.MM_HitReact_Front_Med_01"),
		TEXT("/Game/Characters/Mannequins/Anims/Rifle/HitReact/MM_HitReact_Front_Hvy_01.MM_HitReact_Front_Hvy_01"),
	};
	const TCHAR* DefaultDeathAnimPath = TEXT("/Game/Characters/Mannequins/Anims/Death/MM_Death_Front_01.MM_Death_Front_01");
	const TCHAR* DefaultToCrouchAnimPath = TEXT("/Game/Combat/Animations/Crouch/MM_Standing_To_Crouch.MM_Standing_To_Crouch");
	const TCHAR* DefaultFromCrouchAnimPath = TEXT("/Game/Combat/Animations/Crouch/MM_Crouch_To_Stand.MM_Crouch_To_Stand");

	/** 生成一份外观档案（Key 会写进结构，便于日志排查；FName 非字面量类型，不能 constexpr） */
	ATCCharacterBase::FTCVisualProfile MakeProfile(
		FName InKey,
		const TCHAR* Mesh,
		const TCHAR* ABP,
		const TCHAR* CrouchABP,
		const TCHAR* Atk1, const TCHAR* Atk2, const TCHAR* Atk3, const TCHAR* Atk4,
		const TCHAR* HitLgt, const TCHAR* HitMed, const TCHAR* HitHvy,
		const TCHAR* Death, const TCHAR* ToCrouch, const TCHAR* FromCrouch)
	{
		return ATCCharacterBase::FTCVisualProfile{
			InKey, Mesh, ABP, CrouchABP,
			{Atk1, Atk2, Atk3, Atk4},
			{HitLgt, HitMed, HitHvy},
			Death, ToCrouch, FromCrouch};
	}
} // namespace

const ATCCharacterBase::FTCVisualProfile& ATCCharacterBase::ResolveVisualProfile(const FName& VisualKey)
{
	// 默认档案（Manny）：无 EntityId 的占位 Pawn / 资产缺失时的最终回退
	static const FTCVisualProfile DefaultProfile = MakeProfile(
		FName(TEXT("Default")), DefaultMeshPath, DefaultABPPath, DefaultCrouchABPPath,
		DefaultAttackAnims[0], DefaultAttackAnims[1], DefaultAttackAnims[2], DefaultAttackAnims[3],
		DefaultHitReactAnims[0], DefaultHitReactAnims[1], DefaultHitReactAnims[2],
		DefaultDeathAnimPath, DefaultToCrouchAnimPath, DefaultFromCrouchAnimPath);

	// Mixamo 五人档案
	static const FTCVisualProfile Profiles[] = {
		MakeProfile(FName(TEXT("Fighter")),
			TEXT("/Game/Characters/Mixamo/Fighter/Vanguard_By_T__Choonyung/SkeletalMeshes/Vanguard_By_T__Choonyung.Vanguard_By_T__Choonyung"),
			TEXT("/Game/Characters/Mixamo/Fighter/Anims/Fighter_ABP_Unarmed.Fighter_ABP_Unarmed_C"),
			TEXT("/Game/Characters/Mixamo/Fighter/Anims/Fighter_ABP_Crouch.Fighter_ABP_Crouch_C"),
			TEXT("/Game/Characters/Mixamo/Fighter/Anims/Fighter_MM_Attack_01.Fighter_MM_Attack_01"),
			TEXT("/Game/Characters/Mixamo/Fighter/Anims/Fighter_MM_Attack_02.Fighter_MM_Attack_02"),
			TEXT("/Game/Characters/Mixamo/Fighter/Anims/Fighter_MM_Attack_03.Fighter_MM_Attack_03"),
			TEXT("/Game/Characters/Mixamo/Fighter/Anims/Fighter_MM_ChargedAttack.Fighter_MM_ChargedAttack"),
			TEXT("/Game/Characters/Mixamo/Fighter/Anims/Fighter_MM_HitReact_Front_Lgt_01.Fighter_MM_HitReact_Front_Lgt_01"),
			TEXT("/Game/Characters/Mixamo/Fighter/Anims/Fighter_MM_HitReact_Front_Med_01.Fighter_MM_HitReact_Front_Med_01"),
			TEXT("/Game/Characters/Mixamo/Fighter/Anims/Fighter_MM_HitReact_Front_Hvy_01.Fighter_MM_HitReact_Front_Hvy_01"),
			TEXT("/Game/Characters/Mixamo/Fighter/Anims/Fighter_MM_Death_Front_01.Fighter_MM_Death_Front_01"),
			TEXT("/Game/Characters/Mixamo/Fighter/Anims/Fighter_MM_Standing_To_Crouch.Fighter_MM_Standing_To_Crouch"),
			TEXT("/Game/Characters/Mixamo/Fighter/Anims/Fighter_MM_Crouch_To_Stand.Fighter_MM_Crouch_To_Stand")),
		MakeProfile(FName(TEXT("Rogue")),
			TEXT("/Game/Characters/Mixamo/Rogue/Akai_E_Espiritu/SkeletalMeshes/Akai_E_Espiritu.Akai_E_Espiritu"),
			TEXT("/Game/Characters/Mixamo/Rogue/Anims/Rogue_ABP_Unarmed.Rogue_ABP_Unarmed_C"),
			TEXT("/Game/Characters/Mixamo/Rogue/Anims/Rogue_ABP_Crouch.Rogue_ABP_Crouch_C"),
			TEXT("/Game/Characters/Mixamo/Rogue/Anims/Rogue_MM_Attack_01.Rogue_MM_Attack_01"),
			TEXT("/Game/Characters/Mixamo/Rogue/Anims/Rogue_MM_Attack_02.Rogue_MM_Attack_02"),
			TEXT("/Game/Characters/Mixamo/Rogue/Anims/Rogue_MM_Attack_03.Rogue_MM_Attack_03"),
			TEXT("/Game/Characters/Mixamo/Rogue/Anims/Rogue_MM_ChargedAttack.Rogue_MM_ChargedAttack"),
			TEXT("/Game/Characters/Mixamo/Rogue/Anims/Rogue_MM_HitReact_Front_Lgt_01.Rogue_MM_HitReact_Front_Lgt_01"),
			TEXT("/Game/Characters/Mixamo/Rogue/Anims/Rogue_MM_HitReact_Front_Med_01.Rogue_MM_HitReact_Front_Med_01"),
			TEXT("/Game/Characters/Mixamo/Rogue/Anims/Rogue_MM_HitReact_Front_Hvy_01.Rogue_MM_HitReact_Front_Hvy_01"),
			TEXT("/Game/Characters/Mixamo/Rogue/Anims/Rogue_MM_Death_Front_01.Rogue_MM_Death_Front_01"),
			TEXT("/Game/Characters/Mixamo/Rogue/Anims/Rogue_MM_Standing_To_Crouch.Rogue_MM_Standing_To_Crouch"),
			TEXT("/Game/Characters/Mixamo/Rogue/Anims/Rogue_MM_Crouch_To_Stand.Rogue_MM_Crouch_To_Stand")),
		MakeProfile(FName(TEXT("Cleric")),
			TEXT("/Game/Characters/Mixamo/Cleric/Medea_By_M__Arrebola/SkeletalMeshes/Medea_By_M__Arrebola.Medea_By_M__Arrebola"),
			TEXT("/Game/Characters/Mixamo/Cleric/Anims/Cleric_ABP_Unarmed.Cleric_ABP_Unarmed_C"),
			TEXT("/Game/Characters/Mixamo/Cleric/Anims/Cleric_ABP_Crouch.Cleric_ABP_Crouch_C"),
			TEXT("/Game/Characters/Mixamo/Cleric/Anims/Cleric_MM_Attack_01.Cleric_MM_Attack_01"),
			TEXT("/Game/Characters/Mixamo/Cleric/Anims/Cleric_MM_Attack_02.Cleric_MM_Attack_02"),
			TEXT("/Game/Characters/Mixamo/Cleric/Anims/Cleric_MM_Attack_03.Cleric_MM_Attack_03"),
			TEXT("/Game/Characters/Mixamo/Cleric/Anims/Cleric_MM_ChargedAttack.Cleric_MM_ChargedAttack"),
			TEXT("/Game/Characters/Mixamo/Cleric/Anims/Cleric_MM_HitReact_Front_Lgt_01.Cleric_MM_HitReact_Front_Lgt_01"),
			TEXT("/Game/Characters/Mixamo/Cleric/Anims/Cleric_MM_HitReact_Front_Med_01.Cleric_MM_HitReact_Front_Med_01"),
			TEXT("/Game/Characters/Mixamo/Cleric/Anims/Cleric_MM_HitReact_Front_Hvy_01.Cleric_MM_HitReact_Front_Hvy_01"),
			TEXT("/Game/Characters/Mixamo/Cleric/Anims/Cleric_MM_Death_Front_01.Cleric_MM_Death_Front_01"),
			TEXT("/Game/Characters/Mixamo/Cleric/Anims/Cleric_MM_Standing_To_Crouch.Cleric_MM_Standing_To_Crouch"),
			TEXT("/Game/Characters/Mixamo/Cleric/Anims/Cleric_MM_Crouch_To_Stand.Cleric_MM_Crouch_To_Stand")),
		MakeProfile(FName(TEXT("GuardCaptain")),
			TEXT("/Game/Characters/Mixamo/GuardCaptain/Big_Vegas/SkeletalMeshes/Big_Vegas.Big_Vegas"),
			TEXT("/Game/Characters/Mixamo/GuardCaptain/Anims/GuardCaptain_ABP_Unarmed.GuardCaptain_ABP_Unarmed_C"),
			TEXT("/Game/Characters/Mixamo/GuardCaptain/Anims/GuardCaptain_ABP_Crouch.GuardCaptain_ABP_Crouch_C"),
			TEXT("/Game/Characters/Mixamo/GuardCaptain/Anims/GuardCaptain_MM_Attack_01.GuardCaptain_MM_Attack_01"),
			TEXT("/Game/Characters/Mixamo/GuardCaptain/Anims/GuardCaptain_MM_Attack_02.GuardCaptain_MM_Attack_02"),
			TEXT("/Game/Characters/Mixamo/GuardCaptain/Anims/GuardCaptain_MM_Attack_03.GuardCaptain_MM_Attack_03"),
			TEXT("/Game/Characters/Mixamo/GuardCaptain/Anims/GuardCaptain_MM_ChargedAttack.GuardCaptain_MM_ChargedAttack"),
			TEXT("/Game/Characters/Mixamo/GuardCaptain/Anims/GuardCaptain_MM_HitReact_Front_Lgt_01.GuardCaptain_MM_HitReact_Front_Lgt_01"),
			TEXT("/Game/Characters/Mixamo/GuardCaptain/Anims/GuardCaptain_MM_HitReact_Front_Med_01.GuardCaptain_MM_HitReact_Front_Med_01"),
			TEXT("/Game/Characters/Mixamo/GuardCaptain/Anims/GuardCaptain_MM_HitReact_Front_Hvy_01.GuardCaptain_MM_HitReact_Front_Hvy_01"),
			TEXT("/Game/Characters/Mixamo/GuardCaptain/Anims/GuardCaptain_MM_Death_Front_01.GuardCaptain_MM_Death_Front_01"),
			TEXT("/Game/Characters/Mixamo/GuardCaptain/Anims/GuardCaptain_MM_Standing_To_Crouch.GuardCaptain_MM_Standing_To_Crouch"),
			TEXT("/Game/Characters/Mixamo/GuardCaptain/Anims/GuardCaptain_MM_Crouch_To_Stand.GuardCaptain_MM_Crouch_To_Stand")),
		MakeProfile(FName(TEXT("GuardCrossbow")),
			TEXT("/Game/Characters/Mixamo/GuardCrossbow/Ty/SkeletalMeshes/Ty.Ty"),
			TEXT("/Game/Characters/Mixamo/GuardCrossbow/Anims/GuardCrossbow_ABP_Unarmed.GuardCrossbow_ABP_Unarmed_C"),
			TEXT("/Game/Characters/Mixamo/GuardCrossbow/Anims/GuardCrossbow_ABP_Crouch.GuardCrossbow_ABP_Crouch_C"),
			TEXT("/Game/Characters/Mixamo/GuardCrossbow/Anims/GuardCrossbow_MM_Attack_01.GuardCrossbow_MM_Attack_01"),
			TEXT("/Game/Characters/Mixamo/GuardCrossbow/Anims/GuardCrossbow_MM_Attack_02.GuardCrossbow_MM_Attack_02"),
			TEXT("/Game/Characters/Mixamo/GuardCrossbow/Anims/GuardCrossbow_MM_Attack_03.GuardCrossbow_MM_Attack_03"),
			TEXT("/Game/Characters/Mixamo/GuardCrossbow/Anims/GuardCrossbow_MM_ChargedAttack.GuardCrossbow_MM_ChargedAttack"),
			TEXT("/Game/Characters/Mixamo/GuardCrossbow/Anims/GuardCrossbow_MM_HitReact_Front_Lgt_01.GuardCrossbow_MM_HitReact_Front_Lgt_01"),
			TEXT("/Game/Characters/Mixamo/GuardCrossbow/Anims/GuardCrossbow_MM_HitReact_Front_Med_01.GuardCrossbow_MM_HitReact_Front_Med_01"),
			TEXT("/Game/Characters/Mixamo/GuardCrossbow/Anims/GuardCrossbow_MM_HitReact_Front_Hvy_01.GuardCrossbow_MM_HitReact_Front_Hvy_01"),
			TEXT("/Game/Characters/Mixamo/GuardCrossbow/Anims/GuardCrossbow_MM_Death_Front_01.GuardCrossbow_MM_Death_Front_01"),
			TEXT("/Game/Characters/Mixamo/GuardCrossbow/Anims/GuardCrossbow_MM_Standing_To_Crouch.GuardCrossbow_MM_Standing_To_Crouch"),
			TEXT("/Game/Characters/Mixamo/GuardCrossbow/Anims/GuardCrossbow_MM_Crouch_To_Stand.GuardCrossbow_MM_Crouch_To_Stand")),
	};

	if (VisualKey == NAME_None)
	{
		return DefaultProfile;
	}
	for (const FTCVisualProfile& P : Profiles)
	{
		if (P.Key == VisualKey)
		{
			return P;
		}
	}
	return DefaultProfile;
}

FName ATCCharacterBase::ResolveVisualKey() const
{
	// 敌人：按 EntityId 直接指派（守卫队长 = Big Vegas，高台弩手 = Ty）
	if (EntityId.Id == FName(TEXT("NPC_DockGuard_01")))
	{
		return FName(TEXT("GuardCaptain"));
	}
	if (EntityId.Id == FName(TEXT("NPC_DockGuard_02")))
	{
		return FName(TEXT("GuardCrossbow"));
	}
	if (EntityId.Id == FName(TEXT("Party_Cleric")))
	{
		return FName(TEXT("Cleric"));
	}
	// 玩家主控：车卡选定职业决定模型（读档/跳过车卡同样命中）
	if (EntityId.Id == FName(TEXT("Party_Investigator")))
	{
		FTCCharacterCard Card;
		if (UTCItemCatalog::GetPlayerCharacterCard(Card) && Card.ClassId != NAME_None)
		{
			return Card.ClassId;
		}
		return FName(TEXT("Fighter"));
	}
	return NAME_None;
}

ATCCharacterBase::ATCCharacterBase()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetReplicateMovement(true);

	GetCapsuleComponent()->InitCapsuleSize(42.f, 96.f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_GameTraceChannel2, ECR_Block);

	// 战斗 LOS 通道（GameTraceChannel1）必须忽略角色胶囊：射线采样点落在目标胸腔/头部（即胶囊内部），
	// 若胶囊阻挡该通道，则任何一次攻击都会被判成"全掩体阻挡"（P0：双方均无法攻击）。
	// 5e 语义下掩体只来自几何体（墙/箱/台沿），角色本身不作为掩体。
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Ignore);

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->bOrientRotationToMovement = true;
		Movement->bRunPhysicsWithNoController = true;
		Movement->RotationRate = FRotator(0.f, 480.f, 0.f);
		Movement->MaxWalkSpeed = 300.f;
		Movement->BrakingDecelerationWalking = 2000.f;

		// 潜行：NavAgent 未开 bCanCrouch 时 Crouch() 会被引擎直接拒绝（历史 bug：C 键完全无效）
		Movement->GetNavAgentPropertiesRef().bCanCrouch = true;
		Movement->SetCrouchedHalfHeight(60.f);
		Movement->MaxWalkSpeedCrouched = 150.f;
		Movement->bCanWalkOffLedgesWhenCrouching = true;
	}

	AbilitySystemComponent = CreateDefaultSubobject<UTCAbilitySystemComponent>(TEXT("AbilitySystem"));
	AbilitySystemComponent->SetIsReplicated(true);
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);

	AttributeSet = CreateDefaultSubobject<UTCAttributeSet>(TEXT("AttributeSet"));

	PlaceholderMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PlaceholderMesh"));
	PlaceholderMesh->SetupAttachment(GetCapsuleComponent());
	PlaceholderMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PlaceholderMesh->SetGenerateOverlapEvents(false);
	PlaceholderMesh->SetRelativeScale3D(FVector(0.84f, 0.84f, 1.92f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylinderMesh.Succeeded())
	{
		PlaceholderMesh->SetStaticMesh(CylinderMesh.Object);
	}

	if (USkeletalMeshComponent* SkelMesh = GetMesh())
	{
		SkelMesh->SetRelativeLocation(FVector(0.f, 0.f, -96.f));
		SkelMesh->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
		SkelMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SkelMesh->bCastDynamicShadow = true;

		static ConstructorHelpers::FObjectFinder<USkeletalMesh> MannyMesh(
			TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
		if (MannyMesh.Succeeded())
		{
			SkelMesh->SetSkeletalMeshAsset(MannyMesh.Object);
			PlaceholderMesh->SetVisibility(false, true);
			PlaceholderMesh->SetHiddenInGame(true);
		}

		static ConstructorHelpers::FClassFinder<UAnimInstance> UnarmedAnimBP(
			TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed"));
		if (UnarmedAnimBP.Succeeded())
		{
			SkelMesh->SetAnimInstanceClass(UnarmedAnimBP.Class);
		}
	}

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->SetUsingAbsoluteRotation(true);
	CameraBoom->TargetArmLength = 1350.f;
	CameraBoom->SetRelativeRotation(FRotator(-55.f, 0.f, 0.f));
	CameraBoom->bDoCollisionTest = false;
	CameraBoom->bUsePawnControlRotation = false;
	CameraBoom->bInheritPitch = false;
	CameraBoom->bInheritYaw = false;
	CameraBoom->bInheritRoll = false;

	TopDownCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("TopDownCamera"));
	TopDownCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	TopDownCamera->bUsePawnControlRotation = false;

	OverheadPlateComponent = CreateDefaultSubobject<UWidgetComponent>(TEXT("OverheadPlate"));
	OverheadPlateComponent->SetupAttachment(GetCapsuleComponent());
	OverheadPlateComponent->SetRelativeLocation(FVector(0.f, 0.f, 122.f));
	OverheadPlateComponent->SetWidgetSpace(EWidgetSpace::Screen);
	OverheadPlateComponent->SetDrawAtDesiredSize(true);
	OverheadPlateComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	OverheadPlateComponent->SetVisibility(false);

	// 低多边形武器代理：挂到手骨，随装备变化切换（项目没有正式武器网格资产）
	MainHandProp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MainHandProp"));
	MainHandProp->SetupAttachment(GetMesh());
	MainHandProp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MainHandProp->SetGenerateOverlapEvents(false);
	MainHandProp->SetVisibility(false);
	MainHandProp->SetCastShadow(true);

	OffHandProp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("OffHandProp"));
	OffHandProp->SetupAttachment(GetMesh());
	OffHandProp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	OffHandProp->SetGenerateOverlapEvents(false);
	OffHandProp->SetVisibility(false);
	OffHandProp->SetCastShadow(true);
}

void ATCCharacterBase::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyCharacterVisuals();
}

void ATCCharacterBase::BeginPlay()
{
	Super::BeginPlay();

	ApplyCharacterVisuals();
	DisableAnimRootMotion();
	BindAnimInstanceEvents();

	// Mixamo 统一动画状态机：0.1s 心跳（角色基类保持 0-Tick），只在本机有渲染/骨骼时运行。
	if (bMixamoAnimBank && !IsRunningDedicatedServer())
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(
				AnimStateTimer, this, &ATCCharacterBase::TickAnimState, 0.1f, true);
		}
	}

	// 回合机的"动作已受理"事件：攻击/施法/投掷/闪避统一播对应动画
	if (UWorld* World = GetWorld())
	{
		if (UTCTurnManagerSubsystem* TurnManager = World->GetSubsystem<UTCTurnManagerSubsystem>())
		{
			TurnManager->OnCombatActionPerformed.AddUObject(this, &ATCCharacterBase::HandleCombatActionPerformed);
		}
	}

	// 战斗沿格移动：组件用 SetActorLocation 驱动位移并 DisableMovement，
	// ABP 的 Walking locomotion 不会自播，这里用行走蒙太奇兜住视觉。
	if (UTCCombatMovementComponent* CombatMove = FindComponentByClass<UTCCombatMovementComponent>())
	{
		CombatMove->OnMoveAnimStateChanged.AddDynamic(this, &ATCCharacterBase::HandleCombatMoveAnim);
	}

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->InitAbilityActorInfo(this, this);

		// 倒地表现：由 State.Prone 标签变化驱动（GE 挂载/移除都会触发，敌我走同一条路）
		ProneTagDelegateHandle = AbilitySystemComponent->RegisterGameplayTagEvent(
			TCTags::State::Prone, EGameplayTagEventType::NewOrRemoved)
			.AddUObject(this, &ATCCharacterBase::HandleProneTagChanged);

		// 死亡表现同样由 State.Dead 标签驱动：读档移除标签（复活）时自动恢复移动 / 碰撞 / 动画
		DeadTagDelegateHandle = AbilitySystemComponent->RegisterGameplayTagEvent(
			TCTags::State::Dead, EGameplayTagEventType::NewOrRemoved)
			.AddUObject(this, &ATCCharacterBase::HandleDeadTagChanged);

		// 倒地昏迷表现：由 State.Unconscious 标签驱动（被治疗救起时移除标签 → 起身）
		UnconsciousTagDelegateHandle = AbilitySystemComponent->RegisterGameplayTagEvent(
			TCTags::State::Unconscious, EGameplayTagEventType::NewOrRemoved)
			.AddUObject(this, &ATCCharacterBase::HandleUnconsciousTagChanged);

		// 头顶血条必须跟着"任何来源"的生命变化刷新：旧实现只挂了受击回调，
		// 治疗/临时生命/复活的数值改了但铭牌不动（客户端也有同样问题）。
		AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(UTCAttributeSet::GetHealthAttribute())
			.AddUObject(this, &ATCCharacterBase::HandleHealthAttributeChanged);
		AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(UTCAttributeSet::GetTempHealthAttribute())
			.AddUObject(this, &ATCCharacterBase::HandleHealthAttributeChanged);
		AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(UTCAttributeSet::GetMaxHealthAttribute())
			.AddUObject(this, &ATCCharacterBase::HandleHealthAttributeChanged);
		TWeakObjectPtr<ATCCharacterBase> WeakAnimOwner(this);
		AbilitySystemComponent->AbilityActivatedCallbacks.AddWeakLambda(this, [WeakAnimOwner](UGameplayAbility* ActivatedAbility)
		{
			ATCCharacterBase* Self = WeakAnimOwner.Get();
			if (Self && Cast<UTCGameplayAbility_Attack>(ActivatedAbility) && !Self->HasMixamoAnimBank())
			{
				// 旧档案回退：轮换 4 条 Manny 徒手动作用来拉开"这一击"和"上一击"的差异。
				// Mixamo 档案走回合机 OnCombatActionPerformed（按武器/动作槽位选播），这里不重复触发。
				const FTCVisualProfile& Profile = ResolveVisualProfile(Self->ResolveVisualKey());
				const TCHAR* const* AttackAnims = Profile.AttackAnims;
				const int32 Index = Self->AttackAnimCycle % 4;
				Self->AttackAnimCycle = (Self->AttackAnimCycle + 1) % 4;
				Self->PlayCombatAnimAsset(AttackAnims[Index], false);
			}
		});
	}

	RegisterWithSubsystems();

	// 车卡流程：玩家主控角色先"按住"不初始化，等玩家在开场面板选定职业后再补。
	// 若先按默认卡装了装备再清空重装，会出现"默认装备已进背包、再叠加职业装备"的脏状态，
	// 所以这里选择"延后一次性初始化"而不是"重刷"。
	bool bDeferInit = false;
	if (const UTCCharacterCreationSubsystem* Creation = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UTCCharacterCreationSubsystem>() : nullptr)
	{
		bDeferInit = Creation->ShouldDeferCharacter(EntityId.Id);
	}

	if (bDeferInit)
	{
		bInitDeferred = true;
		UE_LOG(LogTCInteraction, Log, TEXT("[Creation] %s 延后初始化（等待车卡）"), *EntityId.ToString());
	}
	else
	{
		ApplyBaseAttributes();
		InitStarterEquipmentAndInventory();
		RefreshWeaponVisuals();
	}

	if (HasAuthority() && AbilitySystemComponent)
	{
		AbilitySystemComponent->GrantDefaultCombatAbilities();
	}

	if (AttributeSet)
	{
		TWeakObjectPtr<ATCCharacterBase> WeakThis(this);
		AttributeSet->OnDamaged.AddLambda([WeakThis](float Damage, const FGameplayEffectContextHandle& /*Context*/)
		{
			ATCCharacterBase* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}
			if (Self->AttributeSet && Self->AttributeSet->GetHealth() <= 0.f)
			{
				// 小队成员：HP 归零 → 倒地濒死（可被治疗救起），不立即阵亡；
				// 其余单位（敌人 / 中立）仍按阵亡 → 转尸体处理。
				if (Self->HasAuthority())
				{
					if (Self->GetAssignedPlayerIndex() >= 0)
					{
						Self->EnterDowned();
					}
					else
					{
						Self->HandleDeath();
					}
				}
				Self->RefreshOverheadPlate();
				return;
			}

			// 存活：受击动画与血条都推到"命中帧"再更新，
			// 否则会出现"血条先掉、火花后到"的因果倒置（挥击动画此刻才刚起手）。
			TWeakObjectPtr<ATCCharacterBase> WeakSelf(Self);
			const float DamageAmount = Damage;
			if (UWorld* World = Self->GetWorld())
			{
				FTimerHandle HitReactTimer;
				World->GetTimerManager().SetTimer(HitReactTimer, [WeakSelf, DamageAmount]()
				{
					ATCCharacterBase* Target = WeakSelf.Get();
					if (!Target)
					{
						return;
					}

					// 按伤害占最大生命的比例选受击强度：轻/中/重
					const float MaxHealth = Target->AttributeSet ? FMath::Max(1.f, Target->AttributeSet->GetMaxHealth()) : 1.f;
					const float Ratio = DamageAmount / MaxHealth;
					const FTCVisualProfile& HitProfile = ResolveVisualProfile(Target->ResolveVisualKey());
					const TCHAR* HitAnim =
						Ratio >= 0.30f ? HitProfile.HitReactAnims[2]
						: (Ratio >= 0.15f ? HitProfile.HitReactAnims[1]
							: HitProfile.HitReactAnims[0]);
					if (Target->HasMixamoAnimBank())
					{
						// Mixamo 三段受击：轻 / 中 / 重（重击动作更长，按比例不加速，读作"被打懵"）
						const FName HitSlot = Ratio >= 0.30f ? FName(TEXT("HitH"))
							: (Ratio >= 0.15f ? FName(TEXT("HitM")) : FName(TEXT("HitL")));
						Target->PlayAnimSlot(HitSlot, Ratio >= 0.30f ? 1.0f : 1.1f);
					}
					else
					{
						Target->PlayCombatAnimAsset(HitAnim, false);
					}
					Target->RefreshOverheadPlate();
				}, 0.14f, false);
			}
		});
	}

	if (UWorld* World = GetWorld())
	{
		if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
		{
			TWeakObjectPtr<ATCCharacterBase> WeakOwner(this);
			Ledger->OnEquipmentChanged.AddWeakLambda(this, [WeakOwner](const FTCEntityId& ChangedId)
			{
				if (ATCCharacterBase* Self = WeakOwner.Get())
				{
					if (Self->EntityId == ChangedId)
					{
						Self->SyncArmorClassFromEquipment();
						Self->RefreshWeaponVisuals();
						Self->RefreshOverheadPlate();
					}
				}
			});
		}

		if (UTCTurnManagerSubsystem* TurnManager = World->GetSubsystem<UTCTurnManagerSubsystem>())
		{
			TWeakObjectPtr<ATCCharacterBase> WeakOwner(this);
			TurnManager->OnTurnStarted.AddWeakLambda(this, [WeakOwner](FTCEntityId, int32)
			{
				if (ATCCharacterBase* Self = WeakOwner.Get())
				{
					Self->RefreshOverheadPlate();
				}
			});
			TurnManager->OnCombatPhaseChanged.AddWeakLambda(this, [WeakOwner](ETCCombatPhase, ETCCombatPhase)
			{
				if (ATCCharacterBase* Self = WeakOwner.Get())
				{
					Self->RefreshOverheadPlate();
				}
			});
		}
	}

	InitOverheadPlate();
}

void ATCCharacterBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (AbilitySystemComponent && ProneTagDelegateHandle.IsValid())
	{
		AbilitySystemComponent->RegisterGameplayTagEvent(
			TCTags::State::Prone, EGameplayTagEventType::NewOrRemoved).Remove(ProneTagDelegateHandle);
		ProneTagDelegateHandle.Reset();
	}

	if (AbilitySystemComponent && DeadTagDelegateHandle.IsValid())
	{
		AbilitySystemComponent->RegisterGameplayTagEvent(
			TCTags::State::Dead, EGameplayTagEventType::NewOrRemoved).Remove(DeadTagDelegateHandle);
		DeadTagDelegateHandle.Reset();
	}

	if (AbilitySystemComponent && UnconsciousTagDelegateHandle.IsValid())
	{
		AbilitySystemComponent->RegisterGameplayTagEvent(
			TCTags::State::Unconscious, EGameplayTagEventType::NewOrRemoved).Remove(UnconsciousTagDelegateHandle);
		UnconsciousTagDelegateHandle.Reset();
	}

	if (UWorld* World = GetWorld())
	{
		if (UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>())
		{
			Registry->UnregisterCharacter(EntityId);
		}
		if (UTCTurnManagerSubsystem* TurnManager = World->GetSubsystem<UTCTurnManagerSubsystem>())
		{
			TurnManager->OnCombatActionPerformed.RemoveAll(this);
		}
		World->GetTimerManager().ClearTimer(AnimStateTimer);
	}

	if (UAnimInstance* AnimInst = GetAnimInstanceForPlayback())
	{
		AnimInst->OnMontageEnded.RemoveAll(this);
	}

	Super::EndPlay(EndPlayReason);
}

void ATCCharacterBase::RegisterWithSubsystems()
{
	UWorld* World = GetWorld();
	if (!World || !EntityId.IsValid())
	{
		return;
	}

	if (UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>())
	{
		Registry->RegisterCharacter(this, EntityId);
	}

	if (UTCSceneSetupSubsystem* SceneSetup = World->GetSubsystem<UTCSceneSetupSubsystem>())
	{
		SceneSetup->RegisterEntity(this, EntityId);
	}
}

void ATCCharacterBase::ApplyBaseAttributes()
{
	if (!HasAuthority() || !AttributeSet)
	{
		return;
	}

	// 数据驱动：六维/熟练/AC/散标签/对话接线全部来自角色卡（内置种子表或 DA_CharacterRoster）。
	// 旧的"按 EntityId 写死 if/else"已删除——加一个新敌人只需在 DT_Characters.csv 里加一行，
	// 不需要动 C++（docs/02 §5、docs/04 §3.3 的数据化契约）。
	const FTCCharacterSeed* Seed = UTCItemCatalog::FindCharacterSeed(EntityId);
	if (Seed && Seed->bHasAbilityScores)
	{
		BaseStrength = Seed->AbilityScores.Strength;
		BaseDexterity = Seed->AbilityScores.Dexterity;
		BaseConstitution = Seed->AbilityScores.Constitution;
		BaseIntelligence = Seed->AbilityScores.Intelligence;
		BaseWisdom = Seed->AbilityScores.Wisdom;
		BaseCharisma = Seed->AbilityScores.Charisma;
	}

	// 穿甲时 AC 由装备算（SyncArmorClassFromEquipment 后续会再校准）；未配装备的角色用卡上的显式值
	if (Seed && Seed->ArmorClassOverride > 0.f)
	{
		AttributeSet->SetArmorClass(Seed->ArmorClassOverride);
	}

	if (Seed && AbilitySystemComponent)
	{
		for (const FName& SkillTagName : Seed->SkillTags)
		{
			const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(SkillTagName, false);
			if (Tag.IsValid())
			{
				AbilitySystemComponent->SkillProficiencies.Add(Tag);
			}
		}
		for (const FName& LooseTagName : Seed->LooseTags)
		{
			const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(LooseTagName, false);
			if (Tag.IsValid())
			{
				AbilitySystemComponent->AddLooseGameplayTag(Tag);
			}
		}
	}

	// 对话接线也走数据：卡上配了脚本、关卡里没配时才回填（关卡显式配置优先）
	if (Seed && !Seed->DialogueScriptPath.IsEmpty() && DialogueScriptPath.IsEmpty())
	{
		DialogueScriptPath = Seed->DialogueScriptPath;
	}

	AttributeSet->SetStrength(static_cast<float>(BaseStrength));
	AttributeSet->SetDexterity(static_cast<float>(BaseDexterity));
	AttributeSet->SetConstitution(static_cast<float>(BaseConstitution));
	AttributeSet->SetIntelligence(static_cast<float>(BaseIntelligence));
	AttributeSet->SetWisdom(static_cast<float>(BaseWisdom));
	AttributeSet->SetCharisma(static_cast<float>(BaseCharisma));

	const int32 ConMod = FMath::FloorToInt((static_cast<float>(BaseConstitution) - 10.f) / 2.f);
	const float MaxHealth = FMath::Max(1.f, static_cast<float>(10 + ConMod * 2 + BaseStrength / 2));
	AttributeSet->SetMaxHealth(MaxHealth);
	AttributeSet->SetHealth(MaxHealth);

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->MaxWalkSpeed = BaseWalkSpeed;
	}
}

void ATCCharacterBase::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->InitAbilityActorInfo(this, this);
	}
}

void ATCCharacterBase::OnRep_Controller()
{
	Super::OnRep_Controller();

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->InitAbilityActorInfo(this, this);
	}
}

void ATCCharacterBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ATCCharacterBase, EntityId);
	DOREPLIFETIME(ATCCharacterBase, FactionTag);
	DOREPLIFETIME(ATCCharacterBase, AssignedPlayerIndex);
	DOREPLIFETIME(ATCCharacterBase, bIsStealthMode);
	DOREPLIFETIME(ATCCharacterBase, DeathSaveSuccesses);
	DOREPLIFETIME(ATCCharacterBase, DeathSaveFailures);
	DOREPLIFETIME(ATCCharacterBase, bDeathSaveStable);
}

UAbilitySystemComponent* ATCCharacterBase::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

int32 ATCCharacterBase::GetInitiativeBonus() const
{
	if (!AttributeSet)
	{
		return 0;
	}

	return FMath::RoundToInt(AttributeSet->GetInitiativeBonus());
}

bool ATCCharacterBase::IsCombatAlive() const
{
	if (!AttributeSet)
	{
		return true;
	}

	if (AttributeSet->GetHealth() <= 0.f)
	{
		return false;
	}

	return !(AbilitySystemComponent && AbilitySystemComponent->HasMatchingGameplayTag(TCTags::State::Dead));
}

bool ATCCharacterBase::IsDowned() const
{
	if (!AttributeSet || AttributeSet->GetHealth() > 0.f)
	{
		return false;
	}
	if (!AbilitySystemComponent)
	{
		return false;
	}
	if (AbilitySystemComponent->HasMatchingGameplayTag(TCTags::State::Dead))
	{
		return false;
	}
	return AbilitySystemComponent->HasMatchingGameplayTag(TCTags::State::Unconscious);
}

void ATCCharacterBase::SetEntityIdFromString(const FString& InId)
{
	EntityId = FTCEntityId::FromString(InId);
	ApplyCharacterVisuals();
}

void ATCCharacterBase::ApplyCharacterVisuals()
{
	USkeletalMeshComponent* SkelMesh = GetMesh();
	if (!SkelMesh)
	{
		return;
	}

	// 外观档案解析：EntityId/职业卡 → Mixamo 档案；解析不到或资产缺失 → 默认 Manny
	const FName VisualKey = ResolveVisualKey();
	const FTCVisualProfile& Profile = ResolveVisualProfile(VisualKey);

	const FTCVisualProfile* EffectiveProfile = &Profile;
	USkeletalMesh* LoadedMesh = LoadObject<USkeletalMesh>(nullptr, Profile.MeshPath);
	if (LoadedMesh == nullptr && Profile.Key != FName(TEXT("Default")))
	{
		// Mixamo 资产缺失（旧检出/资产丢失）→ 回退默认档案，绝不留 T-Pose 白模
		EffectiveProfile = &ResolveVisualProfile(NAME_None);
		LoadedMesh = LoadObject<USkeletalMesh>(nullptr, EffectiveProfile->MeshPath);
		UE_LOG(LogTCInteraction, Warning, TEXT("[Visuals] %s 档案 %s 网格缺失，回退默认"),
			*EntityId.ToString(), *Profile.Key.ToString());
	}
	const bool bUsingMixamo = EffectiveProfile->Key != FName(TEXT("Default"));
	ActiveVisualKey = EffectiveProfile->Key;
	if (LoadedMesh)
	{
		if (SkelMesh->GetSkeletalMeshAsset() != LoadedMesh)
		{
			SkelMesh->SetSkeletalMeshAsset(LoadedMesh);
			// 换骨架后旧的动画蓝图实例已失效，必须显式重建（否则表现为 T-Pose/不动）
			SkelMesh->SetAnimInstanceClass(nullptr);
		}
		if (PlaceholderMesh)
		{
			PlaceholderMesh->SetVisibility(false, true);
			PlaceholderMesh->SetHiddenInGame(true);
		}
	}

	if (!SkelMesh->GetAnimClass())
	{
		UClass* AnimBPClass = LoadClass<UAnimInstance>(nullptr, EffectiveProfile->AnimBPPath);
		if (AnimBPClass == nullptr && bUsingMixamo)
		{
			AnimBPClass = LoadClass<UAnimInstance>(nullptr, ResolveVisualProfile(NAME_None).AnimBPPath);
		}
		if (AnimBPClass)
		{
			SkelMesh->SetAnimInstanceClass(AnimBPClass);
		}
	}

	// 阵营区分色只对默认 Manny 材质生效（Manny 材质带 "Paint Tint"/"LogoTint" 参数）；
	// Mixamo 导入角色使用自带贴图与材质，不再覆盖，避免破坏原始观感。
	if (EffectiveProfile->Key == FName(TEXT("Default")))
	{
		const bool bIsEnemy = (EntityId.Id == FName(TEXT("NPC_DockGuard_01")) || EntityId.Id == FName(TEXT("NPC_DockGuard_02"))
			|| (FactionTag.IsValid() && FactionTag != TCTags::Faction::Player));
		const FLinearColor PaintColor = (EntityId.Id == FName(TEXT("Party_Cleric")))
			? FLinearColor(0.95f, 0.72f, 0.18f, 1.0f)
			: (bIsEnemy ? FLinearColor(0.75f, 0.10f, 0.10f, 1.0f) : FLinearColor(0.14f, 0.42f, 0.92f, 1.0f));
		const FLinearColor LogoColor = (EntityId.Id == FName(TEXT("Party_Cleric")))
			? FLinearColor(1.0f, 0.90f, 0.40f, 1.0f)
			: (bIsEnemy ? FLinearColor(1.0f, 0.25f, 0.15f, 1.0f) : FLinearColor(0.35f, 0.78f, 1.0f, 1.0f));

		const TCHAR* Mat0Path = TEXT("/Game/Characters/Mannequins/Materials/Manny/MI_Manny_01_New.MI_Manny_01_New");
		const TCHAR* Mat1Path = TEXT("/Game/Characters/Mannequins/Materials/Manny/MI_Manny_02_New.MI_Manny_02_New");

		if (UMaterialInterface* BaseMat0 = LoadObject<UMaterialInterface>(nullptr, Mat0Path))
		{
			if (SkelMesh->GetNumMaterials() > 0)
			{
				if (UMaterialInstanceDynamic* MID0 = UMaterialInstanceDynamic::Create(BaseMat0, this))
				{
					MID0->SetVectorParameterValue(FName(TEXT("Paint Tint")), PaintColor);
					MID0->SetVectorParameterValue(FName(TEXT("LogoTint")), LogoColor);
					SkelMesh->SetMaterial(0, MID0);
				}
			}
		}
		if (UMaterialInterface* BaseMat1 = LoadObject<UMaterialInterface>(nullptr, Mat1Path))
		{
			if (SkelMesh->GetNumMaterials() > 1)
			{
				if (UMaterialInstanceDynamic* MID1 = UMaterialInstanceDynamic::Create(BaseMat1, this))
				{
					MID1->SetVectorParameterValue(FName(TEXT("Paint Tint")), PaintColor);
					MID1->SetVectorParameterValue(FName(TEXT("LogoTint")), LogoColor);
					SkelMesh->SetMaterial(1, MID1);
				}
			}
		}
	}

	// Mixamo 动画库是否就绪：决定走新的统一动画状态机，还是保留旧 Manny ABP/资产回退。
	bMixamoAnimBank = bUsingMixamo && (LoadAnimSlot(FName(TEXT("Idle"))) != nullptr);
	if (!bMixamoAnimBank && bUsingMixamo)
	{
		UE_LOG(LogTCInteraction, Warning, TEXT("[Visuals] %s 缺 Mixamo 动画库（%s_TC_Idle），回退旧动画"),
			*EntityId.ToString(), *ActiveVisualKey.ToString());
	}
	CurrentLocomotionSlot = NAME_None;
	BindAnimInstanceEvents();
}

void ATCCharacterBase::DisableAnimRootMotion()
{
	USkeletalMeshComponent* SkelMesh = GetMesh();
	if (!SkelMesh)
	{
		return;
	}

	if (UAnimInstance* AnimInst = SkelMesh->GetAnimInstance())
	{
		AnimInst->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
	}
}

void ATCCharacterBase::HandleCombatMoveAnim(bool bMoving)
{
	bCombatMoveAnimActive = bMoving;
	// 沿格移动仍由代码驱动位移；动画交给统一移动状态机（Mixamo 走蒙太奇，旧档案走 ABP）。
	RefreshLocomotionAnim(true);
}

void ATCCharacterBase::HandleHealthAttributeChanged(const FOnAttributeChangeData& Data)
{
	// 任何来源把生命拉回正值（治疗 / 复活 / 休整 / 读档）都应解除"倒地濒死"（清昏迷标签 → 起身）。
	// 集中在此处理，避免遗漏某条治疗路径导致角色"站着却仍标记昏迷"的表现错乱。
	if (AttributeSet && AbilitySystemComponent
		&& AttributeSet->GetHealth() > 0.f
		&& AbilitySystemComponent->HasMatchingGameplayTag(TCTags::State::Unconscious)
		&& !AbilitySystemComponent->HasMatchingGameplayTag(TCTags::State::Dead))
	{
		AbilitySystemComponent->RemoveLooseGameplayTag(TCTags::State::Unconscious);
	}

	RefreshOverheadPlate();
}

void ATCCharacterBase::HandleProneTagChanged(FGameplayTag Tag, int32 NewCount)
{
	if (NewCount <= 0 && bMixamoAnimBank && !bDeadAnimState)
	{
		// 起身：先播 Mixamo 起身动作，再由状态机接管移动
		PlayAnimSlot(FName(TEXT("GetUp")), 1.15f, false, false);
	}
	ApplyKnockedDownPose(NewCount > 0);
}

void ATCCharacterBase::HandleDeadTagChanged(FGameplayTag Tag, int32 NewCount)
{
	ApplyDeadState(NewCount > 0);
}

void ATCCharacterBase::HandleUnconsciousTagChanged(FGameplayTag Tag, int32 NewCount)
{
	if (NewCount > 0)
	{
		// 倒地昏迷：复用倒地姿态的表现（停止移动、胶囊让位、躺下），但状态上并非 Dead
		ApplyDeadState(true);
	}
	else if (AbilitySystemComponent && !AbilitySystemComponent->HasMatchingGameplayTag(TCTags::State::Dead))
	{
		// 被救起（移除 Unconscious 且未阵亡）→ 起身并清空死亡豁免进度
		DeathSaveSuccesses = 0;
		DeathSaveFailures = 0;
		bDeathSaveStable = false;
		DeathSaveRollIndex = 0;
		ApplyDeadState(false);
	}
}

void ATCCharacterBase::ApplyDeadState(bool bDead)
{
	if (!HasAuthority())
	{
		return;
	}

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		if (bDead)
		{
			Movement->StopMovementImmediately();
			Movement->DisableMovement();
		}
		else
		{
			// 复活 / 读档回滚：恢复站立移动（若悬空会自然落地）
			Movement->SetMovementMode(MOVE_Walking);
		}
	}

	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCollisionResponseToChannel(ECC_Pawn, bDead ? ECR_Ignore : ECR_Block);
	}

	USkeletalMeshComponent* SkelMesh = GetMesh();
	if (SkelMesh && SkelMesh->GetSkeletalMeshAsset() && !IsRunningDedicatedServer())
	{
		if (bDead)
		{
			// 倒地姿态交给死亡动画接管
			bDeadAnimState = true;
			CurrentLocomotionSlot = NAME_None;
			LocomotionMontage = nullptr;
			ActionMontage = nullptr;
			ApplyKnockedDownPose(false);
			if (bMixamoAnimBank)
			{
				// 前方/后方死亡：默认后方倒地更常见于被击退，按当前朝向随机感由伤害方向决定过于昂贵，
				// 这里用 DeathF 统一，保留 DeathB 供后续受击方向扩展。
				PlayAnimSlot(FName(TEXT("DeathF")), 1.f, false, true);
			}
			else
			{
				PlayCombatAnimAsset(ResolveVisualProfile(ResolveVisualKey()).DeathAnimPath, true);
			}
		}
		else if (SkelMesh->GetAnimationMode() == EAnimationMode::AnimationSingleNode)
		{
			// 死亡动画是单节点冻结播放；复活时切回移动动画蓝图
			bDeadAnimState = false;
			SkelMesh->SetAnimationMode(EAnimationMode::AnimationBlueprint);
			ApplyKnockedDownPose(AbilitySystemComponent && AbilitySystemComponent->HasMatchingGameplayTag(TCTags::State::Prone));
			BindAnimInstanceEvents();
			CurrentLocomotionSlot = NAME_None;
			RefreshLocomotionAnim(true);
		}
		else
		{
			bDeadAnimState = false;
			RefreshLocomotionAnim(true);
		}
	}

	RefreshOverheadPlate();

	UE_LOG(LogTCInteraction, Log, TEXT("[Character] %s %s"),
		*EntityId.ToString(), bDead ? TEXT("进入死亡状态") : TEXT("恢复存活状态"));
}

void ATCCharacterBase::ApplyKnockedDownPose(bool bKnockedDown)
{
	if (bKnockedDown == bKnockedDownVisual)
	{
		return;
	}

	USkeletalMeshComponent* SkelMesh = GetMesh();
	if (!SkelMesh)
	{
		return;
	}

	if (bKnockedDown)
	{
		StandingMeshRelRotation = SkelMesh->GetRelativeRotation();
		StandingMeshRelLocation = SkelMesh->GetRelativeLocation();

		// 白盒倒地姿态：绕骨盆前倾 ~80° 并把网格抬到地面以上，避免半身插进地板。
		// 正式倒地蒙太奇到位后，这里替换为 PlayCombatAnimAsset(MM_Prone_*) 即可。
		SkelMesh->SetRelativeRotation(StandingMeshRelRotation + FRotator(-80.f, 0.f, 0.f));
		SkelMesh->SetRelativeLocation(StandingMeshRelLocation + FVector(0.f, 0.f, 46.f));

		if (TCCombatVFX::IsEnabled(this))
		{
			TCCombatVFX::PlayMiss(this, GetActorLocation() + FVector(0.f, 0.f, 8.f));
			ATCFloatingCombatText::Spawn(this, GetActorLocation() + FVector(0.f, 0.f, 105.f),
				NSLOCTEXT("TC", "FloatProne", "倒地！"),
				FLinearColor(1.f, 0.72f, 0.22f, 1.f), 30, 1.1f);
		}
	}
	else
	{
		SkelMesh->SetRelativeRotation(StandingMeshRelRotation);
		SkelMesh->SetRelativeLocation(StandingMeshRelLocation);
	}

	bKnockedDownVisual = bKnockedDown;
	RefreshOverheadPlate();

	UE_LOG(LogTCInteraction, Log, TEXT("[Pose] %s %s"),
		*EntityId.ToString(), bKnockedDown ? TEXT("倒地") : TEXT("起身"));
}

void ATCCharacterBase::PlayCombatAnimAsset(const TCHAR* AssetPath, bool bFreezeFinalPose)
{
	USkeletalMeshComponent* SkelMesh = GetMesh();
	if (!SkelMesh || !SkelMesh->GetSkeletalMeshAsset() || IsRunningDedicatedServer())
	{
		return;
	}

	UAnimSequence* Seq = LoadObject<UAnimSequence>(nullptr, AssetPath);
	if (!Seq)
	{
		return;
	}

	// 位移只允许由代码驱动：动画若带根运动，会把胶囊推离格心并与关卡网格错位
	DisableAnimRootMotion();

	if (bFreezeFinalPose)
	{
		SkelMesh->PlayAnimation(Seq, false);
		return;
	}

	if (UAnimInstance* AnimInst = SkelMesh->GetAnimInstance())
	{
		AnimInst->PlaySlotAnimationAsDynamicMontage(Seq, FName(TEXT("DefaultSlot")), 0.1f, 0.15f, 1.f);
	}
}

UAnimInstance* ATCCharacterBase::GetAnimInstanceForPlayback() const
{
	USkeletalMeshComponent* SkelMesh = GetMesh();
	return SkelMesh ? SkelMesh->GetAnimInstance() : nullptr;
}

UAnimSequence* ATCCharacterBase::LoadAnimSlot(FName Slot) const
{
	if (ActiveVisualKey.IsNone() || ActiveVisualKey == FName(TEXT("Default")) || Slot.IsNone())
	{
		return nullptr;
	}
	const FString Key = ActiveVisualKey.ToString();
	const FString SlotName = Slot.ToString();
	const FString Path = FString::Printf(
		TEXT("/Game/Characters/Mixamo/%s/Anims/%s_TC_%s.%s_TC_%s"),
		*Key, *Key, *SlotName, *Key, *SlotName);
	return LoadObject<UAnimSequence>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
}

bool ATCCharacterBase::HasMixamoAnimBank() const
{
	return bMixamoAnimBank;
}

void ATCCharacterBase::BindAnimInstanceEvents()
{
	if (UAnimInstance* AnimInst = GetAnimInstanceForPlayback())
	{
		AnimInst->OnMontageEnded.RemoveAll(this);
		AnimInst->OnMontageEnded.AddDynamic(this, &ATCCharacterBase::HandleActionMontageEnded);
	}
}

UAnimMontage* ATCCharacterBase::PlayAnimSlot(FName Slot, float PlayRate, bool bLoop, bool bHoldLastFrame)
{
	if (!bMixamoAnimBank || IsRunningDedicatedServer())
	{
		return nullptr;
	}
	USkeletalMeshComponent* SkelMesh = GetMesh();
	if (!SkelMesh || !SkelMesh->GetSkeletalMeshAsset())
	{
		return nullptr;
	}
	UAnimSequence* Seq = LoadAnimSlot(Slot);
	if (!Seq)
	{
		return nullptr;
	}

	// 位移只由代码驱动，动画一律忽略根运动（与旧蒙太奇同一铁律）
	DisableAnimRootMotion();

	if (bHoldLastFrame)
	{
		SkelMesh->PlayAnimation(Seq, false);
		return nullptr;
	}

	UAnimInstance* AnimInst = SkelMesh->GetAnimInstance();
	if (!AnimInst)
	{
		return nullptr;
	}
	BindAnimInstanceEvents();
	UAnimMontage* Montage = AnimInst->PlaySlotAnimationAsDynamicMontage(
		Seq, FName(TEXT("DefaultSlot")), 0.12f, 0.18f, PlayRate, bLoop ? 999 : 1);
	if (bLoop)
	{
		LocomotionMontage = Montage;
		CurrentLocomotionSlot = Slot;
	}
	else if (Montage)
	{
		ActionMontage = Montage;
	}
	return Montage;
}

FName ATCCharacterBase::ResolveLocomotionSlot(float Speed2D, const FVector& LocalVelocity,
	bool bCombat, bool bCrouched, bool bRanged) const
{
	static const FName Idle(TEXT("Idle"));
	static const FName WalkF(TEXT("WalkF"));
	static const FName WalkB(TEXT("WalkB"));
	static const FName WalkL(TEXT("WalkL"));
	static const FName WalkR(TEXT("WalkR"));
	static const FName RunF(TEXT("RunF"));
	static const FName CrouchIdle(TEXT("CrouchIdle"));
	static const FName CrouchWalkF(TEXT("CrouchWalkF"));
	static const FName CombatIdle(TEXT("CombatIdle"));
	static const FName RangedIdle(TEXT("RangedIdle"));

	const bool bMoving = Speed2D > 12.f;
	if (bCrouched)
	{
		return bMoving ? CrouchWalkF : CrouchIdle;
	}
	if (bCombat)
	{
		// 战斗内只用持械待机/行走：弓手用瞄准待机，其余用单手武器架势。
		if (!bMoving)
		{
			return bRanged ? RangedIdle : CombatIdle;
		}
		return WalkF;
	}
	if (!bMoving)
	{
		return Idle;
	}
	if (Speed2D >= 420.f)
	{
		return RunF;
	}
	// 局部速度：X 前后、Y 左右（角色朝向即 X 轴）
	if (FMath::Abs(LocalVelocity.X) >= FMath::Abs(LocalVelocity.Y))
	{
		return LocalVelocity.X >= 0.f ? WalkF : WalkB;
	}
	return LocalVelocity.Y >= 0.f ? WalkR : WalkL;
}

void ATCCharacterBase::RefreshLocomotionAnim(bool bForce)
{
	if (!bMixamoAnimBank || bDeadAnimState)
	{
		return;
	}
	if (AbilitySystemComponent && AbilitySystemComponent->HasMatchingGameplayTag(TCTags::State::Prone))
	{
		return;
	}
	UAnimInstance* AnimInst = GetAnimInstanceForPlayback();
	if (!AnimInst)
	{
		return;
	}
	// 一次性动作播放期间不抢 DefaultSlot
	if (ActionMontage && AnimInst->Montage_IsPlaying(ActionMontage))
	{
		return;
	}

	UTCTurnManagerSubsystem* TurnManager = GetWorld()
		? GetWorld()->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
	const bool bCombat = TurnManager && TurnManager->IsInCombat();
	const bool bRanged = (ActiveVisualKey == FName(TEXT("GuardCrossbow")));
	const float Speed2D = GetVelocity().Size2D();
	const FVector LocalVelocity = GetActorTransform().InverseTransformVectorNoScale(GetVelocity());
	const FName Slot = ResolveLocomotionSlot(Speed2D, LocalVelocity, bCombat, bIsStealthMode, bRanged);

	// 武器收放：探索/潜行时收起，进战才拔出（BG3 的持械状态区分）
	const bool bForceShowForDemo = FParse::Param(FCommandLine::Get(), TEXT("TCDemoAnim"));
	if (MainHandProp && MainHandProp->GetStaticMesh())
	{
		MainHandProp->SetVisibility(bCombat || bForceShowForDemo, true);
	}
	if (OffHandProp && OffHandProp->GetStaticMesh())
	{
		OffHandProp->SetVisibility(bCombat || bForceShowForDemo, true);
	}

	if (!bForce && Slot == CurrentLocomotionSlot && LocomotionMontage && AnimInst->Montage_IsPlaying(LocomotionMontage))
	{
		return;
	}
	UAnimSequence* Seq = LoadAnimSlot(Slot);
	if (!Seq)
	{
		return;
	}

	static const FName WalkF(TEXT("WalkF"));
	static const FName WalkB(TEXT("WalkB"));
	static const FName WalkL(TEXT("WalkL"));
	static const FName WalkR(TEXT("WalkR"));
	static const FName RunF(TEXT("RunF"));
	static const FName CrouchWalkF(TEXT("CrouchWalkF"));

	float Rate = 1.f;
	if (Slot == WalkF || Slot == WalkB || Slot == WalkL || Slot == WalkR)
	{
		// Mixamo 标准步幅约 1.6m/s；角色基础行走 300cm/s，按比例升采样，减少脚底打滑
		Rate = FMath::Clamp(Speed2D / 165.f, 0.8f, 2.2f);
	}
	else if (Slot == RunF)
	{
		Rate = FMath::Clamp(Speed2D / 420.f, 0.9f, 1.7f);
	}
	else if (Slot == CrouchWalkF)
	{
		Rate = FMath::Clamp(Speed2D / 120.f, 0.8f, 1.9f);
	}

	// 同一 DefaultSlot 上切换：新蒙太奇会顶掉旧的，不再先 Stop（否则会闪回 ABP 的 Manny 站姿）
	LocomotionMontage = AnimInst->PlaySlotAnimationAsDynamicMontage(
		Seq, FName(TEXT("DefaultSlot")), 0.18f, 0.22f, Rate, 999);
	CurrentLocomotionSlot = Slot;
	UE_LOG(LogTCInteraction, Log, TEXT("[Anim] %s -> %s (speed=%.0f combat=%d crouch=%d rate=%.2f)"),
		*EntityId.ToString(), *Slot.ToString(), Speed2D, bCombat ? 1 : 0, bIsStealthMode ? 1 : 0, Rate);
}

void ATCCharacterBase::TickAnimState()
{
	if (!bMixamoAnimBank || bDeadAnimState)
	{
		return;
	}
	UAnimInstance* AnimInst = GetAnimInstanceForPlayback();
	if (AnimInst && ActionMontage && AnimInst->Montage_IsPlaying(ActionMontage))
	{
		return;
	}
	RefreshLocomotionAnim(false);
}

void ATCCharacterBase::HandleActionMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (!Montage || Montage != ActionMontage)
	{
		return;
	}
	ActionMontage = nullptr;
	// 动作收势后立刻回到移动/战斗待机，避免停在最后一帧
	RefreshLocomotionAnim(true);
}

void ATCCharacterBase::HandleCombatActionPerformed(FTCEntityId ActorId, FName AbilityId)
{
	if (!(ActorId == EntityId) || AbilityId.IsNone() || AbilityId == FName(TEXT("Move")))
	{
		return;
	}

	const FTCCombatActionDef* ActionDef = UTCCombatActionCatalog::FindActionDef(AbilityId);
	if (!ActionDef)
	{
		return;
	}

	// 无 Mixamo 动画库（默认 Manny / 旧检出）：仅动作表声明了 LegacyMeleeFallback 的动作回退到攻击轮换。
	if (!bMixamoAnimBank)
	{
		if (ActionDef->bLegacyMeleeFallback)
		{
			const FTCVisualProfile& Profile = ResolveVisualProfile(ResolveVisualKey());
			PlayCombatAnimAsset(Profile.AttackAnims[AttackAnimCycle % 4], false);
			AttackAnimCycle = (AttackAnimCycle + 1) % 4;
		}
		return;
	}

	if (ActionDef->AnimationSlots.Num() == 0)
	{
		return;
	}

	FName Slot = ActionDef->AnimationSlots[0];
	if (ActionDef->bCycleAnimationSlots && ActionDef->AnimationSlots.Num() > 1)
	{
		const int32 Count = ActionDef->AnimationSlots.Num();
		Slot = ActionDef->AnimationSlots[FMath::Abs(MixamoMeleeCycle) % Count];
		MixamoMeleeCycle = (MixamoMeleeCycle + 1) % Count;
	}

	const float Rate = FMath::Max(0.1f, ActionDef->AnimationRate);
	UE_LOG(LogTCInteraction, Log, TEXT("[Anim] %s action %s -> %s (rate=%.2f)"),
		*EntityId.ToString(), *AbilityId.ToString(), *Slot.ToString(), Rate);
	PlayAnimSlot(Slot, Rate, false, false);
}

void ATCCharacterBase::SetStealthMode(bool bEnable)
{
	if (!HasAuthority())
	{
		return;
	}

	if (bIsStealthMode == bEnable || bIsStanceTransitioning)
	{
		return;
	}

	bIsStealthMode = bEnable;
	bIsStanceTransitioning = true;

	// 1. 胶囊蹲伏/起身（bCanCrouch 已在构造中开启，否则 Crouch() 会被引擎直接拒绝）
	if (bEnable)
	{
		Crouch();
	}
	else
	{
		UnCrouch();
	}

	// 2. 切换移动动画蓝图：站立 ABP_Unarmed <-> 蹲伏 ABP_Crouch
	UpdateLocomotionAnimInstance();

	// 3. 播放过渡蒙太奇，过渡期间锁速，避免"蹲着滑行"
	if (bMixamoAnimBank)
	{
		// Mixamo 库自带蹲伏待机/行走，直接由状态机交叉淡入，不再播旧 Manny 蹲起过渡
		bIsStanceTransitioning = false;
		RefreshLocomotionAnim(true);
	}
	else
	{
		PlayStanceTransition(bEnable);
	}
	RefreshOverheadPlate();

	UE_LOG(LogTCInteraction, Log, TEXT("[Stance] %s %s（过渡 %.2fs）"),
		*EntityId.ToString(), bEnable ? TEXT("进入潜行") : TEXT("退出潜行"), 0.52f);
}

void ATCCharacterBase::UpdateLocomotionAnimInstance()
{
	USkeletalMeshComponent* SkelMesh = GetMesh();
	if (!SkelMesh)
	{
		return;
	}

	if (!DefaultLocomotionAnimClass && SkelMesh->GetAnimInstance())
	{
		DefaultLocomotionAnimClass = SkelMesh->GetAnimInstance()->GetClass();
	}

	if (bIsStealthMode)
	{
		if (!CrouchLocomotionAnimClass)
		{
			CrouchLocomotionAnimClass = LoadClass<UAnimInstance>(
				nullptr, ResolveVisualProfile(ResolveVisualKey()).CrouchAnimBPPath);
			// 蹲伏 ABP 缺失时回退默认（旧工程/资产丢失仍可潜行）
			if (!CrouchLocomotionAnimClass)
			{
				CrouchLocomotionAnimClass = LoadClass<UAnimInstance>(
					nullptr, ResolveVisualProfile(NAME_None).CrouchAnimBPPath);
			}
		}

		if (CrouchLocomotionAnimClass)
		{
			SkelMesh->SetAnimInstanceClass(CrouchLocomotionAnimClass);
			DisableAnimRootMotion();
			return;
		}

		UE_LOG(LogTCInteraction, Warning, TEXT("[Stance] 未找到 ABP_Crouch，退回站立动画（蹲伏姿态不可见）"));
	}

	if (DefaultLocomotionAnimClass)
	{
		SkelMesh->SetAnimInstanceClass(DefaultLocomotionAnimClass);
	}
	DisableAnimRootMotion();
}

void ATCCharacterBase::PlayStanceTransition(bool bToCrouch)
{
	USkeletalMeshComponent* SkelMesh = GetMesh();
	UAnimInstance* AnimInst = SkelMesh ? SkelMesh->GetAnimInstance() : nullptr;
	if (!AnimInst)
	{
		bIsStanceTransitioning = false;
		return;
	}

	// 蹲伏过渡 ~0.50s / 起身 ~0.52s（参考 CausalWorld 的速率与混合参数）
	const FTCVisualProfile& StanceProfile = ResolveVisualProfile(ResolveVisualKey());
	const TCHAR* SeqPath = bToCrouch ? StanceProfile.ToCrouchAnimPath : StanceProfile.FromCrouchAnimPath;

	UAnimSequence* TransSeq = LoadObject<UAnimSequence>(nullptr, SeqPath);
	if (!TransSeq)
	{
		// 档案动画缺失 → 回退默认过渡动画
		const FTCVisualProfile& Fallback = ResolveVisualProfile(NAME_None);
		TransSeq = LoadObject<UAnimSequence>(nullptr, bToCrouch ? Fallback.ToCrouchAnimPath : Fallback.FromCrouchAnimPath);
	}
	if (!TransSeq)
	{
		bIsStanceTransitioning = false;
		return;
	}

	const float PlayRate = bToCrouch ? 1.85f : 2.15f;
	AnimInst->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
	AnimInst->PlaySlotAnimationAsDynamicMontage(TransSeq, FName(TEXT("DefaultSlot")), 0.06f, 0.14f, PlayRate);

	const float TransDuration = FMath::Clamp(TransSeq->GetPlayLength() / PlayRate, 0.25f, 0.75f);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StanceTransitionTimer);
		// docs/02 §3.3：订阅与定时器一律弱引用，禁止裸 lambda 捕获 this（角色在过渡期内被销毁会悬垂）
		TWeakObjectPtr<ATCCharacterBase> WeakThis(this);
		World->GetTimerManager().SetTimer(StanceTransitionTimer, [WeakThis]()
		{
			if (ATCCharacterBase* Self = WeakThis.Get())
			{
				Self->bIsStanceTransitioning = false;
			}
		}, TransDuration, false);
	}
	else
	{
		bIsStanceTransitioning = false;
	}
}

void ATCCharacterBase::HandleDeath()
{
	if (!HasAuthority())
	{
		return;
	}

	if (AbilitySystemComponent)
	{
		// 已处于死亡状态则不重复处理：尸体掉落只允许入账一次
		if (AbilitySystemComponent->HasMatchingGameplayTag(TCTags::State::Dead))
		{
			return;
		}

		// 施法者阵亡：其施加在队友身上的专注效果一并结束
		AbilitySystemComponent->RemoveAllConcentrationEffects();
		// 标签变化 → HandleDeadTagChanged → ApplyDeadState(true)（移动 / 胶囊 / 死亡动画）
		AbilitySystemComponent->AddLooseGameplayTag(TCTags::State::Dead);
		// 死亡后清理"倒地昏迷"标签：姿势改由 Dead 接管，避免重复/来回切换
		AbilitySystemComponent->RemoveLooseGameplayTag(TCTags::State::Unconscious);
	}

	if (UWorld* World = GetWorld())
	{
		if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
		{
			Ledger->ConvertDeadNPCToCorpse(EntityId);
			const FName CorpseId(*FString::Printf(TEXT("Corpse_%s"), *EntityId.ToString()));
			Ledger->AddItemToContainer(CorpseId, FName(TEXT("Item_Gold")), 10);
			if (EntityId.Id == FName(TEXT("NPC_DockGuard_01")))
			{
				Ledger->AddItemToContainer(CorpseId, FName(TEXT("Key_DockGate")), 1);
				Ledger->AddItemToContainer(CorpseId, FName(TEXT("Potion_Healing")), 1);
			}
			else if (EntityId.Id == FName(TEXT("NPC_DockGuard_02")))
			{
				Ledger->AddItemToContainer(CorpseId, FName(TEXT("Weapon_LightCrossbow")), 1);
				Ledger->AddItemToContainer(CorpseId, FName(TEXT("Bomb_AlchemistFire")), 1);
			}

			FTCWorldEvent DeathEvent;
			DeathEvent.EventTag = TCTags::WorldEvent::EntityDied;
			DeathEvent.InstigatorId = EntityId;
			DeathEvent.TargetId = EntityId;
			Ledger->EmitWorldEvent(DeathEvent);
		}
	}

	RefreshOverheadPlate();

	UE_LOG(LogTCInteraction, Log, TEXT("[Character] %s 阵亡，已转尸体容器 Corpse_%s"),
		*EntityId.ToString(), *EntityId.ToString());
}

void ATCCharacterBase::EnterDowned()
{
	if (!HasAuthority() || !AttributeSet || !AbilitySystemComponent)
	{
		return;
	}

	// 已阵亡或已倒地则不重复处理（避免每帧/多次伤害重复重置豁免进度）
	if (AbilitySystemComponent->HasMatchingGameplayTag(TCTags::State::Dead)
		|| AbilitySystemComponent->HasMatchingGameplayTag(TCTags::State::Unconscious))
	{
		return;
	}

	// 倒地濒死：生命保持 0，追加昏迷标签（不可行动、可被治疗救起、回合开始掷死亡豁免）
	DeathSaveSuccesses = 0;
	DeathSaveFailures = 0;
	bDeathSaveStable = false;
	DeathSaveRollIndex = 0;

	AbilitySystemComponent->RemoveAllConcentrationEffects();
	AbilitySystemComponent->AddLooseGameplayTag(TCTags::State::Unconscious);

	RefreshOverheadPlate();

	UE_LOG(LogTCInteraction, Log, TEXT("[Character] %s 倒地濒死（等待死亡豁免 / 治疗）"), *EntityId.ToString());
}

ETCDeathSaveResult ATCCharacterBase::RollDeathSave()
{
	if (!HasAuthority() || !AttributeSet || !AbilitySystemComponent || !IsDowned())
	{
		return ETCDeathSaveResult::None;
	}
	// 已稳定：不再恶化，也不再掷骰（等待被治疗或战后自动起身）
	if (bDeathSaveStable)
	{
		return ETCDeathSaveResult::None;
	}

	// 确定性骰面：存档种子 ^ GUID ^ (豁免序号)。同档同序可复现，避免读档反复刷豁免。
	int64 SaveSeed = 0;
	if (const UWorld* World = GetWorld())
	{
		if (const UGameInstance* GI = World->GetGameInstance())
		{
			if (const UTCSaveSubsystem* SaveSub = GI->GetSubsystem<UTCSaveSubsystem>())
			{
				SaveSeed = SaveSub->GetSaveSeed();
			}
		}
	}
	++DeathSaveRollIndex;
	const FName Context(*FString::Printf(TEXT("DeathSave:%d"), DeathSaveRollIndex));
	const int64 Seed = FTCDeterministicRandom::MakeSeed(SaveSeed, EntityId.DeterministicGuid, Context);
	const int32 Roll = FTCDeterministicRandom::RollDie(20, Seed);

	ETCDeathSaveResult Result = ETCDeathSaveResult::Failure;
	if (Roll == 20)
	{
		// 自然 20：以 1 HP 苏醒
		DeathSaveSuccesses = 0;
		DeathSaveFailures = 0;
		bDeathSaveStable = false;
		AttributeSet->SetHealth(1.f);
		AbilitySystemComponent->RemoveLooseGameplayTag(TCTags::State::Unconscious);
		Result = ETCDeathSaveResult::Revived;
	}
	else
	{
		if (Roll == 1)
		{
			DeathSaveFailures += 2;
			Result = ETCDeathSaveResult::CriticalFailure;
		}
		else if (Roll >= 10)
		{
			DeathSaveSuccesses += 1;
			Result = ETCDeathSaveResult::Success;
		}
		else
		{
			DeathSaveFailures += 1;
			Result = ETCDeathSaveResult::Failure;
		}

		if (DeathSaveFailures >= 3)
		{
			HandleDeath();
			Result = ETCDeathSaveResult::Dead;
		}
		else if (DeathSaveSuccesses >= 3)
		{
			bDeathSaveStable = true;
			Result = ETCDeathSaveResult::Stabilized;
		}
	}

	RefreshOverheadPlate();
	UE_LOG(LogTCInteraction, Log, TEXT("[Character] %s 死亡豁免掷出 %d（成功 %d / 失败 %d）→ 结果 %d"),
		*EntityId.ToString(), Roll, DeathSaveSuccesses, DeathSaveFailures, static_cast<int32>(Result));
	return Result;
}

ETCDeathSaveResult ATCCharacterBase::ApplyFinishingBlow(int32 FailureCount)
{
	if (!HasAuthority() || !IsDowned())
	{
		return ETCDeathSaveResult::None;
	}

	// 补刀会打断稳定状态：任何新的致命伤都必须重新面对死亡豁免。
	DeathSaveSuccesses = 0;
	bDeathSaveStable = false;
	DeathSaveFailures = FMath::Clamp(DeathSaveFailures + FMath::Max(1, FailureCount), 0, 3);

	ETCDeathSaveResult Result = ETCDeathSaveResult::Failure;
	if (DeathSaveFailures >= 3)
	{
		HandleDeath();
		Result = ETCDeathSaveResult::Dead;
	}

	RefreshOverheadPlate();
	UE_LOG(LogTCInteraction, Log, TEXT("[Character] %s 遭补刀（失败 %d/3）→ 结果 %d"),
		*EntityId.ToString(), DeathSaveFailures, static_cast<int32>(Result));
	return Result;
}

void ATCCharacterBase::FinalizeDeferredInitialization()
{
	if (!bInitDeferred)
	{
		return;
	}
	bInitDeferred = false;

	// 此时目录里已经是车卡选定的角色卡，属性/动作集/装备/外观都按它来
	ApplyBaseAttributes();
	InitStarterEquipmentAndInventory();
	SyncArmorClassFromEquipment();
	ApplyCharacterVisuals();
	RefreshWeaponVisuals();

	UE_LOG(LogTCInteraction, Log, TEXT("[Creation] %s 完成延后初始化（%s）"),
		*EntityId.ToString(), *GetName());
}

void ATCCharacterBase::InitStarterEquipmentAndInventory()
{
	if (!HasAuthority() || !EntityId.IsValid())
	{
		return;
	}

	UWorld* World = GetWorld();
	UTCWorldLedgerSubsystem* Ledger = World ? World->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr;
	if (!Ledger)
	{
		return;
	}

	// 仅在尚未装配过装备时写入初始配置（保护读档结果）；配置来自敌我共用的角色种子表
	const FTCEquipmentLoadout Existing = Ledger->GetEquipmentLoadout(EntityId);
	const FTCCharacterSeed* Seed = UTCItemCatalog::FindCharacterSeed(EntityId);
	if (Existing.Slots.Num() == 0 && Seed)
	{
		for (const TPair<ETCEquipSlot, FName>& Pair : Seed->Equipment)
		{
			if (Pair.Key != ETCEquipSlot::None && !Pair.Value.IsNone())
			{
				Ledger->SetEquippedItem(EntityId, Pair.Key, Pair.Value);
			}
		}

		// 只有小队持有共享背包；敌人的物资留在自己的容器里（阵亡后从尸体搜刮）
		if (Seed->bUsesPartyInventory && Ledger->GetContainer(FName(TEXT("Player_Inventory"))) == nullptr)
		{
			for (const TPair<FName, int32>& Item : Seed->StartingItems)
			{
				Ledger->AddItemToContainer(FName(TEXT("Player_Inventory")), Item.Key, Item.Value);
			}
		}
		else if (!Seed->bUsesPartyInventory && Seed->StartingItems.Num() > 0)
		{
			const FName OwnContainer(*FString::Printf(TEXT("Container_%s"), *EntityId.Id.ToString()));
			if (Ledger->GetContainer(OwnContainer) == nullptr)
			{
				for (const TPair<FName, int32>& Item : Seed->StartingItems)
				{
					Ledger->AddItemToContainer(OwnContainer, Item.Key, Item.Value);
				}
			}
		}
	}

	SyncArmorClassFromEquipment();
}

void ATCCharacterBase::SyncArmorClassFromEquipment()
{
	if (!HasAuthority() || !AttributeSet || !AbilitySystemComponent || !EntityId.IsValid())
	{
		return;
	}

	const FTCEquipmentLoadout Loadout = GetWorld() && GetWorld()->GetSubsystem<UTCWorldLedgerSubsystem>()
		? GetWorld()->GetSubsystem<UTCWorldLedgerSubsystem>()->GetEquipmentLoadout(EntityId)
		: FTCEquipmentLoadout();

	// 装备栏清空（卸光装备）时也要回落到天然 AC，不能提前返回保留穿甲值；
	// 兜底值同样不能用"当前 AC"，那是上一次穿甲计算的结果，会导致卸甲后 AC 卡住、盾/饰品加值重复叠加。
	const int32 DexMod = UTCRuleResolver::GetAbilityModifierFromASC(AbilitySystemComponent, TCTags::Ability::Dexterity);
	const int32 ComputedAC = UTCItemCatalog::ComputeArmorClassWithEquipment(this, EntityId, DexMod, INDEX_NONE, ETCCoverLevel::None, nullptr);
	AttributeSet->SetArmorClass(static_cast<float>(ComputedAC));
}

void ATCCharacterBase::RefreshWeaponVisuals()
{
	if (!MainHandProp || !OffHandProp)
	{
		return;
	}
	USkeletalMeshComponent* SkelMesh = GetMesh();
	UTCWorldLedgerSubsystem* Ledger = GetWorld()
		? GetWorld()->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr;
	if (!SkelMesh || !SkelMesh->GetSkeletalMeshAsset() || !Ledger || !EntityId.IsValid())
	{
		return;
	}

	const FName MainHand = Ledger->GetEquippedItem(EntityId, ETCEquipSlot::MainHand);

	auto ResolveBone = [SkelMesh](const TCHAR* A, const TCHAR* B, const TCHAR* C) -> FName
	{
		for (const TCHAR* Candidate : { A, B, C })
		{
			if (SkelMesh->GetBoneIndex(FName(Candidate)) != INDEX_NONE)
			{
				return FName(Candidate);
			}
		}
		return NAME_None;
	};
	const FName RightHand = ResolveBone(
		TEXT("mixamorig_RightHand"), TEXT("mixamorig:RightHand"), TEXT("hand_r"));

	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UMaterialInterface* PropMat = LoadObject<UMaterialInterface>(
		nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	auto ApplyProp = [PropMat](UStaticMeshComponent* Comp, UStaticMesh* MeshAsset, FName Bone,
		const FVector& Scale, const FVector& Loc, const FRotator& Rot, USkeletalMeshComponent* Skel)
	{
		if (!Comp || !MeshAsset || Bone.IsNone() || !Skel)
		{
			if (Comp)
			{
				Comp->SetVisibility(false);
			}
			return;
		}
		Comp->SetStaticMesh(MeshAsset);
		if (PropMat)
		{
			Comp->SetMaterial(0, PropMat);
		}
		Comp->AttachToComponent(Skel, FAttachmentTransformRules::KeepRelativeTransform, Bone);
		Comp->SetRelativeScale3D(Scale);
		Comp->SetRelativeLocation(Loc);
		Comp->SetRelativeRotation(Rot);
		Comp->SetVisibility(true, true);
		Comp->SetHiddenInGame(false);
	};

	// 主手：长剑 / 短匕 / 钉头锤 / 轻弩（全部低多边形代理，尺寸按 100cm 基础网格缩放）
	FVector MainScale(0.045f, 0.72f, 0.022f);
	FVector MainLoc(0.f, 30.f, 0.f);
	FRotator MainRot(32.f, 0.f, 0.f); // 手骨 Y 朝下，前倾 32° 让剑尖离地
	UStaticMesh* MainMesh = Cube;
	if (MainHand == FName(TEXT("Weapon_Dagger")))
	{
		MainScale = FVector(0.035f, 0.32f, 0.018f);
		MainLoc = FVector(0.f, 14.f, 0.f);
	}
	else if (MainHand == FName(TEXT("Weapon_Mace")))
	{
		MainMesh = Cylinder;
		MainScale = FVector(0.065f, 0.42f, 0.065f);
		MainLoc = FVector(0.f, 18.f, 0.f);
	}
	else if (MainHand == FName(TEXT("Weapon_LightCrossbow")))
	{
		MainScale = FVector(0.07f, 0.30f, 0.10f);
		MainLoc = FVector(0.f, 14.f, 0.f);
		MainRot = FRotator(0.f, 0.f, 90.f);
	}
	else if (MainHand.IsNone())
	{
		MainMesh = nullptr;
	}
	ApplyProp(MainHandProp, MainMesh, RightHand, MainScale, MainLoc, MainRot, SkelMesh);

	// 副手：本项目没有盾牌网格；圆盾代理在低模比例下像一块平板，先不显示，避免视觉噪音
	OffHandProp->SetVisibility(false);
}

void ATCCharacterBase::InitOverheadPlate()
{
	if (!OverheadPlateComponent
		|| IsRunningDedicatedServer()
		|| FParse::Param(FCommandLine::Get(), TEXT("nullrhi"))
		|| FParse::Param(FCommandLine::Get(), TEXT("TCVisualProbes")))
	{
		return;
	}

	OverheadPlateBox = SNew(SVerticalBox);
	OverheadPlateComponent->SetSlateWidget(OverheadPlateBox.ToSharedRef());
	OverheadPlateComponent->SetVisibility(true);
	RefreshOverheadPlate();
}

void ATCCharacterBase::RefreshOverheadPlate()
{
	if (!OverheadPlateBox.IsValid() || !OverheadPlateComponent)
	{
		return;
	}

	OverheadPlateBox->ClearChildren();

	// 阵亡（真死）才隐藏铭牌；倒地濒死仍需显示（让玩家看到"濒死"状态与豁免进度）
	const bool bTrulyDead = AbilitySystemComponent
		&& AbilitySystemComponent->HasMatchingGameplayTag(TCTags::State::Dead);
	if (bTrulyDead)
	{
		OverheadPlateComponent->SetVisibility(false);
		return;
	}
	OverheadPlateComponent->SetVisibility(true);

	const float HP = AttributeSet ? AttributeSet->GetHealth() : 0.f;
	const float MaxHP = AttributeSet ? FMath::Max(1.f, AttributeSet->GetMaxHealth()) : 1.f;
	const float TempHP = AttributeSet ? AttributeSet->GetTempHealth() : 0.f;
	const int32 AC = AttributeSet ? FMath::RoundToInt(AttributeSet->GetArmorClass()) : 10;

	const bool bIsParty = (AssignedPlayerIndex >= 0);
	const UWorld* World = GetWorld();
	const UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
	const bool bActiveTurn = TurnManager && TurnManager->IsInCombat() && (TurnManager->GetActiveEntityId() == EntityId);

	const FLinearColor BarColor = bIsParty
		? FLinearColor(0.25f, 0.85f, 0.45f, 1.f)
		: FLinearColor(0.88f, 0.24f, 0.24f, 1.f);
	const FLinearColor BorderColor = bActiveTurn
		? FLinearColor(1.0f, 0.85f, 0.30f, 1.f)
		: (bIsParty ? FLinearColor(0.32f, 0.62f, 0.92f, 0.85f) : FLinearColor(0.70f, 0.22f, 0.22f, 0.85f));

	const float Ratio = FMath::Clamp(HP / MaxHP, 0.f, 1.f);
	constexpr float BarWidth = 86.f;

	FString StatusSuffix;
	if (bIsStealthMode)
	{
		StatusSuffix += TEXT(" [潜行]");
	}
	if (AbilitySystemComponent)
	{
		if (IsDowned())
		{
			StatusSuffix += bDeathSaveStable
				? TEXT(" [濒死·稳定]")
				: FString::Printf(TEXT(" [濒死 成%d/败%d]"), DeathSaveSuccesses, DeathSaveFailures);
		}
		if (AbilitySystemComponent->HasMatchingGameplayTag(TCTags::State::Prone)) StatusSuffix += TEXT(" [倒地]");
		if (AbilitySystemComponent->HasMatchingGameplayTag(TCTags::State::Burning)) StatusSuffix += TEXT(" [燃烧]");
		if (AbilitySystemComponent->HasMatchingGameplayTag(TCTags::State::Bless)) StatusSuffix += TEXT(" [祝福]");
		if (AbilitySystemComponent->HasMatchingGameplayTag(TCTags::State::Dodging)) StatusSuffix += TEXT(" [回避]");
	}

	const FString DisplayName = UTCItemCatalog::GetCharacterProfile(EntityId).DisplayName + StatusSuffix;

	OverheadPlateBox->AddSlot()
	.AutoHeight()
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
		.BorderBackgroundColor(BorderColor)
		.Padding(FMargin(1.f))
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(FLinearColor(0.02f, 0.03f, 0.05f, 0.85f))
			.Padding(FMargin(6.f, 3.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("%s%s"), bActiveTurn ? TEXT("▶ ") : TEXT(""), *DisplayName)))
					.ColorAndOpacity(FSlateColor(bActiveTurn ? FLinearColor(1.f, 0.88f, 0.40f) : FLinearColor(0.95f, 0.96f, 0.98f)))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 2.f, 0.f, 0.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SBox)
						.WidthOverride(BarWidth)
						.HeightOverride(5.f)
						[
							SNew(SBorder)
							.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
							.BorderBackgroundColor(FLinearColor(0.08f, 0.09f, 0.12f, 1.f))
							.Padding(FMargin(1.f))
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth()
								[
									SNew(SBox)
									.WidthOverride(BarWidth * Ratio)
									[
										SNew(SBorder)
										.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
										.BorderBackgroundColor(BarColor)
									]
								]
							]
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(5.f, 0.f, 0.f, 0.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(TempHP > 0.f
							? FString::Printf(TEXT("%.0f+%.0f/%.0f · AC%d"), HP, TempHP, MaxHP, AC)
							: FString::Printf(TEXT("%.0f/%.0f · AC%d"), HP, MaxHP, AC)))
						.ColorAndOpacity(FSlateColor(FLinearColor(0.75f, 0.80f, 0.88f)))
					]
				]
			]
		]
	];
}

TArray<FTCAffordanceOption> ATCCharacterBase::GetAffordanceOptions(const FTCEntityId& InteractorId) const
{
	TArray<FTCAffordanceOption> Options;
	if (InteractorId == EntityId)
	{
		return Options;
	}

	if (IsDowned())
	{
		// 倒地队友不是尸体：不提供"搜刮尸体"，仅提供查看（治疗走战斗技能目标）
		FTCAffordanceOption Inspect;
		Inspect.VerbId = FName(TEXT("Inspect"));
		Inspect.DisplayLabel = NSLOCTEXT("TC", "VerbInspectDowned", "查看（倒地濒死）");
		Options.Add(Inspect);
		return Options;
	}

	if (!IsCombatAlive())
	{
		FTCAffordanceOption Loot;
		Loot.VerbId = FName(TEXT("Loot"));
		Loot.DisplayLabel = NSLOCTEXT("TC", "VerbLootCorpse", "搜刮尸体");
		Options.Add(Loot);

		FTCAffordanceOption Inspect;
		Inspect.VerbId = FName(TEXT("Inspect"));
		Inspect.DisplayLabel = NSLOCTEXT("TC", "VerbInspectCorpse", "验尸");
		Inspect.SkillTag = TCTags::Skill::Medicine;
		Inspect.DC = 10;
		Options.Add(Inspect);
		return Options;
	}

	if (FactionTag != TCTags::Faction::Player)
	{
		const UWorld* World = GetWorld();
		const UTCTurnManagerSubsystem* TurnManager = World ? World->GetSubsystem<UTCTurnManagerSubsystem>() : nullptr;
		const UTCWorldLedgerSubsystem* Ledger = World ? World->GetSubsystem<UTCWorldLedgerSubsystem>() : nullptr;
		const bool bInCombat = TurnManager && TurnManager->IsInCombat();
		const bool bHostile = Ledger && Ledger->GetNPCAlertLevel(EntityId) == ETCAlertLevel::Hostile;

		if (!bInCombat && !bHostile && !DialogueScriptPath.IsEmpty())
		{
			FTCAffordanceOption Talk;
			Talk.VerbId = FName(TEXT("Talk"));
			Talk.DisplayLabel = NSLOCTEXT("TC", "VerbTalk", "交谈");
			Options.Add(Talk);
		}

		if (!bInCombat)
		{
			FTCAffordanceOption Pickpocket;
			Pickpocket.VerbId = FName(TEXT("Pickpocket"));
			Pickpocket.DisplayLabel = NSLOCTEXT("TC", "VerbPickpocket", "扒窃");
			Pickpocket.SkillTag = TCTags::Skill::SleightOfHand;
			Pickpocket.DC = 12;
			Options.Add(Pickpocket);

			FTCAffordanceOption AttackOpt;
			AttackOpt.VerbId = FName(TEXT("Attack"));
			AttackOpt.DisplayLabel = NSLOCTEXT("TC", "VerbAttackNPC", "攻击（进入战斗）");
			Options.Add(AttackOpt);
		}
	}

	return Options;
}

bool ATCCharacterBase::Server_ExecuteAffordance(const FTCEntityId& InteractorId, FName VerbId)
{
	if (!HasAuthority())
	{
		return false;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	// 服务端距离校验：搜刮 / 交谈 / 扒窃都要求交互者贴身（约 1 格内），客户端只表达意图
	const bool bNeedsReach = VerbId == FName(TEXT("Loot")) || VerbId == FName(TEXT("Talk")) || VerbId == FName(TEXT("Pickpocket"));
	if (bNeedsReach)
	{
		ATCCharacterBase* Interactor = nullptr;
		if (UTCCharacterRegistrySubsystem* ReachRegistry = World->GetSubsystem<UTCCharacterRegistrySubsystem>())
		{
			Interactor = Cast<ATCCharacterBase>(ReachRegistry->FindCharacter(InteractorId));
		}
		if (!Interactor || FVector::Dist2D(GetActorLocation(), Interactor->GetActorLocation()) > ATCInteractableActor::InteractReachCm)
		{
			UE_LOG(LogTCInteraction, Log, TEXT("[Character] %s 距离过远，拒绝执行 %s 于 %s"),
				*InteractorId.ToString(), *VerbId.ToString(), *EntityId.ToString());
			if (ITCCombatFeedbackSink* ReachSink = TCGetCombatFeedbackSink(this))
			{
				ReachSink->PushCombatFeedback(NSLOCTEXT("TC", "InteractOutOfRangeCharacter", "距离太远，无法交互（需在 1 格内）"), true);
			}
			return false;
		}
	}

	if (VerbId == FName(TEXT("Loot")) && !IsCombatAlive() && !IsDowned())
	{
		if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
		{
			const FName CorpseId(*FString::Printf(TEXT("Corpse_%s"), *EntityId.ToString()));
			const int32 Moved = Ledger->LootAllItems(CorpseId, FName(TEXT("Player_Inventory")));
			if (Moved > 0)
			{
				FTCWorldEvent LootEvent;
				LootEvent.EventTag = TCTags::WorldEvent::ItemMoved;
				LootEvent.InstigatorId = InteractorId;
				LootEvent.TargetId = EntityId;
				LootEvent.PayloadName = CorpseId;
				LootEvent.PayloadInt = Moved;
				Ledger->EmitWorldEvent(LootEvent);
			}
			UE_LOG(LogTCInteraction, Log, TEXT("[Character] %s 搜刮尸体 %s：获得 %d 种物品"),
				*InteractorId.ToString(), *CorpseId.ToString(), Moved);
			return Moved > 0;
		}
		return false;
	}

	if (VerbId == FName(TEXT("Attack")) && IsCombatAlive())
	{
		if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
		{
			Ledger->SetNPCAlertLevel(EntityId, ETCAlertLevel::Hostile);
		}
		bool bAmbushSurprise = false;
		if (UTCCharacterRegistrySubsystem* AmbushRegistry = World->GetSubsystem<UTCCharacterRegistrySubsystem>())
		{
			if (const ATCCharacterBase* Attacker = Cast<ATCCharacterBase>(AmbushRegistry->FindCharacter(InteractorId)))
			{
				// 偷袭成立需要"潜行姿态 + 目标此刻看不见攻击者"：蹲着当面动手不算偷袭
				bAmbushSurprise = Attacker->IsStealthMode();
				if (bAmbushSurprise)
				{
					if (ITCGridQueryService* StealthGrid = TCGetGridQueryService(this))
					{
						const FTCStealthVisionResult TargetVision = StealthGrid->QueryStealthDetection(
							GetActorLocation(), GetActorForwardVector(), Attacker->GetActorLocation());
						if (TargetVision.bDetected && TargetVision.DistanceCm <= 500.f)
						{
							bAmbushSurprise = false;
						}
					}
				}
			}
		}
		if (ITCCombatTriggerService* CombatTrigger = TCGetCombatTriggerService(this))
		{
			UE_LOG(LogTCInteraction, Log, TEXT("[Character] %s 主动攻击 %s（突袭=%s），触发遭遇战 Enc_VS_DockGate"),
				*InteractorId.ToString(), *EntityId.ToString(), bAmbushSurprise ? TEXT("true") : TEXT("false"));
			CombatTrigger->TriggerEncounter(FName(TEXT("Enc_VS_DockGate")), InteractorId, bAmbushSurprise);
			return true;
		}
		return false;
	}

	if (VerbId == FName(TEXT("Talk")) && IsCombatAlive())
	{
		if (UTCDialogueManagerSubsystem* DialogueManager = World->GetSubsystem<UTCDialogueManagerSubsystem>())
		{
			return DialogueManager->StartDialogueByPath(DialogueScriptPath, EntityId.Id, EntityId, InteractorId);
		}
		return false;
	}

	if (VerbId == FName(TEXT("Pickpocket")) && IsCombatAlive())
	{
		ITCRuleQueryService* Rules = TCGetRuleQueryService(this);
		UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>();
		if (!Rules || !Ledger)
		{
			return false;
		}

		const int32 PassivePerception = Rules->GetPassiveSkillScore(EntityId, TCTags::Skill::Perception);
		FTCRollRequest Request;
		Request.RollerId = InteractorId;
		Request.CheckOrSkillTag = TCTags::Skill::SleightOfHand;
		Request.DC = FMath::Max(10, PassivePerception);
		Request.ContextSeedKey = FName(*FString::Printf(TEXT("Pickpocket:%s"), *EntityId.ToString()));

		const FTCRollResult Result = Rules->ExecuteDeterministicRoll(Request);
		if (Result.bSuccess)
		{
			if (EntityId.Id == FName(TEXT("NPC_DockGuard_01")))
			{
				Ledger->AddItemToContainer(FName(TEXT("Player_Inventory")), FName(TEXT("Key_DockGate")), 1);
			}
			UE_LOG(LogTCInteraction, Log, TEXT("[Character] %s 扒窃 %s 成功"), *InteractorId.ToString(), *EntityId.ToString());
			return true;
		}

		// Fail-Forward：初犯升 Suspicious，再犯升 Hostile 并入战
		const ETCAlertLevel CurrentAlert = Ledger->GetNPCAlertLevel(EntityId);
		if (CurrentAlert == ETCAlertLevel::Calm)
		{
			Ledger->SetNPCAlertLevel(EntityId, ETCAlertLevel::Suspicious);
			UE_LOG(LogTCInteraction, Log, TEXT("[Character] %s 扒窃 %s 失败，警戒升为 Suspicious"),
				*InteractorId.ToString(), *EntityId.ToString());
		}
		else
		{
			Ledger->SetNPCAlertLevel(EntityId, ETCAlertLevel::Hostile);
			if (ITCCombatTriggerService* CombatTrigger = TCGetCombatTriggerService(this))
			{
				CombatTrigger->TriggerEncounter(FName(TEXT("Enc_VS_DockGate")), InteractorId, false);
			}
		}
		return false;
	}

	return false;
}
