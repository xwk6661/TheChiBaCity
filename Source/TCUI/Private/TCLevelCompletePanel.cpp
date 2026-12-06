// Copyright TheChiBaCity. All Rights Reserved.

#include "TCLevelCompletePanel.h"
#include "TCUIManagerSubsystem.h"
#include "TCUIStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	TSharedRef<SWidget> MakeBodyLine(const FString& Text, const FLinearColor& Color, const int32 Size = 11)
	{
		return SNew(STextBlock)
			.Text(FText::FromString(Text))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", Size))
			.ColorAndOpacity(Color)
			.AutoWrapText(true);
	}

	TSharedRef<SWidget> MakeSectionTitle(const FString& Title)
	{
		return SNew(STextBlock)
			.Text(FText::FromString(Title.ToUpper()))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
			.ColorAndOpacity(TCUIStyle::Palette::GoldTitle);
	}
}

void STCLevelCompletePanel::Construct(const FArguments& InArgs)
{
	TWeakObjectPtr<UTCUIManagerSubsystem> WeakMgr = InArgs._UIManager;
	UTCUIManagerSubsystem* Manager = WeakMgr.Get();
	if (!Manager)
	{
		return;
	}

	const FTCLevelCompleteView View = Manager->GetLevelCompleteView();

	TSharedRef<SHorizontalBox> TopRight = SNew(SHorizontalBox);
	TopRight->AddSlot()
		.AutoWidth()
	[
		TCUIStyle::MakeButton(TEXT("继续探索 [Esc]"), TCUIStyle::Palette::PanelCard, TCUIStyle::Palette::TextMuted,
			[WeakMgr]() -> FReply
			{
				if (UTCUIManagerSubsystem* M = WeakMgr.Get())
				{
					M->CloseLevelComplete();
				}
				return FReply::Handled();
			},
			true, FMargin(10.f, 4.f))
	];

	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);

	// 路线
	Body->AddSlot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 4.f))
	[
		MakeSectionTitle(TEXT("通过路线"))
	];
	Body->AddSlot().AutoHeight().Padding(FMargin(0.f, 2.f, 0.f, 0.f))
	[
		MakeBodyLine(View.RouteLine, TCUIStyle::Palette::Success, 13)
	];

	for (const FString& Branch : View.BranchLines)
	{
		Body->AddSlot().AutoHeight().Padding(FMargin(0.f, 3.f, 0.f, 0.f))
		[
			MakeBodyLine(FString::Printf(TEXT("· %s"), *Branch), TCUIStyle::Palette::BonusTeal)
		];
	}

	// 统计
	Body->AddSlot().AutoHeight().Padding(FMargin(0.f, 14.f, 0.f, 4.f))
	[
		MakeSectionTitle(TEXT("本局统计"))
	];
	TSharedRef<SHorizontalBox> StatRow = SNew(SHorizontalBox);
	for (const FString& Stat : View.StatLines)
	{
		StatRow->AddSlot().AutoWidth().Padding(FMargin(0.f, 0.f, 8.f, 0.f))
		[
			TCUIStyle::MakePill(Stat, TCUIStyle::Palette::PanelCard, TCUIStyle::Palette::TextBody)
		];
	}
	Body->AddSlot().AutoHeight().Padding(FMargin(0.f, 2.f, 0.f, 0.f))
	[
		StatRow
	];

	ChildSlot
	[
		SNew(SBox)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		.WidthOverride(680.f)
		[
			TCUIStyle::MakePanel(
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					TCUIStyle::MakeHeaderBar(TEXT("捷"), View.Title, TEXT("垂直切片 · 码头警岗"), TopRight)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(FMargin(14.f, 12.f, 14.f, 2.f))
				[
					MakeBodyLine(View.Subtitle, TCUIStyle::Palette::TextMuted)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(FMargin(14.f, 4.f, 14.f, 0.f))
				[
					Body
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(FMargin(14.f, 12.f, 14.f, 4.f))
				[
					MakeBodyLine(View.FooterHint, TCUIStyle::Palette::TextDim, 10)
				],
				TCUIStyle::Palette::GoldBorder)
		]
	];
}
