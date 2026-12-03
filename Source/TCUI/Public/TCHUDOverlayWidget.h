// Copyright TheChiBaCity. All Rights Reserved.
// 0-Tick 无头安全 Slate HUD 总控覆层：事件驱动刷新，整合战时先攻、战术悬停预览、BG3 热键栏、对话控制台与五大功能模态窗口。

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "TCDialogueTypes.h"

class UTCUIManagerSubsystem;
class SVerticalBox;

class TCUI_API STCHUDOverlayWidget : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STCHUDOverlayWidget) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UTCUIManagerSubsystem>, UIManager)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** 事件驱动刷新（0-Tick，不在 Tick 中轮询） */
	void RefreshFromSubsystem();

private:
	TWeakObjectPtr<UTCUIManagerSubsystem> UIManagerPtr;
	TSharedPtr<SVerticalBox> TopRibbonContainer;
	TSharedPtr<SVerticalBox> ObjectiveContainer;
	TSharedPtr<SVerticalBox> PartyPortraitsContainer;
	TSharedPtr<SVerticalBox> HotbarContainer;
	TSharedPtr<SVerticalBox> VerbMenuContainer;
	TSharedPtr<SVerticalBox> ModalContainer;
	TSharedPtr<SVerticalBox> DialogueContainer;
	TSharedPtr<SVerticalBox> EventLogContainer;
	TSharedPtr<SVerticalBox> ToastContainer;
};
