// Copyright TheChiBaCity. All Rights Reserved.

#include "TCPauseMenuPanel.h"
#include "TCUIManagerSubsystem.h"
#include "TCUIStyle.h"
#include "Styling/AppStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

void STCPauseMenuPanel::Construct(const FArguments& InArgs)
{
	TWeakObjectPtr<UTCUIManagerSubsystem> WeakMgr = InArgs._UIManager;

	TSharedRef<SVerticalBox> RootPanel = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			TCUIStyle::MakeHeaderBar(TEXT("系"), TEXT("系统菜单"), TEXT("赤巴城 · 垂直切片"))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(16.f, 14.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
			[
				TCUIStyle::MakeButton(TEXT("继续冒险 [Esc]"),
					FLinearColor(0.85f, 0.65f, 0.22f, 1.f), FLinearColor(0.05f, 0.05f, 0.07f),
					[WeakMgr]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->CloseModal(ETCModalType::Pause);
						return FReply::Handled();
					})
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
			[
				TCUIStyle::MakeButton(TEXT("快速存档（增量原子存档 · 槽位 0）"),
					TCUIStyle::Palette::PanelCard, TCUIStyle::Palette::TextBody,
					[WeakMgr]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get())
						{
							M->OnQuickSaveRequested.Broadcast();
							M->CloseModal(ETCModalType::Pause);
						}
						return FReply::Handled();
					})
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
			[
				TCUIStyle::MakeButton(TEXT("快速读档（校验 Checksum 回灌）"),
					TCUIStyle::Palette::PanelCard, TCUIStyle::Palette::TextBody,
					[WeakMgr]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get())
						{
							M->OnQuickLoadRequested.Broadcast();
							M->CloseModal(ETCModalType::Pause);
						}
						return FReply::Handled();
					})
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 10.f))
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(TCUIStyle::Palette::PanelInset)
				.Padding(FMargin(10.f, 8.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT(
						"操作速查：\n"
						"· 左键地面：寻路 / 战中沿格移动\n"
						"· 左键或右键敌人：攻击 / 开战\n"
						"· [1-9]：选用战斗技能   [Space]：结束回合 / 继续对话\n"
						"· [E] 交互   [C] 潜行   [Tab] 切人   [F] 回中   [WASD/Q/R/中键] 镜头\n"
						"· [I] 背包与装备   [K] 角色属性与 18 技能   [J] 任务日志")))
					.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::TextMuted))
					.AutoWrapText(true)
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				TCUIStyle::MakeButton(TEXT("退出游戏"),
					FLinearColor(0.38f, 0.12f, 0.12f, 1.f), FLinearColor(1.f, 0.82f, 0.82f),
					[WeakMgr]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->OnQuitGameRequested.Broadcast();
						return FReply::Handled();
					})
			]
		];

	ChildSlot
	[
		SNew(SBox)
		.WidthOverride(440.f)
		[
			TCUIStyle::MakePanel(RootPanel, TCUIStyle::Palette::GoldBorder, FMargin(0.f))
		]
	];
}
