// Copyright TheChiBaCity. All Rights Reserved.

#include "TCCharacterCreationSubsystem.h"

#include "TCCharacterBase.h"
#include "TCItemCatalog.h"
#include "TCLog.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"

void UTCCharacterCreationSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	bPending = false;
	bCreatedThisSession = false;

	// 每次 GameInstance 起来都从干净状态开始：PIE 反复启动时不会带着上一局的卡
	UTCItemCatalog::ResetPlayerCharacterCard();
}

bool UTCCharacterCreationSubsystem::ShouldPromptAtStart() const
{
	if (bPending || bCreatedThisSession)
	{
		return false;
	}

	// 已有玩家卡（例如读档恢复）就不再问
	if (UTCItemCatalog::HasPlayerCharacterCard())
	{
		return false;
	}

	// 无头回归 / 视觉探针 / 专用服务器都不弹面板
	if (FParse::Param(FCommandLine::Get(), TEXT("TCRunRegression"))
		|| FParse::Param(FCommandLine::Get(), TEXT("nullrhi"))
		|| FParse::Param(FCommandLine::Get(), TEXT("TCVisualProbes"))
		|| FParse::Param(FCommandLine::Get(), TEXT("TCDemoSkipCreation")))
	{
		return false;
	}

	const UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return false;
	}

	return World->IsGameWorld();
}

void UTCCharacterCreationSubsystem::MarkPending()
{
	bPending = true;
	UE_LOG(LogTCInteraction, Log, TEXT("[Creation] 本局进入车卡流程"));
}

bool UTCCharacterCreationSubsystem::IsCreationFlowActive() const
{
	return bPending || ShouldPromptAtStart();
}

bool UTCCharacterCreationSubsystem::ShouldDeferCharacter(const FName& EntityId) const
{
	// 只延后玩家主控角色；队友与敌人照旧立即初始化（它们的卡来自 CSV/资产）
	return EntityId == FName(TEXT("Party_Investigator")) && IsCreationFlowActive();
}

void UTCCharacterCreationSubsystem::ConfirmWithCard(const FTCCharacterCard& Card)
{
	// 车卡是玩家本局的显式选择：最后写入，覆盖 CSV/资产/内置
	UTCItemCatalog::ApplyPlayerCharacterCard(Card);

	bPending = false;
	bCreatedThisSession = true;

	FinalizeAllDeferred();

	UE_LOG(LogTCInteraction, Log, TEXT("[Creation] 角色卡已应用：%s（%s）"),
		*Card.DisplayName, *Card.ClassName);
}

void UTCCharacterCreationSubsystem::SkipWithDefault()
{
	bPending = false;
	bCreatedThisSession = true;
	FinalizeAllDeferred();
	UE_LOG(LogTCInteraction, Log, TEXT("[Creation] 跳过车卡，沿用内置角色卡"));
}

void UTCCharacterCreationSubsystem::RestoreFromSave(const FTCCharacterCard& Card)
{
	UTCItemCatalog::ApplyPlayerCharacterCard(Card);
	bPending = false;
	bCreatedThisSession = true;
	UE_LOG(LogTCInteraction, Log, TEXT("[Creation] 从存档恢复角色卡：%s"), *Card.ClassId.ToString());
}

void UTCCharacterCreationSubsystem::FinalizeAllDeferred()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// 车卡之前角色被"按住"不初始化（见 ATCCharacterBase::BeginPlay）；
	// 这里一次性补上属性与装备，避免出现"先装了默认装备再清空重装"的时序问题。
	for (TActorIterator<ATCCharacterBase> It(World); It; ++It)
	{
		if (IsValid(*It) && It->IsInitDeferred())
		{
			It->FinalizeDeferredInitialization();
		}
	}
}
