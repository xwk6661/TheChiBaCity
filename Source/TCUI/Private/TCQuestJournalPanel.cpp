// Copyright TheChiBaCity. All Rights Reserved.
// 调查日志（[J]）——结构改为"当前目标 + 三栏记录"（2026-12-06 结构改版）。
//
// 记录型面板不再用一长串卡片滚动：每条事实 = 标题与状态一行 + 详情一行，
// 记录之间靠交替底色区分，读起来像账本而不是聊天记录。骨架与档案/背包一致。

#include "TCQuestJournalPanel.h"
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

#define LOCTEXT_NAMESPACE "TCJournal"

void STCQuestJournalPanel::Construct(const FArguments& InArgs)
{
	TWeakObjectPtr<UTCUIManagerSubsystem> WeakMgr = InArgs._UIManager;
	UTCUIManagerSubsystem* Manager = WeakMgr.Get();
	if (!Manager)
	{
		return;
	}

	const FTCJournalPanelView View = Manager->BuildJournalView();

	// 记录条目：标题 + 状态 → 详情（交替底色，不画按钮）
	auto MakeFacts = [](const TArray<FTCJournalFactVM>& Entries, const FString& EmptyHint)
	{
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		if (Entries.Num() == 0)
		{
			Box->AddSlot().AutoHeight().Padding(FMargin(10.f, 8.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(EmptyHint))
				.ColorAndOpacity(FSlateColor(Palette::TextDim))
				.Font(Font(10))
			];
			return Box;
		}

		int32 Alternate = 0;
		for (const FTCJournalFactVM& Entry : Entries)
		{
			const bool bAlt = (Alternate++ % 2) == 1;
			Box->AddSlot().AutoHeight()
			[
				MakeTableRow(
					{ Entry.Title, Entry.bCompleted
						? LOCTEXT("Done", "已完成").ToString()
						: LOCTEXT("Ongoing", "进行中").ToString() },
					{ Entry.bCompleted ? Palette::Success : Palette::TextBody,
					  Entry.bCompleted ? Palette::Success : Palette::TextDim },
					{ 4.f, 1.f },
					false, bAlt, nullptr)
			];

			if (!Entry.Detail.IsEmpty())
			{
				Box->AddSlot().AutoHeight().Padding(FMargin(12.f, 1.f, 8.f, 7.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(Entry.Detail))
					.ColorAndOpacity(FSlateColor(Palette::TextDim))
					.Font(Font(10))
					.AutoWrapText(true)
				];
			}
		}
		return Box;
	};

	TSharedRef<SWidget> Objective = MakeColumn(LOCTEXT("ObjectiveLabel", "当 前 目 标").ToString(), FString(),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock)
			.Text(FText::FromString(View.CurrentObjectiveTitle))
			.ColorAndOpacity(FSlateColor(Palette::GoldTitle))
			.Font(Font(13, true, 30))
			.AutoWrapText(true)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 5.f, 0.f, 0.f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(View.CurrentObjectiveHint))
			.ColorAndOpacity(FSlateColor(Palette::TextMuted))
			.Font(Font(10))
			.AutoWrapText(true)
		]);

	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 16.f))
		[
			Objective
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			// 三栏给一个最小高度：否则记录少的时候面板会塌成一条"横幅"
			SNew(SBox).MinDesiredHeight(320.f)
			[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.1f).VAlign(VAlign_Top)
			[
				MakeColumn(LOCTEXT("QuestsLabel", "任 务").ToString(),
					FString::Printf(TEXT("%d 项"), View.Quests.Num()),
					SNew(SScrollBox)
					+ SScrollBox::Slot()
					[
						MakeFacts(View.Quests, LOCTEXT("NoQuest", "还没有接到的任务").ToString())
					])
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Top).Padding(FMargin(26.f, 0.f, 0.f, 0.f))
			[
				MakeColumn(LOCTEXT("CluesLabel", "物 证 与 事 实").ToString(),
					FString::Printf(TEXT("%d 条"), View.Clues.Num()),
					SNew(SScrollBox)
					+ SScrollBox::Slot()
					[
						MakeFacts(View.Clues, LOCTEXT("NoClue", "尚未掌握任何物证").ToString())
					])
			]
			+ SHorizontalBox::Slot().FillWidth(0.8f).VAlign(VAlign_Top).Padding(FMargin(26.f, 0.f, 0.f, 0.f))
			[
				MakeColumn(LOCTEXT("PeopleLabel", "人 物 与 阵 营").ToString(),
					FString::Printf(TEXT("%d 人"), View.NPCRelations.Num()),
					SNew(SScrollBox)
					+ SScrollBox::Slot()
					[
						MakeFacts(View.NPCRelations, LOCTEXT("NoNPC", "还没遇到值得记住的人").ToString())
					])
			]
			]
		];

	ChildSlot
	[
		MakeScreenFrame(
			LOCTEXT("Eyebrow", "调 查 日 志").ToString(),
			LOCTEXT("Title", "世界账本").ToString(),
			LOCTEXT("Subtitle", "任务阶段 / 物证事实 / 人物态度，全部由世界事件驱动").ToString(),
			MakeGhostButton(LOCTEXT("Close", "关闭  J / Esc").ToString(),
				[WeakMgr]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->CloseModal(ETCModalType::Journal);
					return FReply::Handled();
				},
				true, FMargin(12.f, 5.f)),
			Body,
			LOCTEXT("FooterHint", "记录随世界事件与账本事实自动推进；任务阶段在事件触发或读档对账时前进").ToString(),
			SNew(SBox).WidthOverride(0.f),
			1180.f)
	];
}

#undef LOCTEXT_NAMESPACE
