// Copyright TheChiBaCity. All Rights Reserved.
//
// 现代 CRPG 对话控制台（神界：原罪 / 正义之怒 / Underrail 一类布局）。
//
// 版式（2026-12-06 二次重做）：
//   顶  → 说话人：52×52 双框徽标牌 + 姓名（20 粗）+ 场景注脚（10 加字距）+ 状态 + 离开
//   中  → 左「叙事」：历史（淡）/ 当前台词（20 粗，左金条，宽内边距）/ 检定拆解
//         右「回应」：44px 行高、序号方牌、尾部检定标签、悬停整行亮起
//   底  → 协助 / 神导（状态点）+ 键位小方块提示
// 原则：不用高饱和色块表达层级；靠字号、明度、发丝线与留白。

#include "TCDialogueConsoleWidget.h"

#include "TCDialogueTypes.h"
#include "TCUIManagerSubsystem.h"
#include "TCUIStyle.h"

#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

using namespace TCUIStyle;

#define LOCTEXT_NAMESPACE "TCDialogueConsole"

void STCDialogueConsoleWidget::Construct(const FArguments& InArgs)
{
	UIManager = InArgs._UIManager;

	const UTCUIManagerSubsystem* Manager = UIManager.Get();
	const FTCDialogueClientView View = Manager ? Manager->GetDialogueView() : FTCDialogueClientView();

	const int32 SelectableChoices = View.Choices.FilterByPredicate([](const FTCDialogueChoiceVM& Choice)
	{
		return !Choice.bIsImplicitContinue;
	}).Num();

	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeSpeakerBlock(View)
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeRule(Palette::Hairline)
		]
		+ SVerticalBox::Slot().AutoHeight()
		.Padding(FMargin(26.f, 18.f, 26.f, 14.f))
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
			.Padding(FMargin(26.f, 0.f, 0.f, 0.f))
			[
				SNew(SBox).WidthOverride(540.f)
				[
					MakeResponsesBlock(View)
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeFooterBar(View, SelectableChoices)
		];

	ChildSlot
	[
		SNew(SBox)
		.WidthOverride(1480.f)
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
					.BorderBackgroundColor(Palette::Gold)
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

			// 底部收口：一条发丝线，让控制台"有边"而不是淡出
			+ SVerticalBox::Slot().AutoHeight()
			[
				MakeRule(Palette::Hairline)
			]
		]
	];
}

TSharedRef<SWidget> STCDialogueConsoleWidget::MakeSpeakerBlock(const FTCDialogueClientView& View)
{
	const FString Badge = GetEntityBadgeChar(View.DecisionOwner);
	const FString Speaker = FormatSpeakerName(View.SpeakerName);
	const int32 LineNumber = FMath::Max(1, View.History.Num());

	TSharedRef<SHorizontalBox> StateRow = SNew(SHorizontalBox);
	if (View.bHelpActive)
	{
		StateRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
		[
			MakePill(LOCTEXT("AssistOn", "协助 · 优势").ToString(), Palette::Success, Palette::Success)
		];
	}
	if (View.bGuidanceActive)
	{
		StateRow->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[
			MakePill(LOCTEXT("GuidanceOn", "神导 · +1d4").ToString(), Palette::BonusTeal, Palette::BonusTeal)
		];
	}

	// 52×52 双框徽标牌：外圈金线 + 内圈暗底，白盒阶段也能有"人物感"
	TSharedRef<SWidget> Portrait = SNew(SBox)
		.WidthOverride(52.f)
		.HeightOverride(52.f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(Palette::Gold)
			.Padding(FMargin(1.f))
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(FLinearColor(0.115f, 0.100f, 0.062f, 1.f))
				.Padding(FMargin(3.f))
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(Palette::Void)
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(Badge))
						.ColorAndOpacity(FSlateColor(Palette::GoldTitle))
						.Font(Font(22, true))
					]
				]
			]
		];

	return SNew(SHorizontalBox)

		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(26.f, 16.f, 16.f, 14.f))
		[
			Portrait
		]

		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock)
				.Text(FText::FromString(Speaker))
				.ColorAndOpacity(FSlateColor(Palette::TextBody))
				.Font(Font(20, true, 40))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(FString::Printf(TEXT("交 谈  ·  第 %d 句"), LineNumber)))
				.ColorAndOpacity(FSlateColor(Palette::TextDim))
				.Font(Font(10, false, 90))
			]
		]

		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(FMargin(16.f, 0.f, 12.f, 0.f))
		[
			StateRow
		]

		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 22.f, 0.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 7.f, 0.f))
			[
				MakeKeycap(TEXT("Esc"))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				MakeGhostButton(LOCTEXT("Leave", "离开对话").ToString(),
					[this]() -> FReply { ExitDialogue(); return FReply::Handled(); },
					true, FMargin(12.f, 5.f))
			]
		];
}

TSharedRef<SWidget> STCDialogueConsoleWidget::MakeNarrativeBlock(const FTCDialogueClientView& View)
{
	TSharedRef<SVerticalBox> Column = SNew(SVerticalBox);

	Column->AddSlot().AutoHeight()
	[
		MakeSectionLabel(LOCTEXT("NarrativeLabel", "叙 事").ToString(),
			View.History.Num() > 1
				? FString::Printf(TEXT("前 %d 句"), FMath::Min(View.History.Num() - 1, 3))
				: FString())
	];

	// 历史台词：低对比、小字号，只用来"接住上一句"，不跟当前台词抢焦点
	const int32 HistoryCount = View.History.Num();
	if (HistoryCount >= 2)
	{
		const int32 FirstHistoryIdx = FMath::Max(0, HistoryCount - 4);
		for (int32 HistoryIdx = FirstHistoryIdx; HistoryIdx < HistoryCount - 1; ++HistoryIdx)
		{
			const FTCDialogueLine& Line = View.History[HistoryIdx];
			Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 7.f, 0.f, 0.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 10.f, 0.f))
				[
					SNew(SBox).WidthOverride(1.f).HeightOverride(16.f)
					[
						SNew(SBorder)
						.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
						.BorderBackgroundColor(Line.bIsPassive ? Line.VoiceColor.CopyWithNewOpacity(0.5f) : Palette::HairlineSoft)
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("%s：%s"),
						*FormatSpeakerName(Line.SpeakerName), *Line.LineText.ToString())))
					.ColorAndOpacity(FSlateColor(Line.bIsPassive ? Line.VoiceColor.CopyWithNewOpacity(0.75f) : Palette::TextDim))
					.Font(Font(11))
					.AutoWrapText(true)
				]
			];
		}
	}

	// 当前台词：整块抬起来，20pt 粗体 + 左金条 + 上下留白
	const bool bCurrentIsPassive = HistoryCount > 0 && View.History.Last().bIsPassive;
	const FLinearColor LineColor = bCurrentIsPassive ? View.History.Last().VoiceColor : Palette::TextBody;

	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 14.f, 0.f, 0.f))
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
		.BorderBackgroundColor(Palette::PanelInset)
		.Padding(FMargin(0.f, 14.f))
		[
			MakeAccentQuote(View.LineText, Palette::Gold, LineColor, 20, true)
		]
	];

	// 检定拆解：一条横带，项与项之间靠留白分组（比一排彩色 pill 更稳）
	if (View.bHasLastRoll)
	{
		const FTCRollResult& Roll = View.LastRoll;

		TSharedRef<SHorizontalBox> Strip = SNew(SHorizontalBox);
		auto AddItem = [&Strip](const FString& Label, const FString& Value, const FLinearColor& ValueColor)
		{
			Strip->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 18.f, 0.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(Label))
					.ColorAndOpacity(FSlateColor(Palette::TextDim))
					.Font(Font(9, false, 80))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 2.f, 0.f, 0.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(Value))
					.ColorAndOpacity(FSlateColor(ValueColor))
					.Font(Font(13, true))
				]
			];
		};

		AddItem(LOCTEXT("RollLabel", "检 定").ToString(),
			Roll.AppliedAdvMode == ETCAdvantageMode::Normal
				? FString::Printf(TEXT("d20 %d"), Roll.ChosenDie)
				: FString::Printf(TEXT("d20 %d / %d"), Roll.RawDie1, Roll.RawDie2),
			Palette::GoldTitle);

		AddItem(LOCTEXT("BonusLabel", "加 值").ToString(),
			FString::Printf(TEXT("%+d"), Roll.TotalBonus), Palette::TextBody);

		if (Roll.BonusDieTotal != 0)
		{
			AddItem(LOCTEXT("BonusDieLabel", "辅助骰").ToString(),
				FString::Printf(TEXT("%+d"), Roll.BonusDieTotal), Palette::BonusTeal);
		}

		AddItem(TEXT("DC"), FString::FromInt(Roll.DC), Palette::TextBody);

		AddItem(LOCTEXT("TotalLabel", "结 果").ToString(),
			FString::Printf(TEXT("%d"), Roll.FinalTotal), Palette::TextBody);

		const FString Verdict = Roll.bCritSuccess ? LOCTEXT("Crit", "大成功").ToString()
			: (Roll.bCritFail ? LOCTEXT("Fumble", "大失败").ToString()
				: (Roll.bSuccess ? LOCTEXT("Pass", "成功").ToString() : LOCTEXT("Fail", "失败").ToString()));

		Strip->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(Roll.bSuccess
				? FLinearColor(0.13f, 0.34f, 0.21f, 1.f)
				: FLinearColor(0.34f, 0.13f, 0.13f, 1.f))
			.Padding(FMargin(10.f, 3.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(Verdict))
				.ColorAndOpacity(FSlateColor(Roll.bSuccess ? FLinearColor(0.86f, 0.98f, 0.90f) : FLinearColor(1.f, 0.88f, 0.88f)))
				.Font(Font(11, true, 60))
			]
		];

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

		Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 12.f, 0.f, 0.f))
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(Palette::HairlineSoft)
			.Padding(FMargin(1.f))
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(Palette::Void)
				.Padding(FMargin(14.f, 8.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						Strip
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 6.f, 0.f, 0.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(ModifierText.IsEmpty()
							? TEXT("构成：—")
							: FString::Printf(TEXT("构成：%s"), *ModifierText)))
						.ColorAndOpacity(FSlateColor(Palette::TextDim))
						.Font(Font(10))
						.AutoWrapText(true)
					]
				]
			]
		];
	}

	return Column;
}

TSharedRef<SWidget> STCDialogueConsoleWidget::MakeResponsesBlock(const FTCDialogueClientView& View)
{
	TSharedRef<SVerticalBox> Column = SNew(SVerticalBox);

	int32 Selectable = 0;
	for (const FTCDialogueChoiceVM& Choice : View.Choices)
	{
		if (!Choice.bIsImplicitContinue)
		{
			++Selectable;
		}
	}

	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 12.f))
	[
		MakeSectionLabel(LOCTEXT("ResponsesLabel", "回 应").ToString(),
			Selectable > 0 ? FString::Printf(TEXT("%d 项"), Selectable) : TEXT("无分支"))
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
		Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))
		[
			MakeChoiceRow(Rendered, Choice)
		];
	}

	if (Rendered == 0)
	{
		// 没有分支时"继续"是本屏唯一动作：做成金底主按钮，别藏在角落
		Column->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.f, 2.f, 0.f, 0.f))
		[
			SNew(SBox).WidthOverride(340.f)
			[
				MakePrimaryButton(LOCTEXT("ContinueBig", "继 续").ToString(),
					[this]() -> FReply { ContinueDialogue(); return FReply::Handled(); },
					true, FMargin(20.f, 13.f))
			]
		];

		Column->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.f, 9.f, 0.f, 0.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
			[
				MakeKeycap(TEXT("Space"), true)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("ContinueHint", "对方在等你开口"))
				.ColorAndOpacity(FSlateColor(Palette::TextDim))
				.Font(Font(10, false, 40))
			]
		];
	}

	return Column;
}

TSharedRef<SWidget> STCDialogueConsoleWidget::MakeChoiceRow(int32 BadgeNumber, const FTCDialogueChoiceVM& Choice)
{
	const bool bPlayable = !Choice.bIsLocked;
	const FLinearColor Accent = !bPlayable
		? Palette::Hairline
		: (Choice.bIsRedCheck ? Palette::Danger : Palette::Gold);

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

		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(10.f, 0.f, 10.f, 0.f))
		[
			SNew(SBox).WidthOverride(24.f).HeightOverride(24.f)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(bPlayable ? Palette::Gold : Palette::HairlineSoft)
				.Padding(FMargin(1.f))
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(bPlayable ? FLinearColor(0.10f, 0.085f, 0.045f, 1.f) : Palette::PanelInset)
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString::FromInt(BadgeNumber)))
						.ColorAndOpacity(FSlateColor(bPlayable ? Palette::GoldTitle : Palette::TextDim))
						.Font(Font(11, true))
					]
				]
			]
		]

		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(Choice.DisplayText)
			.ColorAndOpacity(FSlateColor(bPlayable ? Palette::TextBody : Palette::TextDim))
			.Font(Font(13, false, 10))
			.AutoWrapText(true)
		];

	// 尾部：检定标签 + 展开箭头（读作"这一行可以点"）
	TSharedRef<SHorizontalBox> Tail = SNew(SHorizontalBox);
	auto AddTail = [&Tail](TSharedRef<SWidget> Widget)
	{
		Tail->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(5.f, 0.f, 0.f, 0.f))
		[
			Widget
		];
	};

	if (Choice.bIsSkillCheck)
	{
		AddTail(MakePill(FormatSkillName(Choice.SkillId.ToString()), Palette::MutedBorder, Palette::TextMuted));
		AddTail(MakePill(FString::Printf(TEXT("DC %d"), Choice.DC), Palette::Gold, Palette::GoldTitle));
		AddTail(MakePill(FString::Printf(TEXT("%.0f%%"), Choice.SuccessChancePct), Palette::MutedBorder,
			Choice.SuccessChancePct >= 65.f ? Palette::Success
				: (Choice.SuccessChancePct >= 40.f ? Palette::Warning : Palette::Danger)));
	}
	if (Choice.bIsRedCheck)
	{
		AddTail(MakePill(LOCTEXT("RedCheck", "红检定").ToString(), Palette::Danger, Palette::Danger));
	}
	if (!bPlayable)
	{
		AddTail(MakePill(LOCTEXT("Locked", "锁定").ToString(), Palette::MutedBorder, Palette::TextDim));
	}

	Tail->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(4.f, 0.f, 12.f, 0.f))
	[
		SNew(STextBlock)
		.Text(FText::FromString(bPlayable ? TEXT("›") : TEXT("·")))
		.ColorAndOpacity(FSlateColor(bPlayable ? Palette::Gold : Palette::TextDim))
		.Font(Font(14, true))
	];

	Row->AddSlot().AutoWidth().VAlign(VAlign_Center)
	[
		Tail
	];

	TSharedRef<SWidget> RowButton = SNew(SButton)
		.ButtonStyle(&GetRowButtonStyle())
		.ContentPadding(FMargin(0.f, 11.f))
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
		return RowButton;
	}

	// 锁定项：按钮禁用，但保留在列内并写出原因（玩家要看得见"为什么不能选"）
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			RowButton
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(17.f, 3.f, 8.f, 2.f))
		[
			SNew(STextBlock)
			.Text(Choice.LockReason)
			.ColorAndOpacity(FSlateColor(FLinearColor(Palette::Danger.R, Palette::Danger.G, Palette::Danger.B, 0.85f)))
			.Font(Font(10))
			.AutoWrapText(true)
		];
}

TSharedRef<SWidget> STCDialogueConsoleWidget::MakeFooterBar(const FTCDialogueClientView& View, int32 SelectableChoices)
{
	TSharedRef<SHorizontalBox> Footer = SNew(SHorizontalBox);

	auto AddAssist = [this, &Footer](const FText& Label, bool bActive, FName AssistId)
	{
		Footer->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 8.f, 0.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 7.f, 0.f))
			[
				SNew(SBox).WidthOverride(6.f).HeightOverride(6.f)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(bActive ? Palette::Success : Palette::Hairline)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				MakeGhostButton(Label.ToString(),
					[this, AssistId]() -> FReply { ToggleAssist(AssistId); return FReply::Handled(); },
					true, FMargin(10.f, 4.f))
			]
		];
	};

	AddAssist(View.bHelpActive ? LOCTEXT("AssistOnShort", "协助已开 · 优势") : LOCTEXT("AssistOff", "协助 · 优势"),
		View.bHelpActive, FName(TEXT("Help")));
	AddAssist(View.bGuidanceActive ? LOCTEXT("GuidanceOnShort", "神导已开 · +1d4") : LOCTEXT("GuidanceOff", "神导 · +1d4"),
		View.bGuidanceActive, FName(TEXT("Guidance")));

	Footer->AddSlot().FillWidth(1.f).VAlign(VAlign_Center).Padding(FMargin(12.f, 0.f, 0.f, 0.f))
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 5.f, 0.f))
		[
			MakeKeycap(SelectableChoices > 0
				? FString::Printf(TEXT("1-%d"), FMath::Min(SelectableChoices, 6))
				: TEXT("Space"))
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(FText::FromString(SelectableChoices > 0 ? LOCTEXT("HintPick", "选择回应").ToString() : LOCTEXT("HintContinue", "继续旁白").ToString()))
			.ColorAndOpacity(FSlateColor(Palette::TextDim))
			.Font(Font(10, false, 40))
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(14.f, 0.f, 5.f, 0.f))
		[
			MakeKeycap(TEXT("Esc"))
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(FText::FromString(LOCTEXT("HintLeave", "离开").ToString()))
			.ColorAndOpacity(FSlateColor(Palette::TextDim))
			.Font(Font(10, false, 40))
		]
	];

	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
		.BorderBackgroundColor(FLinearColor(0.030f, 0.037f, 0.052f, 0.98f))
		.Padding(FMargin(26.f, 8.f))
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
