// Copyright TheChiBaCity. All Rights Reserved.
//
// 现代 CRPG 对话控制台（神界：原罪 / 正义之怒 / Underrail 一类布局）。
//
// 与旧实现（挤在 HUD 里的纵向堆叠卡片）的差别：
//   1) 版式分栏——左侧「说话人 + 叙事正文 + 检定拆解」，右侧「回应列表」，
//      正文与选项不再互相挤压；一屏能同时读到 6 条回应与完整台词。
//   2) 回应行走 `SButton` + 自定义悬停刷子，鼠标压上去立刻高亮一格，
//      配合数字徽标（1-6 热键）形成"键盘 / 鼠标"双通道。
//   3) 锁定项保留在列表里（给出原因），不再整行消失——玩家能看到"为什么不能选"。
//   4) 顶部品红金细线 + 底部薄暗压边，把对话建立成"电影字幕带"而不是浮窗。

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class UTCUIManagerSubsystem;
struct FTCDialogueChoiceVM;
struct FTCDialogueClientView;

class TCUI_API STCDialogueConsoleWidget : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STCDialogueConsoleWidget) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UTCUIManagerSubsystem>, UIManager)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	TSharedRef<SWidget> MakeSpeakerBlock(const FTCDialogueClientView& View);
	TSharedRef<SWidget> MakeNarrativeBlock(const FTCDialogueClientView& View);
	TSharedRef<SWidget> MakeChoiceRow(int32 BadgeNumber, const FTCDialogueChoiceVM& Choice);
	TSharedRef<SWidget> MakeResponsesBlock(const FTCDialogueClientView& View);
	TSharedRef<SWidget> MakeFooterBar(const FTCDialogueClientView& View, int32 SelectableChoices);

	void SelectChoice(int32 ChoiceIndex) const;
	void ContinueDialogue() const;
	void ExitDialogue() const;
	void ToggleAssist(FName AssistId) const;

	TWeakObjectPtr<UTCUIManagerSubsystem> UIManager;
};
