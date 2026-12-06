// Copyright TheChiBaCity. All Rights Reserved.
// 通关结算面板——结构改为"左路线与分支 / 右统计表"（2026-12-06）。
//
// 统计行来自世界账本（击杀、潜行、社交放行等）：按"标签：值"拆成两列对齐，
// 不再挤成一排 pill。骨架与其他全屏面板一致（`MakeScreenFrame`）。

#include "TCLevelCompletePanel.h"
#include "TCUIManagerSubsystem.h"
#include "TCUIStyle.h"

#include "Styling/AppStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Text/STextBlock.h"

using namespace TCUIStyle;

#define LOCTEXT_NAMESPACE "TCLevelComplete"

void STCLevelCompletePanel::Construct(const FArguments& InArgs)
{
	TWeakObjectPtr<UTCUIManagerSubsystem> WeakMgr = InArgs._UIManager;
	UTCUIManagerSubsystem* Manager = WeakMgr.Get();
	if (!Manager)
	{
		return;
	}

	const FTCLevelCompleteView View = Manager->GetLevelCompleteView();

	// 分支明细
	TSharedRef<SVerticalBox> BranchRows = SNew(SVerticalBox);
	if (View.BranchLines.Num() == 0)
	{
		BranchRows->AddSlot().AutoHeight()
		[
			SNew(STextBlock)
			.Text(FText::FromString(LOCTEXT("NoBranch", "没有触发额外分支").ToString()))
			.ColorAndOpacity(FSlateColor(Palette::TextDim))
			.Font(Font(10))
		];
	}
	for (const FString& Branch : View.BranchLines)
	{
		BranchRows->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 4.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 8.f, 0.f))
			[
				SNew(SBox).WidthOverride(3.f).HeightOverride(12.f)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(Palette::BonusTeal)
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Branch))
				.ColorAndOpacity(FSlateColor(Palette::BonusTeal))
				.Font(Font(11))
				.AutoWrapText(true)
			]
		];
	}

	// 统计：按"标签：值"拆成两列
	TSharedRef<SVerticalBox> StatRows = SNew(SVerticalBox);
	int32 Alternate = 0;
	for (const FString& Stat : View.StatLines)
	{
		FString Left;
		FString Right;
		if (!Stat.Split(TEXT("："), &Left, &Right) && !Stat.Split(TEXT(":"), &Left, &Right))
		{
			Left = Stat;
			Right = FString();
		}

		const bool bAlt = (Alternate++ % 2) == 1;
		StatRows->AddSlot().AutoHeight()
		[
			MakeTableRow(
				{ Left, Right },
				{ Palette::TextMuted, Palette::TextBody },
				{ 3.f, 2.f },
				false, bAlt, nullptr)
		];
	}
	if (View.StatLines.Num() == 0)
	{
		StatRows->AddSlot().AutoHeight()
		[
			SNew(STextBlock)
			.Text(FText::FromString(LOCTEXT("NoStat", "本局没有可统计的记录").ToString()))
			.ColorAndOpacity(FSlateColor(Palette::TextDim))
			.Font(Font(10))
		];
	}

	TSharedRef<SHorizontalBox> Body = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.15f).VAlign(VAlign_Top)
		[
			MakeColumn(LOCTEXT("RouteLabel", "通 过 路 线").ToString(), FString(),
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(View.RouteLine))
					.ColorAndOpacity(FSlateColor(Palette::Success))
					.Font(Font(13, true, 30))
					.AutoWrapText(true)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					BranchRows
				])
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Top).Padding(FMargin(28.f, 0.f, 0.f, 0.f))
		[
			MakeColumn(LOCTEXT("StatLabel", "本 局 统 计").ToString(),
				FString::Printf(TEXT("%d 项"), View.StatLines.Num()),
				StatRows)
		];

	ChildSlot
	[
		MakeScreenFrame(
			LOCTEXT("Eyebrow", "通 关 结 算").ToString(),
			View.Title,
			View.Subtitle,
			MakeGhostButton(LOCTEXT("Continue", "继续探索  Esc").ToString(),
				[WeakMgr]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get())
					{
						M->CloseLevelComplete();
					}
					return FReply::Handled();
				},
				true, FMargin(12.f, 5.f)),
			Body,
			View.FooterHint,
			SNew(SBox).WidthOverride(0.f),
			900.f)
	];
}

#undef LOCTEXT_NAMESPACE
