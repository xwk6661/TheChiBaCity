// Copyright TheChiBaCity. All Rights Reserved.

#include "TCQuestJournalPanel.h"
#include "TCUIManagerSubsystem.h"
#include "TCUIStyle.h"
#include "Styling/AppStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"

void STCQuestJournalPanel::Construct(const FArguments& InArgs)
{
	TWeakObjectPtr<UTCUIManagerSubsystem> WeakMgr = InArgs._UIManager;
	UTCUIManagerSubsystem* Manager = WeakMgr.Get();
	if (!Manager)
	{
		return;
	}

	const FTCJournalPanelView View = Manager->BuildJournalView();

	TSharedRef<SScrollBox> BodyScroll = SNew(SScrollBox);

	auto AddSection = [&BodyScroll](const FString& Header, const TArray<FTCJournalFactVM>& Entries)
	{
		BodyScroll->AddSlot().Padding(FMargin(0.f, 8.f, 0.f, 6.f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(Header))
			.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::GoldTitle))
		];

		for (const FTCJournalFactVM& E : Entries)
		{
			BodyScroll->AddSlot().Padding(FMargin(0.f, 0.f, 0.f, 6.f))
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(TCUIStyle::Palette::PanelCard)
				.Padding(FMargin(10.f, 8.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f)
						[
							SNew(STextBlock)
							.Text(FText::FromString(E.Title))
							.ColorAndOpacity(FSlateColor(E.bCompleted ? TCUIStyle::Palette::Success : TCUIStyle::Palette::TextBody))
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							E.bCompleted
								? TCUIStyle::MakePill(TEXT("已完成 / 已获取"), FLinearColor(0.10f, 0.28f, 0.16f, 0.95f), TCUIStyle::Palette::Success)
								: TCUIStyle::MakePill(TEXT("进行中"), TCUIStyle::Palette::PanelInset, TCUIStyle::Palette::TextDim)
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(E.Detail))
						.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::TextMuted))
						.AutoWrapText(true)
					]
				]
			];
		}
	};

	AddSection(TEXT("任务线索网"), View.Quests);
	AddSection(TEXT("已掌握物证与世界事实"), View.Clues);
	AddSection(TEXT("重要人物与阵营态度"), View.NPCRelations);

	TSharedRef<SVerticalBox> RootPanel = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			TCUIStyle::MakeHeaderBar(TEXT("记"), TEXT("调查日志与世界账本"), View.CurrentObjectiveTitle,
				TCUIStyle::MakeButton(TEXT("关闭 [J / Esc]"), TCUIStyle::Palette::PanelCard, TCUIStyle::Palette::TextMuted,
					[WeakMgr]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->CloseModal(ETCModalType::Journal);
						return FReply::Handled();
					},
					true, FMargin(10.f, 4.f)))
		]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(FMargin(14.f, 8.f, 14.f, 12.f))
		[
			BodyScroll
		];

	ChildSlot
	[
		SNew(SBox)
		.WidthOverride(760.f)
		.HeightOverride(520.f)
		[
			TCUIStyle::MakePanel(RootPanel, TCUIStyle::Palette::GoldBorder, FMargin(0.f))
		]
	];
}
