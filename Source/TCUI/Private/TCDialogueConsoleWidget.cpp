// Copyright TheChiBaCity. All Rights Reserved.

#include "TCDialogueConsoleWidget.h"

#include "TCDialogueTypes.h"
#include "TCUIManagerSubsystem.h"
#include "TCUIStyle.h"

#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

using namespace TCUIStyle;

#define LOCTEXT_NAMESPACE "TCDialogueConsole"

namespace
{
	/** 检定结果 pill：同一套色阶（成功绿 / 失败红 / 中性暗） */
	TSharedRef<SWidget> RollPill(const FString& Label, const FLinearColor& Fill, const FLinearColor& TextColor)
	{
		return MakePill(Label, Fill, TextColor);
	}
}

void STCDialogueConsoleWidget::Construct(const FArguments& InArgs)
{
	UIManager = InArgs._UIManager;

	const UTCUIManagerSubsystem* Manager = UIManager.Get();
	const FTCDialogueClientView View = Manager ? Manager->GetDialogueView() : FTCDialogueClientView();

	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);

	// ① 说话人条：徽标 + 姓名 + 场景注脚 +（右侧）协助状态与离开入口
	Body->AddSlot().AutoHeight()
	[
		MakeSpeakerBlock(View)
	];

	Body->AddSlot().AutoHeight().Padding(FMargin(18.f, 10.f, 18.f, 10.f))
	[
		MakeDivider(FLinearColor(0.30f, 0.34f, 0.44f, 0.55f))
	];

	// ② 正文与回应的双栏：左叙事、右选项（现代 CRPG 的标准阅读动线）
	Body->AddSlot().AutoHeight().Padding(FMargin(18.f, 0.f, 18.f, 8.f))
	[
		SNew(SHorizontalBox)

		+ SHorizontalBox::Slot()
		.FillWidth(1.f)
		.VAlign(VAlign_Top)
		[
			MakeNarrativeBlock(View)
		]

		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Top)
		.Padding(FMargin(20.f, 0.f, 0.f, 0.f))
		[
			SNew(SBox).WidthOverride(520.f)
			[
				MakeResponsesBlock(View)
			]
		]
	];

	// ③ 底栏：热键提示 +（右侧）继续
	Body->AddSlot().AutoHeight()
	[
		MakeFooterBar(View, View.Choices.FilterByPredicate([](const FTCDialogueChoiceVM& Choice)
		{
			return !Choice.bIsImplicitContinue;
		}).Num())
	];

	ChildSlot
	[
		SNew(SBox)
		.WidthOverride(1340.f)
		[
			SNew(SVerticalBox)

			// 顶部金线：把控制台与场景"缝"在一起（纯装饰，不吃点击）
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBox)
				.HeightOverride(2.f)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(Palette::GoldBorder)
				]
			]

			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(Palette::PanelDeep)
				[
					Body
				]
			]
		]
	];
}

TSharedRef<SWidget> STCDialogueConsoleWidget::MakeSpeakerBlock(const FTCDialogueClientView& View)
{
	const FString Badge = GetEntityBadgeChar(View.DecisionOwner);
	const FString Speaker = FormatSpeakerName(View.SpeakerName);
	const int32 LineNumber = FMath::Max(1, View.History.Num());
	const FString Subtitle = FString::Printf(TEXT("对话 · 第 %d 句"), LineNumber);

	TSharedRef<SHorizontalBox> StatePills = SNew(SHorizontalBox);
	if (View.bHelpActive)
	{
		StatePills->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
		[
			MakePill(LOCTEXT("AssistOn", "协助 · 优势").ToString(),
				FLinearColor(0.12f, 0.30f, 0.20f, 0.95f), Palette::Success)
		];
	}
	if (View.bGuidanceActive)
	{
		StatePills->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[
			MakePill(LOCTEXT("GuidanceOn", "神导 · +1d4").ToString(),
				FLinearColor(0.14f, 0.26f, 0.30f, 0.95f), Palette::BonusTeal)
		];
	}

	return SNew(SHorizontalBox)

		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(18.f, 14.f, 14.f, 14.f))
		[
			SNew(SBox).WidthOverride(46.f).HeightOverride(46.f)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(Palette::GoldBorder)
				.Padding(FMargin(1.f))
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(Palette::PanelInset)
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(Badge))
						.ColorAndOpacity(FSlateColor(Palette::GoldTitle))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 20))
					]
				]
			]
		]

		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock)
				.Text(FText::FromString(Speaker))
				.ColorAndOpacity(FSlateColor(Palette::TextBody))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 19))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 3.f, 0.f, 0.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(Subtitle))
				.ColorAndOpacity(FSlateColor(Palette::TextDim))
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
			]
		]

		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(FMargin(14.f, 0.f, 10.f, 0.f))
		[
			StatePills
		]

		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 12.f, 0.f))
		[
			MakeButton(LOCTEXT("Leave", "离开 [Esc]").ToString(), FLinearColor(0.10f, 0.11f, 0.16f, 0.95f), Palette::TextMuted,
				[this]() -> FReply { ExitDialogue(); return FReply::Handled(); },
				true, FMargin(10.f, 4.f))
		];
}

TSharedRef<SWidget> STCDialogueConsoleWidget::MakeNarrativeBlock(const FTCDialogueClientView& View)
{
	TSharedRef<SVerticalBox> Column = SNew(SVerticalBox);

	// 历史台词：只回显最近 3 句（再多就把当前台词压出阅读焦点）
	const int32 HistoryCount = View.History.Num();
	if (HistoryCount >= 2)
	{
		const int32 FirstHistoryIdx = FMath::Max(0, HistoryCount - 4);
		for (int32 HistoryIdx = FirstHistoryIdx; HistoryIdx < HistoryCount - 1; ++HistoryIdx)
		{
			const FTCDialogueLine& Line = View.History[HistoryIdx];
			Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 1.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(FString::Printf(TEXT("%s：%s"),
					*FormatSpeakerName(Line.SpeakerName), *Line.LineText.ToString())))
				.ColorAndOpacity(FSlateColor(Line.bIsPassive ? Line.VoiceColor : Palette::TextDim))
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 11))
				.AutoWrapText(true)
			];
		}

		Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 8.f, 0.f, 8.f))
		[
			MakeDivider(FLinearColor(0.24f, 0.27f, 0.35f, 0.45f))
		];
	}

	// 当前台词：加大字号 + 左侧金条，一眼抓得住"现在在说什么"
	const bool bCurrentIsPassive = HistoryCount > 0 && View.History.Last().bIsPassive;
	const FLinearColor LineColor = bCurrentIsPassive ? View.History.Last().VoiceColor : Palette::TextBody;

	Column->AddSlot().AutoHeight()
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
		.BorderBackgroundColor(Palette::PanelInset)
		.Padding(FMargin(0.f, 8.f))
		[
			MakeAccentQuote(View.LineText, Palette::GoldBorder, LineColor, 19, true)
		]
	];

	// 检定拆解：d20 骰面 + 加值 + 辅助骰 + 优/劣势 + DC + 结果，逐项可见
	if (View.bHasLastRoll)
	{
		const FTCRollResult& Roll = View.LastRoll;
		TSharedRef<SHorizontalBox> RollRow = SNew(SHorizontalBox);

		auto AddPill = [&RollRow](TSharedRef<SWidget> Pill)
		{
			RollRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
			[
				Pill
			];
		};

		AddPill(RollPill(LOCTEXT("CheckTag", "检定").ToString(), Palette::GoldBadge, Palette::GoldTitle));
		AddPill(RollPill(FString::Printf(TEXT("d20 %d"), Roll.ChosenDie), Palette::PanelCard, Palette::TextBody));
		AddPill(RollPill(FString::Printf(TEXT("加值 %+d"), Roll.TotalBonus), Palette::PanelCard, Palette::TextBody));

		if (Roll.BonusDieTotal != 0)
		{
			AddPill(RollPill(FString::Printf(TEXT("辅助骰 %+d"), Roll.BonusDieTotal),
				FLinearColor(0.12f, 0.26f, 0.22f, 0.95f), Palette::BonusTeal));
		}

		if (Roll.AppliedAdvMode != ETCAdvantageMode::Normal)
		{
			const bool bTookHigh = (Roll.AppliedAdvMode == ETCAdvantageMode::Advantage);
			AddPill(RollPill(FString::Printf(TEXT("2d20 取%s %d/%d"), bTookHigh ? TEXT("高") : TEXT("低"),
				Roll.RawDie1, Roll.RawDie2), Palette::PanelInset, bTookHigh ? Palette::Success : Palette::Danger));
		}

		AddPill(RollPill(FString::Printf(TEXT("DC %d"), Roll.DC),
			FLinearColor(0.30f, 0.22f, 0.08f, 0.95f), Palette::GoldTitle));
		AddPill(RollPill(FString::Printf(TEXT("= %d"), Roll.FinalTotal), Palette::PanelCard, Palette::TextBody));
		AddPill(RollPill(
			Roll.bCritSuccess ? LOCTEXT("Crit", "大成功").ToString()
				: (Roll.bCritFail ? LOCTEXT("Fumble", "大失败").ToString()
					: (Roll.bSuccess ? LOCTEXT("Pass", "成功").ToString() : LOCTEXT("Fail", "失败").ToString())),
			Roll.bSuccess ? FLinearColor(0.10f, 0.28f, 0.16f, 0.95f) : FLinearColor(0.32f, 0.10f, 0.10f, 0.95f),
			Roll.bSuccess ? Palette::Success : Palette::Danger));

		Column->AddSlot().AutoHeight().Padding(FMargin(2.f, 10.f, 0.f, 0.f))
		[
			RollRow
		];

		// 加值构成（只写来源与数值，不写实现术语）
		FString ModifierText;
		for (const FTCModifierBreakdown& Mod : Roll.Breakdown)
		{
			const FString ModLabel = Mod.SourceLabel.ToString();
			if (ModLabel.IsEmpty())
			{
				continue;
			}
			if (Mod.DeltaValue != 0)
			{
				ModifierText += FString::Printf(TEXT("%s %+d   "), *ModLabel, Mod.DeltaValue);
			}
			else if (Mod.bGrantsAdvantage)
			{
				ModifierText += FString::Printf(TEXT("%s 优势   "), *ModLabel);
			}
			else if (Mod.bGrantsDisadvantage)
			{
				ModifierText += FString::Printf(TEXT("%s 劣势   "), *ModLabel);
			}
			else
			{
				ModifierText += ModLabel + TEXT("   ");
			}
		}

		if (!ModifierText.IsEmpty())
		{
			Column->AddSlot().AutoHeight().Padding(FMargin(2.f, 5.f, 0.f, 0.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(FString::Printf(TEXT("构成：%s"), *ModifierText)))
				.ColorAndOpacity(FSlateColor(Palette::TextDim))
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
				.AutoWrapText(true)
			];
		}
	}

	return Column;
}

TSharedRef<SWidget> STCDialogueConsoleWidget::MakeResponsesBlock(const FTCDialogueClientView& View)
{
	TSharedRef<SVerticalBox> Column = SNew(SVerticalBox);

	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))
	[
		SNew(STextBlock)
		.Text(LOCTEXT("ResponsesHeader", "回应"))
		.ColorAndOpacity(FSlateColor(Palette::TextDim))
		.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
	];

	int32 Rendered = 0;
	for (const FTCDialogueChoiceVM& Choice : View.Choices)
	{
		if (Choice.bIsImplicitContinue)
		{
			continue;
		}
		if (Rendered >= 6)
		{
			break;
		}
		++Rendered;
		Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 5.f))
		[
			MakeChoiceRow(Rendered, Choice)
		];
	}

	if (Rendered == 0)
	{
		// 没有分支时，"继续"才是本屏唯一动作：把它放大成主按钮，而不是留在右下角
		Column->AddSlot().AutoHeight()
		[
			SNew(SButton)
			.ButtonStyle(&GetRowButtonStyle())
			.ContentPadding(FMargin(0.f, 14.f))
			.OnClicked_Lambda([this]() -> FReply { ContinueDialogue(); return FReply::Handled(); })
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("ContinueBig", "继续 [Space]"))
					.ColorAndOpacity(FSlateColor(Palette::TextBody))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 13))
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.f, 4.f, 0.f, 0.f))
				[
					SNew(STextBlock)
					.Text(LOCTEXT("ContinueHint", "对方在等你开口"))
					.ColorAndOpacity(FSlateColor(Palette::TextDim))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
				]
			]
		];
	}

	return Column;
}

TSharedRef<SWidget> STCDialogueConsoleWidget::MakeChoiceRow(int32 BadgeNumber, const FTCDialogueChoiceVM& Choice)
{
	const bool bPlayable = !Choice.bIsLocked;
	const FLinearColor Accent = !bPlayable
		? FLinearColor(0.28f, 0.30f, 0.35f, 1.f)
		: (Choice.bIsRedCheck ? Palette::Danger : Palette::GoldBorder);

	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)

		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).WidthOverride(3.f)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(Accent)
			]
		]

		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(8.f, 0.f, 8.f, 0.f))
		[
			SNew(SBox).WidthOverride(22.f).HeightOverride(22.f)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(bPlayable ? Accent : FLinearColor(0.16f, 0.17f, 0.21f, 1.f))
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::FromInt(BadgeNumber)))
					.ColorAndOpacity(FSlateColor(bPlayable ? FLinearColor(0.04f, 0.05f, 0.08f) : Palette::TextDim))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
				]
			]
		]

		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(Choice.DisplayText)
			.ColorAndOpacity(FSlateColor(bPlayable ? Palette::TextBody : Palette::TextDim))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
			.AutoWrapText(true)
		];

	// 尾部标签：检定 / DC / 成功率 / 红检定 / 锁定
	TSharedRef<SHorizontalBox> Pills = SNew(SHorizontalBox);
	auto AddPill = [&Pills](TSharedRef<SWidget> Pill)
	{
		Pills->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(4.f, 0.f, 0.f, 0.f))
		[
			Pill
		];
	};

	if (Choice.bIsSkillCheck)
	{
		AddPill(MakePill(FormatSkillName(Choice.SkillId.ToString()), Palette::PanelCard, Palette::TextMuted));
		AddPill(MakePill(FString::Printf(TEXT("DC %d"), Choice.DC),
			FLinearColor(0.30f, 0.22f, 0.08f, 0.95f), Palette::GoldTitle));
		AddPill(MakePill(FString::Printf(TEXT("%.0f%%"), Choice.SuccessChancePct), Palette::PanelCard,
			Choice.SuccessChancePct >= 65.f ? Palette::Success
				: (Choice.SuccessChancePct >= 40.f ? Palette::Warning : Palette::Danger)));
	}
	if (Choice.bIsRedCheck)
	{
		AddPill(MakePill(LOCTEXT("RedCheck", "红检定").ToString(),
			FLinearColor(0.38f, 0.10f, 0.10f, 0.95f), FLinearColor(1.f, 0.72f, 0.72f)));
	}
	if (!bPlayable)
	{
		AddPill(MakePill(LOCTEXT("Locked", "锁定").ToString(),
			FLinearColor(0.18f, 0.18f, 0.22f, 0.95f), Palette::TextDim));
	}

	Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(6.f, 0.f, 8.f, 0.f))
	[
		Pills
	];

	TSharedRef<SWidget> Button = SNew(SButton)
		.ButtonStyle(&GetRowButtonStyle())
		.ContentPadding(FMargin(0.f, 7.f))
		.IsEnabled(bPlayable)
		.OnClicked_Lambda([this, ChoiceIndex = Choice.ChoiceIndex]() -> FReply
		{
			SelectChoice(ChoiceIndex);
			return FReply::Handled();
		})
		[
			Row
		];

	if (bPlayable)
	{
		return Button;
	}

	// 锁定项：按钮禁用，但把原因写在下面（玩家要看到"为什么不能选"）
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			Button
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(14.f, 2.f, 0.f, 0.f))
		[
			SNew(STextBlock)
			.Text(Choice.LockReason)
			.ColorAndOpacity(FSlateColor(Palette::Danger))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
			.AutoWrapText(true)
		];
}

TSharedRef<SWidget> STCDialogueConsoleWidget::MakeFooterBar(const FTCDialogueClientView& View, int32 SelectableChoices)
{
	TSharedRef<SHorizontalBox> Footer = SNew(SHorizontalBox);

	auto AddAssist = [this, &Footer](const FText& Label, bool bActive, FName AssistId)
	{
		Footer->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
		[
			MakeButton(Label.ToString(),
				bActive ? FLinearColor(0.14f, 0.36f, 0.24f, 0.98f) : FLinearColor(0.09f, 0.10f, 0.14f, 0.95f),
				bActive ? Palette::Success : Palette::TextMuted,
				[this, AssistId]() -> FReply { ToggleAssist(AssistId); return FReply::Handled(); },
				true, FMargin(9.f, 3.f))
		];
	};

	AddAssist(View.bHelpActive ? LOCTEXT("AssistOnShort", "[已开] 协助") : LOCTEXT("AssistOff", "协助"),
		View.bHelpActive, FName(TEXT("Help")));
	AddAssist(View.bGuidanceActive ? LOCTEXT("GuidanceOnShort", "[已开] 神导") : LOCTEXT("GuidanceOff", "神导"),
		View.bGuidanceActive, FName(TEXT("Guidance")));

	Footer->AddSlot().FillWidth(1.f).VAlign(VAlign_Center).Padding(FMargin(8.f, 0.f, 0.f, 0.f))
	[
		SNew(STextBlock)
		.Text(FText::FromString(SelectableChoices > 0
			? FString::Printf(TEXT("1-%d 选择回应   ·   Esc 离开"), FMath::Min(SelectableChoices, 6))
			: TEXT("Space 继续旁白   ·   Esc 离开")))
		.ColorAndOpacity(FSlateColor(Palette::TextDim))
		.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
	];

	// 无分支时"继续"已放大在右栏，底栏不再放第二个同名按钮（重复入口会让人犹豫点哪个）
	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
		.BorderBackgroundColor(Palette::PanelHeader)
		.Padding(FMargin(18.f, 7.f))
		[
			Footer
		];
}

void STCDialogueConsoleWidget::SelectChoice(int32 ChoiceIndex) const
{
	if (UTCUIManagerSubsystem* Manager = UIManager.Get())
	{
		Manager->OnDialogueChoiceSelected.Broadcast(ChoiceIndex);
	}
}

void STCDialogueConsoleWidget::ContinueDialogue() const
{
	if (UTCUIManagerSubsystem* Manager = UIManager.Get())
	{
		Manager->OnDialogueContinued.Broadcast();
	}
}

void STCDialogueConsoleWidget::ExitDialogue() const
{
	if (UTCUIManagerSubsystem* Manager = UIManager.Get())
	{
		Manager->OnDialogueExitRequested.Broadcast();
	}
}

void STCDialogueConsoleWidget::ToggleAssist(FName AssistId) const
{
	if (UTCUIManagerSubsystem* Manager = UIManager.Get())
	{
		Manager->OnDialogueAssistToggled.Broadcast(AssistId);
	}
}

#undef LOCTEXT_NAMESPACE
