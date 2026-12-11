// Copyright TheChiBaCity. All Rights Reserved.
//
// 技能人格化对话控制台（极乐迪斯科式内心声线 × BG3 检定选项）。
//
// 版式（2026-12-06 二次重做）：
//   顶  → 说话人：52×52 双框徽标牌 + 姓名（20 粗）+ 场景注脚（10 加字距）+ 状态 + 离开
//   中  → 左「叙事」：历史（淡）/ 当前台词（20 粗，左金条，宽内边距）/ 检定拆解
//         右「回应」：序号 + 技能人格 + 白/红检定 + DC + 成功率，正文独立成行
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
#include "Widgets/Layout/SScrollBox.h"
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
	// 只有存在历史区时才需要短时 Tick 来把滚动条送到末尾。
	SetCanTick(View.History.Num() >= 2);

	const int32 SelectableChoices = View.Choices.FilterByPredicate([](const FTCDialogueChoiceVM& Choice)
	{
		return !Choice.bIsImplicitContinue;
	}).Num();

	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeSpeakerBlock(View)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(26.f, 0.f, 26.f, 12.f))
		[
			MakeMindCabinet(View)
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

void STCDialogueConsoleWidget::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);

	if (NarrativeScroll.IsValid() && PendingAutoScrollFrames > 0)
	{
		NarrativeScroll->ScrollToEnd();
		--PendingAutoScrollFrames;
		if (PendingAutoScrollFrames == 0)
		{
			SetCanTick(false);
		}
	}
}

TSharedRef<SWidget> STCDialogueConsoleWidget::MakeSpeakerBlock(const FTCDialogueClientView& View)
{
	const FTCDialogueLine* CurrentLine = View.History.Num() > 0 ? &View.History.Last() : nullptr;
	const bool bVoiceLine = CurrentLine && CurrentLine->bIsPassive && !CurrentLine->VoiceName.IsEmpty();
	const FString Badge = bVoiceLine
		? CurrentLine->VoiceName.Left(1)
		: GetDialogueSpeakerBadgeChar(View.SpeakerName, View.DecisionOwner);
	const FString Speaker = bVoiceLine ? CurrentLine->VoiceName : FormatSpeakerName(View.SpeakerName);
	const FLinearColor SpeakerColor = bVoiceLine ? CurrentLine->VoiceColor : Palette::TextBody;
	const FLinearColor PortraitAccent = bVoiceLine ? CurrentLine->VoiceColor : Palette::Gold;
	const int32 LineNumber = FMath::Max(1, View.History.Num());
	const FString SpeakerSubtitle = bVoiceLine
		? FString::Printf(TEXT("内 心 声 线  ·  %s  ·  被动 %d / DC %d"),
			*FormatSkillName(CurrentLine->SkillTag.ToString()),
			CurrentLine->PassiveScore, CurrentLine->PassiveDC)
		: FString::Printf(TEXT("交 谈  ·  第 %d 句"), LineNumber);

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
			.BorderBackgroundColor(PortraitAccent)
			.Padding(FMargin(1.f))
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(bVoiceLine
					? PortraitAccent.CopyWithNewOpacity(0.16f)
					: FLinearColor(0.115f, 0.100f, 0.062f, 1.f))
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
						.ColorAndOpacity(FSlateColor(bVoiceLine ? SpeakerColor : Palette::GoldTitle))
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
				.ColorAndOpacity(FSlateColor(SpeakerColor))
				.Font(Font(20, true, 40))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(SpeakerSubtitle))
				.ColorAndOpacity(FSlateColor(bVoiceLine ? SpeakerColor.CopyWithNewOpacity(0.78f) : Palette::TextDim))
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

TSharedRef<SWidget> STCDialogueConsoleWidget::MakeMindCabinet(const FTCDialogueClientView& View)
{
	if (View.MindVoices.Num() == 0)
	{
		return SNew(SSpacer);
	}

	// 只让最可能被这幕调用的六条声线占据视线；当前发声声线始终保留。
	constexpr int32 VisibleCount = 6;
	TArray<const FTCDialogueVoiceVM*> Shown;
	for (int32 Index = 0; Index < FMath::Min(VisibleCount, View.MindVoices.Num()); ++Index)
	{
		Shown.Add(&View.MindVoices[Index]);
	}

	const FTCDialogueVoiceVM* ActiveVoice = View.MindVoices.FindByPredicate(
		[](const FTCDialogueVoiceVM& Voice) { return Voice.bActive; });
	const bool bActiveAlreadyShown = ActiveVoice && Shown.Contains(ActiveVoice);
	if (ActiveVoice && !bActiveAlreadyShown)
	{
		Shown.Last() = ActiveVoice;
	}

	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 12.f, 0.f))
		[
			SNew(SBox).WidthOverride(72.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(LOCTEXT("MindCabinetLabel", "心 智"))
					.ColorAndOpacity(FSlateColor(Palette::TextMuted))
					.Font(Font(10, true, 120))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 2.f, 0.f, 0.f))
				[
					SNew(STextBlock)
					.Text(LOCTEXT("MindCabinetLabel2", "内 阁"))
					.ColorAndOpacity(FSlateColor(Palette::TextDim))
					.Font(Font(9, false, 120))
				]
			]
		];

	for (int32 Index = 0; Index < Shown.Num(); ++Index)
	{
		const FTCDialogueVoiceVM& Voice = *Shown[Index];
		const FLinearColor Accent = Voice.bActive
			? Voice.PersonalityColor
			: Voice.PersonalityColor.CopyWithNewOpacity(0.72f);
		Row->AddSlot().FillWidth(1.f).VAlign(VAlign_Fill).Padding(FMargin(Index == 0 ? 0.f : 5.f, 0.f, 0.f, 0.f))
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(Voice.bActive ? Accent : Palette::HairlineSoft)
			.Padding(FMargin(1.f))
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(Voice.bActive
					? FLinearColor(Accent.R * 0.17f, Accent.G * 0.17f, Accent.B * 0.17f, 1.f)
					: Palette::PanelInset)
				.Padding(FMargin(8.f, 6.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Fill).Padding(FMargin(0.f, 0.f, 7.f, 0.f))
					[
						SNew(SBox).WidthOverride(Voice.bActive ? 3.f : 2.f)
						[
							SNew(SBorder)
							.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
							.BorderBackgroundColor(Accent)
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock)
							.Text(FText::FromString(Voice.VoiceName))
							.ColorAndOpacity(FSlateColor(Accent))
							.Font(Font(11, true, 20))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 2.f, 0.f, 0.f))
						[
							SNew(STextBlock)
							.Text(FText::FromString(FString::Printf(TEXT("%s · 被动 %d"),
								*Voice.SkillName, Voice.PassiveScore)))
							.ColorAndOpacity(FSlateColor(Voice.bActive
								? Accent.CopyWithNewOpacity(0.78f)
								: Palette::TextDim))
							.Font(Font(9, false, 30))
						]
					]
				]
			]
		];
	}

	return Row;
}

TSharedRef<SWidget> STCDialogueConsoleWidget::MakeNarrativeBlock(const FTCDialogueClientView& View)
{
	TSharedRef<SVerticalBox> Column = SNew(SVerticalBox);
	const int32 HistoryCount = View.History.Num();

	Column->AddSlot().AutoHeight()
	[
		MakeSectionLabel(LOCTEXT("NarrativeLabel", "叙 事").ToString(),
			HistoryCount > 1
				? FString::Printf(TEXT("前 %d 句 · 滚轮回看"), HistoryCount - 1)
				: FString())
	];

	// 历史台词：固定上限高度内滚动，长对话不会把控制台一路顶出屏幕。
	if (HistoryCount >= 2)
	{
		TSharedRef<SVerticalBox> HistoryRows = SNew(SVerticalBox);
		for (int32 HistoryIdx = 0; HistoryIdx < HistoryCount - 1; ++HistoryIdx)
		{
			const FTCDialogueLine& Line = View.History[HistoryIdx];
			const FString HistorySpeaker = Line.bIsPassive && !Line.VoiceName.IsEmpty()
				? Line.VoiceName
				: FormatSpeakerName(Line.SpeakerName);
			HistoryRows->AddSlot().AutoHeight().Padding(FMargin(0.f, HistoryIdx == 0 ? 0.f : 7.f, 6.f, 0.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 10.f, 0.f))
				[
					SNew(SBox).WidthOverride(Line.bIsPassive ? 2.f : 1.f).HeightOverride(16.f)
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
						*HistorySpeaker, *Line.LineText.ToString())))
					.ColorAndOpacity(FSlateColor(Line.bIsPassive ? Line.VoiceColor.CopyWithNewOpacity(0.75f) : Palette::TextDim))
					.Font(Font(11))
					.AutoWrapText(true)
				]
			];
		}

		Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 9.f, 0.f, 0.f))
		[
			SNew(SBox).MaxDesiredHeight(186.f)
			[
				SAssignNew(NarrativeScroll, SScrollBox)
				+ SScrollBox::Slot()
				[
					HistoryRows
				]
			]
		];

		// 控制台会随对话视图重建；布局完成后滚到末尾，让新台词始终位于视线内。
		PendingAutoScrollFrames = 2;
	}

	// 当前台词：内心声线先亮明"谁在说话"，再以人格色抬出台词。
	const FTCDialogueLine* CurrentLine = HistoryCount > 0 ? &View.History.Last() : nullptr;
	const bool bCurrentIsPassive = CurrentLine && CurrentLine->bIsPassive;
	const FLinearColor LineColor = bCurrentIsPassive ? CurrentLine->VoiceColor : Palette::TextBody;
	const FLinearColor LineAccent = bCurrentIsPassive ? CurrentLine->VoiceColor : Palette::Gold;

	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 14.f, 0.f, 0.f))
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
		.BorderBackgroundColor(bCurrentIsPassive
			? CurrentLine->VoiceColor.CopyWithNewOpacity(0.07f)
			: Palette::PanelInset)
		.Padding(FMargin(0.f, 14.f))
		[
			MakeAccentQuote(View.LineText, LineAccent, LineColor, bCurrentIsPassive ? 21 : 20, true)
		]
	];

	// 检定拆解：一条横带，项与项之间靠留白分组（比一排彩色 pill 更稳）
	if (View.bHasLastRoll)
	{
		const FTCRollResult& Roll = View.LastRoll;
		const FString CheckSkill = FormatSkillName(View.LastRollSkillTag.ToString());
		const FString VoiceName = View.LastRollVoiceName.IsEmpty() ? CheckSkill : View.LastRollVoiceName;
		const FLinearColor VoiceColor = View.LastRollVoiceName.IsEmpty() ? Palette::Gold : View.LastRollVoiceColor;
		const FString CheckType = View.LastRollCheckType == ETCCheckType::Red
			? LOCTEXT("RedCheckLong", "红色检定 · 仅此一次").ToString()
			: LOCTEXT("WhiteCheckLong", "白色检定 · 可借线索重试").ToString();

		Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 14.f, 0.f, 7.f))
		[
			MakeSectionLabel(LOCTEXT("RollSection", "技 能 检 定").ToString(), CheckType)
		];

		Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 7.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 9.f, 0.f))
			[
				MakePill(VoiceName, VoiceColor.CopyWithNewOpacity(0.14f), VoiceColor)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 9.f, 0.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(FString::Printf(TEXT("%s · %s检定"), *CheckSkill,
					View.LastRollCheckType == ETCCheckType::Red ? TEXT("红色") : TEXT("白色"))))
				.ColorAndOpacity(FSlateColor(VoiceColor))
				.Font(Font(12, true, 30))
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).HAlign(HAlign_Right)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Roll.bSuccess
					? LOCTEXT("VoiceApproves", "这条声线接受了你的说法").ToString()
					: LOCTEXT("VoiceObjects", "这条声线拒绝替你圆谎").ToString()))
				.ColorAndOpacity(FSlateColor(Roll.bSuccess
					? VoiceColor.CopyWithNewOpacity(0.78f)
					: Palette::Danger.CopyWithNewOpacity(0.85f)))
				.Font(Font(10, false, 35))
			]
		];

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

		const FString RollLabel = View.LastRollSkillTag.IsNone()
			? LOCTEXT("RollLabel", "检 定").ToString()
			: FString::Printf(TEXT("%s 检定"), *CheckSkill);
		AddItem(RollLabel,
			Roll.AppliedAdvMode == ETCAdvantageMode::Normal
				? FString::Printf(TEXT("d20 %d"), Roll.ChosenDie)
				: FString::Printf(TEXT("d20 %d / %d"), Roll.RawDie1, Roll.RawDie2),
			VoiceColor);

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
		: (Choice.bIsSkillCheck ? Choice.PersonalityColor
			: (Choice.bIsRedCheck ? Palette::Danger : Palette::Gold));
	const FString VoiceName = Choice.VoiceName.IsEmpty()
		? FormatSkillName(Choice.SkillId.ToString())
		: Choice.VoiceName;
	const FString CheckType = Choice.bIsRedCheck
		? LOCTEXT("RedCheck", "红色检定").ToString()
		: LOCTEXT("WhiteCheck", "白色检定").ToString();
	const FLinearColor ChanceColor = Choice.SuccessChancePct >= 65.f
		? Palette::Success
		: (Choice.SuccessChancePct >= 40.f ? Palette::Warning : Palette::Danger);

	TSharedRef<SHorizontalBox> Meta = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(10.f, 0.f, 9.f, 0.f))
		[
			SNew(SBox).WidthOverride(26.f).HeightOverride(26.f)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(bPlayable ? Accent : Palette::HairlineSoft)
				.Padding(FMargin(1.f))
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(bPlayable ? Accent.CopyWithNewOpacity(0.13f) : Palette::PanelInset)
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString::FromInt(BadgeNumber)))
						.ColorAndOpacity(FSlateColor(bPlayable ? Accent : Palette::TextDim))
						.Font(Font(11, true))
					]
				]
			]
		];

	if (Choice.bIsSkillCheck)
	{
		Meta->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
		[
			MakePill(VoiceName, Accent.CopyWithNewOpacity(0.13f), Accent)
		];
		Meta->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(FormatSkillName(Choice.SkillId.ToString())))
			.ColorAndOpacity(FSlateColor(bPlayable ? Palette::TextMuted : Palette::TextDim))
			.Font(Font(10, false, 40))
		];
		Meta->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
		[
			MakePill(CheckType, Choice.bIsRedCheck ? Palette::Danger.CopyWithNewOpacity(0.12f) : Palette::MutedBorder,
				Choice.bIsRedCheck ? Palette::Danger : Palette::TextDim)
		];
		Meta->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
		[
			MakePill(FString::Printf(TEXT("DC %d"), Choice.DC), Palette::MutedBorder, Palette::GoldTitle)
		];
		Meta->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 7.f, 0.f))
		[
			MakePill(FString::Printf(TEXT("%.0f%%"), Choice.SuccessChancePct),
				ChanceColor.CopyWithNewOpacity(0.10f), ChanceColor)
		];
		if (bPlayable)
		{
			Meta->AddSlot().AutoWidth().VAlign(VAlign_Center)
			[
				MakeHPBar(Choice.SuccessChancePct / 100.f, ChanceColor, 54.f, 3.f)
			];
		}
	}
	else
	{
		Meta->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
		[
			MakePill(LOCTEXT("ActionChoice", "行动").ToString(), Palette::MutedBorder, Palette::TextDim)
		];
	}

	if (!bPlayable)
	{
		Meta->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(7.f, 0.f, 0.f, 0.f))
		[
			MakePill(LOCTEXT("Locked", "锁定").ToString(), Palette::MutedBorder, Palette::TextDim)
		];
	}

	Meta->AddSlot().FillWidth(1.f)
	[
		SNew(SSpacer)
	];
	Meta->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 12.f, 0.f))
	[
		SNew(STextBlock)
		.Text(FText::FromString(bPlayable ? TEXT("›") : TEXT("·")))
		.ColorAndOpacity(FSlateColor(bPlayable ? Accent : Palette::TextDim))
		.Font(Font(14, true))
	];

	TSharedRef<SVerticalBox> Row = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			Meta
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(13.f, 6.f, 14.f, 0.f))
		[
			SNew(STextBlock)
			.Text(Choice.DisplayText)
			.ColorAndOpacity(FSlateColor(bPlayable ? Palette::TextBody : Palette::TextDim))
			.Font(Font(13, false, 8))
			.AutoWrapText(true)
		];

	TSharedRef<SWidget> RowButton = SNew(SButton)
		.ButtonStyle(&GetRowButtonStyle())
		.ContentPadding(FMargin(0.f, 8.f, 0.f, 10.f))
		.IsEnabled(bPlayable)
		.OnClicked_Lambda([this, ChoiceIndex = Choice.ChoiceIndex]() -> FReply
		{
			SelectChoice(ChoiceIndex);
			return FReply::Handled();
		})
		[
			Row
		];

	TSharedRef<SWidget> AccentedRow = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).WidthOverride(3.f)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(Accent)
			]
		]
		+ SHorizontalBox::Slot().FillWidth(1.f)
		[
			RowButton
		];

	if (bPlayable)
	{
		return AccentedRow;
	}

	// 锁定项：按钮禁用，但保留在列内并写出原因（玩家要看得见"为什么不能选"）
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			AccentedRow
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
