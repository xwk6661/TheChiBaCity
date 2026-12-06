// Copyright TheChiBaCity. All Rights Reserved.
// 开场车卡流程（GameInstance 级）：关卡开始前决定玩家角色卡，角色初始化因此延后一次。
//
// 为什么放在 GameInstance 而不是 GameMode：
//   `ATCCharacterBase::BeginPlay` 需要知道"要不要等车卡"，而它执行时 GameMode 可能还没 BeginPlay。
//   GameInstance 子系统在整个会话内都存在，角色与 UI 都能拿到，且能跨关卡保存"本局已建卡"状态。

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TCCharacterRoster.h"
#include "TCCharacterCreationSubsystem.generated.h"

UCLASS()
class TCINTERACTION_API UTCCharacterCreationSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** 本局是否需要弹车卡（单机、非无头、未建过、未从存档带卡） */
	bool ShouldPromptAtStart() const;

	/** 标记"有角色在等车卡"（GameMode 在开场调用） */
	void MarkPending();

	bool IsPending() const { return bPending; }

	/**
	 * 车卡流程是否"进行中"：面板已弹（bPending）或尚未满足跳过条件（本局该建卡）。
	 * 角色 BeginPlay 用这个判断延后初始化——它不依赖 GameMode 是否已先跑起来，
	 * 否则"GameMode 晚于角色 BeginPlay"会让车卡形同虚设。
	 */
	bool IsCreationFlowActive() const;

	/** 车卡确认：覆盖角色卡并完成所有延后初始化的角色 */
	void ConfirmWithCard(const FTCCharacterCard& Card);

	/** 跳过车卡：沿用内置角色卡，同样完成延后初始化 */
	void SkipWithDefault();

	/** 判定某个角色是否应延后初始化（仅玩家主控角色，且本局正在等车卡） */
	bool ShouldDeferCharacter(const FName& EntityId) const;

	/** 从存档恢复：静默应用玩家卡，不再弹面板 */
	void RestoreFromSave(const FTCCharacterCard& Card);

	bool HasCreatedThisSession() const { return bCreatedThisSession; }

private:
	void FinalizeAllDeferred();

	bool bPending = false;
	bool bCreatedThisSession = false;
};
