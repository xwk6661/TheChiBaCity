// Copyright TheChiBaCity. All Rights Reserved.

#include "TCPartyCharacter.h"
#include "TCAbilitySystemComponent.h"
#include "TCCombatMovementComponent.h"
#include "TCExplorationMovementComponent.h"
#include "TCGameplayTags.h"
#include "TCLog.h"

ATCPartyCharacter::ATCPartyCharacter()
{
	FactionTag = TCTags::Faction::Player;
	AssignedPlayerIndex = 0;

	// 铁律：小队角色只能被玩家控制器接管，禁止引擎自动生成 AIController。
	// 历史 bug：PlacedInWorldOrSpawned 会让关卡内静态小队角色在 BeginPlay 前就被 AIController 附身，
	// 导致 ATCGameMode 的"无控制器才接管"条件永远不成立 -> 玩家拿到 EntityId 为空的占位 Pawn。
	AutoPossessAI = EAutoPossessAI::Disabled;
	AIControllerClass = nullptr;

	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);

	CreateDefaultSubobject<UTCExplorationMovementComponent>(TEXT("ExplorationMovement"));
	CreateDefaultSubobject<UTCCombatMovementComponent>(TEXT("CombatMovement"));
}

void ATCPartyCharacter::BeginPlay()
{
	Super::BeginPlay();

	if (AssignedPlayerIndex < 0)
	{
		AssignedPlayerIndex = DefaultPlayerIndex;
	}

	// 兜底：接管失败时生成的占位 Pawn 没有 EntityId，会导致注册表查不到、攻击/对话/遭遇全部失效。
	// 正常路径应由 ATCGameMode 接管关卡内的静态小队角色（带真实 EntityId），此处仅保证不空身份。
	if (!EntityId.IsValid())
	{
		EntityId = FTCEntityId::FromString(FString::Printf(TEXT("Party_P%d"), FMath::Max(0, AssignedPlayerIndex)));
		RegisterWithSubsystems();
		UE_LOG(LogTCInteraction, Warning,
			TEXT("[Party] 接管失败，占位角色回填兜底身份 %s（检查关卡内是否存在 AssignedPlayerIndex=%d 的静态小队角色）"),
			*EntityId.ToString(), AssignedPlayerIndex);
	}

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->ConfigureForPartyMember();
	}
}

void ATCPartyCharacter::AssignToPlayer(int32 NewPlayerIndex, APlayerController* NewOwnerController)
{
	if (!HasAuthority())
	{
		return;
	}

	AssignedPlayerIndex = NewPlayerIndex;
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->SetOwnerActor(NewOwnerController ? NewOwnerController : GetController());
	}

	UE_LOG(LogTCInteraction, Log, TEXT("[Party] %s 归属玩家 %d"), *EntityId.ToString(), NewPlayerIndex);
}
