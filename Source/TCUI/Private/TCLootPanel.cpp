// Copyright TheChiBaCity. All Rights Reserved.
// 搜刮面板——结构改为"表格式战利品 + 行内拿取 + 页脚全部拿取"（2026-12-06）。
//
// 一行一件：物品 / 数量 / 重量 / 属性，整行可点（点了就拿），页脚只留一个金色主按钮"全部拿取"。

#include "TCLootPanel.h"
#include "TCItemCatalog.h"
#include "TCUIManagerSubsystem.h"
#include "TCUIStyle.h"

#include "Styling/AppStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Text/STextBlock.h"

using namespace TCUIStyle;

#define LOCTEXT_NAMESPACE "TCLoot"

void STCLootPanel::Construct(const FArguments& InArgs)
{
	TWeakObjectPtr<UTCUIManagerSubsystem> WeakMgr = InArgs._UIManager;
	UTCUIManagerSubsystem* Manager = WeakMgr.Get();
	if (!Manager)
	{
		return;
	}

	const FTCLootPanelView View = Manager->BuildLootView();
	const FName ContainerId = View.ContainerId;

	TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	int32 Alternate = 0;
	for (const FTCInventoryEntryVM& Item : View.Items)
	{
		const bool bAlt = (Alternate++ % 2) == 1;
		const FName ItemId = Item.ItemId;
		const int32 Count = Item.Count;

		Rows->AddSlot().AutoHeight()
		[
			MakeTableRow(
				{ Item.DisplayName, FString::Printf(TEXT("×%d"), Item.Count),
				  FString::Printf(TEXT("%.1f 磅"), Item.WeightLb),
				  Item.StatsSummary },
				{ Palette::TextBody, Palette::Gold, Palette::TextMuted, Palette::TextDim },
				{ 3.2f, 0.8f, 1.2f, 3.2f },
				false, bAlt,
				[WeakMgr, ContainerId, ItemId, Count]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get())
					{
						M->OnLootTakeRequested.Broadcast(ContainerId, ItemId, Count);
					}
					return FReply::Handled();
				})
		];
	}

	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);
	if (View.Items.Num() == 0)
	{
		Body->AddSlot().AutoHeight().Padding(FMargin(2.f, 6.f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(LOCTEXT("Empty", "该容器已经空了。").ToString()))
			.ColorAndOpacity(FSlateColor(Palette::TextDim))
			.Font(Font(10))
		];
	}
	else
	{
		Body->AddSlot().AutoHeight()
		[
			MakeTableHeader(
				{ LOCTEXT("ColItem", "物品").ToString(), LOCTEXT("ColCount", "数量").ToString(),
				  LOCTEXT("ColWeight", "重量").ToString(), LOCTEXT("ColStats", "属性").ToString() },
				{ 3.2f, 0.8f, 1.2f, 3.2f })
		];
		Body->AddSlot().AutoHeight()
		[
			SNew(SBox).MaxDesiredHeight(340.f)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					Rows
				]
			]
		];
		Body->AddSlot().AutoHeight().Padding(FMargin(2.f, 10.f, 0.f, 0.f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(LOCTEXT("TakeHint", "点击任意一行即拿取该物品").ToString()))
			.ColorAndOpacity(FSlateColor(Palette::TextDim))
			.Font(Font(9, false, 40))
		];
	}

	ChildSlot
	[
		MakeScreenFrame(
			LOCTEXT("Eyebrow", "搜 刮").ToString(),
			View.Title.IsEmpty() ? LOCTEXT("DefaultTitle", "容器").ToString() : View.Title.ToString(),
			FString::Printf(TEXT("%d 种物品"), View.Items.Num()),
			MakeGhostButton(LOCTEXT("Close", "关闭  Esc").ToString(),
				[WeakMgr]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->CloseModal(ETCModalType::Loot);
					return FReply::Handled();
				},
				true, FMargin(12.f, 5.f)),
			Body,
			LOCTEXT("FooterHint", "拿取会直接进入当前查看角色的背包，受负重限制").ToString(),
			MakePrimaryButton(LOCTEXT("TakeAll", "全 部 拿 取").ToString(),
				[WeakMgr, ContainerId]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get())
					{
						M->OnLootAllRequested.Broadcast(ContainerId);
						M->CloseModal(ETCModalType::Loot);
					}
					return FReply::Handled();
				},
				View.Items.Num() > 0, FMargin(20.f, 9.f)),
			780.f)
	];
}

#undef LOCTEXT_NAMESPACE
