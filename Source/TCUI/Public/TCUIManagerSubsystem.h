// Copyright TheChiBaCity. All Rights Reserved.
// 本地模态栈：单一栈保证对话/背包/暂停互斥（docs/05 输入与 UI 红线）。全程 0-Tick，事件驱动更新。

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "TCCoreTypes.h"
#include "TCDialogueTypes.h"
#include "TCUIManagerSubsystem.generated.h"

class STCHUDOverlayWidget;
class SWidget;

UENUM(BlueprintType)
enum class ETCModalType : uint8
{
	None,
	Dialogue,
	Inventory,
	Loot,
	Pause
};

/** 角色状态列表条目（仅渲染用只读快照） */
USTRUCT(BlueprintType)
struct TCUI_API FTCCombatUnitHUDInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD")
	FTCEntityId EntityId;

	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD")
	int32 PlayerIndex = -1;

	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD")
	float Health = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD")
	float MaxHealth = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD")
	int32 ArmorClass = 10;

	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD")
	bool bAlive = true;

	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD")
	bool bIsActiveTurn = false;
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
	FTCEntityId ControlledEntity;

	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD")
	bool bIsCrouched = false;

	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD")
	int32 ActivePlayerIndex = -1;

	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD")
	float MovementBudgetUnits = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD")
	float ActionPoints = 0.f;

	/** -1=无结果, 1=胜利, 0=全灭/败北 */
	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD")
	int32 LastCombatOutcome = -1;

	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD")
	FString ObjectiveTitle;

	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD")
	FString ObjectiveHint;

	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD")
	TArray<FTCCombatUnitHUDInfo> Units;

	UPROPERTY(BlueprintReadOnly, Category = "TC|HUD")
	TArray<FString> InventoryItems;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FTCOnModalStackChanged, ETCModalType /*Top*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FTCOnUIDialogueChoiceSelected, int32 /*ChoiceIndex*/);
DECLARE_MULTICAST_DELEGATE(FTCOnUIDialogueContinued);
DECLARE_MULTICAST_DELEGATE_OneParam(FTCOnUIDialogueAssistToggled, FName /*AssistId*/);
DECLARE_MULTICAST_DELEGATE(FTCOnUIEndTurnRequested);
DECLARE_MULTICAST_DELEGATE_TwoParams(FTCOnUIVerbSelected, FTCEntityId /*TargetId*/, FName /*VerbId*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FTCOnUIPartyMemberSelected, FTCEntityId /*EntityId*/);
DECLARE_MULTICAST_DELEGATE(FTCOnUIActionRequested);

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

	ETCModalType GetTopModal() const;

	bool IsModalOpen(ETCModalType Type) const;

	int32 GetModalDepth() const { return ModalStack.Num(); }

	FTCDialogueClientView GetDialogueView() const;

	/** 客户端收到 Server 下发的对话视图（观战/发起者共用） */
	void SetReplicatedDialogueView(const FTCDialogueClientView& View);

	FTCCombatHUDView BuildCombatHUDView() const;

	const TArray<FString>& GetRecentEventLogs() const { return RecentEventLogs; }

	/** 屏幕中央浮动提示（战斗操作反馈/结算结果），到期由世界计时器自动清除 */
	void PushToast(const FText& Text, const FLinearColor& Color, float DurationSeconds = 2.6f);

	bool IsToastActive() const { return bToastActive; }
	const FText& GetToastText() const { return ToastText; }
	const FLinearColor& GetToastColor() const { return ToastColor; }

	/** HUD 交互控制与视图状态 */
	void NotifyHUDStateChanged() { RefreshHUD(); }
	void ToggleInventoryDrawer();
	void ToggleCombatLog();
	void DismissCombatBanner();
	void SetAttackTargetingMode(bool bEnabled);

	bool IsInventoryDrawerOpen() const { return bInventoryDrawerOpen; }
	bool IsCombatLogCollapsed() const { return bCombatLogCollapsed; }
	bool IsAttackTargetingMode() const { return bAttackTargetingMode; }

	/** 多动词交互弹窗控制 */
	void OpenVerbMenu(const FTCEntityId& TargetId, const FText& DisplayTitle, const TArray<FTCAffordanceOption>& Options);
	void CloseVerbMenu();
	void SelectVerbOption(int32 OptionIndex);
	void HandleChoiceHotkey(int32 Index);

	bool IsVerbMenuOpen() const { return bVerbMenuOpen; }
	const FTCEntityId& GetVerbMenuTargetId() const { return VerbMenuTargetId; }
	const FText& GetVerbMenuTitle() const { return VerbMenuTitle; }
	const TArray<FTCAffordanceOption>& GetVerbMenuOptions() const { return VerbMenuOptions; }

	FTCOnModalStackChanged OnModalStackChanged;
	FTCOnUIDialogueChoiceSelected OnDialogueChoiceSelected;
	FTCOnUIDialogueContinued OnDialogueContinued;
	FTCOnUIDialogueAssistToggled OnDialogueAssistToggled;
	FTCOnUIEndTurnRequested OnEndTurnRequested;
	FTCOnUIVerbSelected OnVerbSelected;
	FTCOnUIPartyMemberSelected OnPartyMemberSelected;
	FTCOnUIActionRequested OnAttackActionRequested;
	FTCOnUIActionRequested OnStealthActionRequested;
	FTCOnUIActionRequested OnFocusCameraRequested;

private:
	void RefreshHUD();

	/** 绑定/重绑世界事件（战斗反馈、世界事件日志）：LocalPlayer 子系统初始化可能早于世界子系统 */
	void BindWorldEvents();

	void HandleWorldEvent(const FTCWorldEvent& Event);

	TArray<ETCModalType> ModalStack;

	/** 客户端本地镜像（Server 端不缓存，直接读 Manager 权威状态） */
	FTCDialogueClientView ReplicatedDialogueView;

	TArray<FString> RecentEventLogs;

	bool bVerbMenuOpen = false;
	FTCEntityId VerbMenuTargetId;
	FText VerbMenuTitle;
	TArray<FTCAffordanceOption> VerbMenuOptions;

	bool bInventoryDrawerOpen = false;
	bool bCombatLogCollapsed = false;
	bool bAttackTargetingMode = false;

	// 浮动提示（0-Tick：靠世界计时器清除，不做 Tick 轮询）
	bool bToastActive = false;
	FText ToastText;
	FLinearColor ToastColor = FLinearColor::White;
	FTimerHandle ToastTimerHandle;

	int32 LastCombatOutcome = -1;

	TSharedPtr<STCHUDOverlayWidget> HUDWidget;
	TSharedPtr<SWidget> ViewportHostWidget;
};
