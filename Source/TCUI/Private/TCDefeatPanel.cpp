// Copyright TheChiBaCity. All Rights Reserved.
// 战斗全灭结算面板——"小队全灭"骨架与通关结算卡一致（`MakeScreenFrame`），
// 但基调为警示色：左栏失败原因，右栏本局统计，底部三选一（读档 / 重开 / 退出）。

#include "TCDefeatPanel.h"
#include "TCUIManagerSubsystem.h"
#include "TCUIStyle.h"

#include "Styling/AppStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Text/STextBlock.h"

using namespace TCUIStyle;

#define LOCTEXT_NAMESPACE "TCDefeat"

void STCDefeatPanel::Construct(const FArguments& InArgs)
{
	TWeakObjectPtr<UTCUIManagerSubsystem> WeakMgr = InArgs._UIManager;
	UTCUIManagerSubsystem* Manager = WeakMgr.Get();
	if (!Manager)
	{
		return;
	}

	const FTCDefeatView View = Manager->GetDefeatView();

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

	// 左栏：红色大标"全灭" + 原因说明
	TSharedRef<SVerticalBox> ReasonColumn = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 12.f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(LOCTEXT("DefeatMark", "全 灭").ToString()))
			.ColorAndOpacity(FSlateColor(Palette::Danger))
			.Font(Font(26, true, 40))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock)
			.Text(FText::FromString(View.ReasonLine))
			.ColorAndOpacity(FSlateColor(Palette::TextMuted))
			.Font(Font(12))
			.AutoWrapText(true)
		];

	TSharedRef<SHorizontalBox> Columns = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.1f).VAlign(VAlign_Top)
		[
			MakeColumn(LOCTEXT("ReasonLabel", "失 败 原 因").ToString(), FString(), ReasonColumn)
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Top).Padding(FMargin(28.f, 0.f, 0.f, 0.f))
		[
			MakeColumn(LOCTEXT("StatLabel", "本 局 统 计").ToString(),
				FString::Printf(TEXT("%d 项"), View.StatLines.Num()),
				StatRows)
		];

	// 底部动作条：读档（主）/ 重开（次）/ 退出（危险）
	const int32 LatestAutoSlot = View.LatestAutoSlot;
	const bool bCanLoad = LatestAutoSlot > 0;
	TSharedRef<SHorizontalBox> Actions = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0.f, 0.f, 10.f, 0.f))
		[
			MakePrimaryButton(
				bCanLoad
					? FString::Printf(TEXT("读取最近自动存档（%d）"), LatestAutoSlot)
					: FString(LOCTEXT("NoSaveBtn", "无可用自动存档").ToString()),
				[WeakMgr, LatestAutoSlot]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get())
					{
						if (LatestAutoSlot > 0)
						{
							M->RequestLoadAutoSlot(LatestAutoSlot);
							M->CloseDefeat();
						}
					}
					return FReply::Handled();
				},
				bCanLoad, FMargin(20.f, 9.f))
		]
		+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0.f, 0.f, 10.f, 0.f))
		[
			MakeGhostButton(LOCTEXT("Restart", "重新开始本关").ToString(),
				[WeakMgr]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get())
					{
						M->OnRestartLevelRequested.Broadcast();
					}
					return FReply::Handled();
				},
				true, FMargin(16.f, 8.f))
		]
		+ SHorizontalBox::Slot().FillWidth(1.f)[ SNew(SSpacer) ]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			MakeButton(LOCTEXT("Quit", "退出游戏").ToString(),
				FLinearColor(0.26f, 0.085f, 0.085f, 1.f), FLinearColor(1.f, 0.84f, 0.84f),
				[WeakMgr]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get())
					{
						M->OnQuitGameRequested.Broadcast();
					}
					return FReply::Handled();
				},
				true, FMargin(14.f, 6.f))
		];

	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			Columns
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 24.f, 0.f, 0.f))
		[
			Actions
		];

	ChildSlot
	[
		MakeScreenFrame(
			LOCTEXT("Eyebrow", "战 斗 结 算").ToString(),
			View.Title,
			View.Subtitle,
			SNew(SBox).WidthOverride(0.f),
			Body,
			View.FooterHint,
			SNew(SBox).WidthOverride(0.f),
			900.f)
	];
}

#undef LOCTEXT_NAMESPACE
