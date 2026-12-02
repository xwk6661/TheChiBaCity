// Copyright TheChiBaCity. All Rights Reserved.
// 本地模态栈：单一栈保证对话/背包/暂停互斥（docs/05 输入与 UI 红线）。全程 0-Tick，不建 Slate 树。

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "TCCoreTypes.h"
#include "TCDialogueTypes.h"
#include "TCUIManagerSubsystem.generated.h"

UENUM(BlueprintType)
enum class ETCModalType : uint8
{
	None,
	Dialogue,
	Inventory,
	Loot,
	Pause
};

/** 战斗 HUD 视图（纯数据，UI 只读） */
USTRUCT(BlueprintType)
struct TCUI_API FTCCombatHUDView
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD")
	bool bInCombat = false;

	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD")
	int32 Round = 0;

	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD")
	FTCEntityId ActiveEntity;

	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD")
	int32 ActivePlayerIndex = -1;

	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD")
	float MovementBudgetUnits = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD")
	float ActionPoints = 0.f;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FTCOnModalStackChanged, ETCModalType /*Top*/);

UCLASS()
class TCUI_API UTCUIManagerSubsystem : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	virtual void Deinitialize() override;

	bool OpenModal(ETCModalType Type);

	void CloseModal(ETCModalType Type);

	void CloseAllModals();

	ETCModalType GetTopModal() const;

	bool IsModalOpen(ETCModalType Type) const;

	int32 GetModalDepth() const { return ModalStack.Num(); }

	FTCDialogueClientView GetDialogueView() const;

	/** 客户端收到 Server 下发的对话视图（观战/发起者共用） */
	void SetReplicatedDialogueView(const FTCDialogueClientView& View);

	FTCCombatHUDView BuildCombatHUDView() const;

	FTCOnModalStackChanged OnModalStackChanged;

private:
	TArray<ETCModalType> ModalStack;

	/** 客户端本地镜像（Server 端不缓存，直接读 Manager 权威状态） */
	FTCDialogueClientView ReplicatedDialogueView;
};
