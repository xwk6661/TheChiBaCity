// Copyright TheChiBaCity. All Rights Reserved.

#include "TCLootPanel.h"
#include "TCUIManagerSubsystem.h"
#include "TCUIStyle.h"
#include "Styling/AppStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Text/STextBlock.h"

void STCLootPanel::Construct(const FArguments& InArgs)
{
	TWeakObjectPtr<UTCUIManagerSubsystem> WeakMgr = InArgs._UIManager;
	UTCUIManagerSubsystem* Manager = WeakMgr.Get();
	if (!Manager)
	{
		return;
	}

	const FTCLootPanelView View = Manager->BuildLootView();

	TSharedRef<SScrollBox> ListScroll = SNew(SScrollBox);
	if (View.Items.Num() == 0)
	{
		ListScroll->AddSlot().Padding(FMargin(8.f, 18.f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("（空空如也）该容器内已经没有剩余物资。")))
			.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::TextMuted))
		];
	}
	else
	{
		for (const FTCInventoryEntryVM& Item : View.Items)
		{
			TArray<TSharedRef<SWidget>> Pills;
			Pills.Add(TCUIStyle::MakePill(Item.StatsSummary, TCUIStyle::Palette::PanelInset, TCUIStyle::Palette::TextMuted));
			Pills.Add(TCUIStyle::MakePill(FString::Printf(TEXT("x%d"), Item.Count), TCUIStyle::Palette::GoldBadge, TCUIStyle::Palette::GoldTitle));

			ListScroll->AddSlot().Padding(FMargin(0.f, 0.f, 0.f, 6.f))
			[
				TCUIStyle::MakeActionCard(
					Item.IconBadge,
					Item.DisplayName,
					Pills,
					TEXT("点击拿取"),
					TCUIStyle::Palette::GoldBorder,
					true,
					[WeakMgr, ContainerId = View.ContainerId, ItemId = Item.ItemId, Count = Item.Count]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get())
						{
							M->OnLootTakeRequested.Broadcast(ContainerId, ItemId, Count);
						}
						return FReply::Handled();
					})
			];
		}
	}

	TSharedRef<SVerticalBox> RootPanel = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			TCUIStyle::MakeHeaderBar(TEXT("拾"),
				View.Title.IsEmpty() ? TEXT("搜刮物资") : View.Title.ToString(),
				FString::Printf(TEXT("%d 种物品"), View.Items.Num()),
				TCUIStyle::MakeButton(TEXT("关闭 [Esc]"), TCUIStyle::Palette::PanelCard, TCUIStyle::Palette::TextMuted,
					[WeakMgr]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->CloseModal(ETCModalType::Loot);
						return FReply::Handled();
					},
					true, FMargin(10.f, 4.f)))
		]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(FMargin(14.f, 10.f))
		[
			ListScroll
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(14.f, 0.f, 14.f, 12.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)[ SNew(SSpacer) ]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				TCUIStyle::MakeButton(TEXT("全部拿取并关闭"),
					FLinearColor(0.85f, 0.65f, 0.22f, 1.f), FLinearColor(0.05f, 0.05f, 0.07f),
					[WeakMgr, ContainerId = View.ContainerId]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get())
						{
							M->OnLootAllRequested.Broadcast(ContainerId);
							M->CloseModal(ETCModalType::Loot);
						}
						return FReply::Handled();
					},
					View.Items.Num() > 0)
			]
		];

	ChildSlot
	[
		SNew(SBox)
		.WidthOverride(540.f)
		.HeightOverride(400.f)
		[
			TCUIStyle::MakePanel(RootPanel, TCUIStyle::Palette::GoldBorder, FMargin(0.f))
		]
	];
}
