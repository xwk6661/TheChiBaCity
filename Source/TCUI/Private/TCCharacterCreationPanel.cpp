// Copyright TheChiBaCity. All Rights Reserved.
//
// 开场车卡面板（数据驱动 + 三栏版式）
//
//   左：职业（竖向列表，条数来自数据；选中项左侧金条 + 金线外框 + 提亮）
//   中：六维（大数字 + 修正值 + −/＋，4 点自由加点，实时显示剩余）
//   右：动作快捷栏预览（AbilityIds 顺序 = 槽位顺序，未定义动作标红）+ 开局概览
//   底：姓名 / 名牌字 + 沿用默认 / 开始冒险（唯一金色主按钮）
//
// 状态留在面板自身；加点与换职业只重建本面板（延后一帧，避免在按钮回调里删自己），
// 不走整块 HUD 刷新——否则选中职业与已分配点数会被重置。

#include "TCCharacterCreationPanel.h"

#include "TCCombatActionCatalog.h"
#include "TCItemCatalog.h"
#include "TCUIManagerSubsystem.h"
#include "TCUIStyle.h"

#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Containers/Ticker.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"

using namespace TCUIStyle;

#define LOCTEXT_NAMESPACE "TCCharacterCreation"

namespace
{
	const TCHAR* ScoreFullNames[6] = { TEXT("力量"), TEXT("敏捷"), TEXT("体质"), TEXT("智力"), TEXT("感知"), TEXT("魅力") };
	const TCHAR* ScoreTagNames[6] = { TEXT("STR"), TEXT("DEX"), TEXT("CON"), TEXT("INT"), TEXT("WIS"), TEXT("CHA") };

	int32 ScoreValue(const FTCAbilityScores& Scores, int32 Index)
	{
		switch (Index)
		{
		case 0: return Scores.Strength;
		case 1: return Scores.Dexterity;
		case 2: return Scores.Constitution;
		case 3: return Scores.Intelligence;
		case 4: return Scores.Wisdom;
		case 5: return Scores.Charisma;
		default: return 10;
		}
	}

	void SetScoreValue(FTCAbilityScores& Scores, int32 Index, int32 Value)
	{
		switch (Index)
		{
		case 0: Scores.Strength = Value; break;
		case 1: Scores.Dexterity = Value; break;
		case 2: Scores.Constitution = Value; break;
		case 3: Scores.Intelligence = Value; break;
		case 4: Scores.Wisdom = Value; break;
		case 5: Scores.Charisma = Value; break;
		default: break;
		}
	}

	FString ModifierText(int32 Score)
	{
		const int32 Mod = FMath::FloorToInt((Score - 10) * 0.5f);
		return FString::Printf(TEXT("%+d"), Mod);
	}

	FString CostBadgeOf(const FTCCombatActionDef& Def)
	{
		if (Def.CostType == ETCActionCostType::BonusAction)
		{
			return TEXT("附赠");
		}
		return Def.SpellLevel > 0 ? TEXT("1环") : TEXT("主");
	}

	FString MainHandName(const FTCClassCard& Card)
	{
		for (const FTCSlotItemEntry& Entry : Card.Equipment)
		{
			if (Entry.Slot == ETCEquipSlot::MainHand && !Entry.ItemId.IsNone())
			{
				return UTCItemCatalog::GetItemDisplayName(Entry.ItemId);
			}
		}
		return TEXT("徒手");
	}
}

void STCCharacterCreationPanel::Construct(const FArguments& InArgs)
{
	UIManager = InArgs._UIManager;

	RootBox = SNew(SVerticalBox);

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
		.BorderBackgroundColor(Palette::Scrim)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(1440.f)
			[
				MakePanel(RootBox.ToSharedRef(), Palette::Hairline, FMargin(26.f, 22.f), true, false)
			]
		]
	];

	// 首个职业作为默认选中：模板与草稿必须同时初始化，否则"剩余点数"会算错
	const TArray<FTCClassCard>& Classes = UTCItemCatalog::GetAllClasses();
	if (Classes.Num() > 0)
	{
		SelectedIndex = 0;
		TemplateScores = Classes[0].AbilityScores;
		DraftScores = TemplateScores;
		if (!Classes[0].BadgeChar.IsEmpty())
		{
			BadgeChar = Classes[0].BadgeChar;
		}
	}

	Rebuild();
}

void STCCharacterCreationPanel::RequestRebuild()
{
	TWeakPtr<STCCharacterCreationPanel> WeakSelf = SharedThis(this);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakSelf](float) -> bool
	{
		if (TSharedPtr<STCCharacterCreationPanel> Self = WeakSelf.Pin())
		{
			Self->Rebuild();
		}
		return false;
	}));
}

void STCCharacterCreationPanel::Rebuild()
{
	if (!RootBox.IsValid())
	{
		return;
	}

	RootBox->ClearChildren();

	// ── 页眉：小标号 + 大标题 + 右注 ───────────────────────────────
	RootBox->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock)
				.Text(FText::FromString(LOCTEXT("Eyebrow", "调 查 员 档 案  /  开 场").ToString()))
				.ColorAndOpacity(FSlateColor(Palette::GoldBorder))
				.Font(Font(10, true, 160))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 6.f, 0.f, 0.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(LOCTEXT("Title", "创建你的调查员").ToString()))
				.ColorAndOpacity(FSlateColor(Palette::TextBody))
				.Font(Font(26, true, 40))
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)
		[
			SNew(STextBlock)
			.Text(FText::FromString(LOCTEXT("Subtitle", "选职业 · 分配 4 点六维 · 决定开局的技能栏").ToString()))
			.ColorAndOpacity(FSlateColor(Palette::TextDim))
			.Font(Font(11, false, 40))
		]
	];

	RootBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 16.f, 0.f, 18.f))
	[
		MakeRule(Palette::Hairline)
	];

	// ── 主体三栏 ───────────────────────────────────────────────
	const TArray<FTCClassCard>& Classes = UTCItemCatalog::GetAllClasses();

	TSharedRef<SVerticalBox> ClassColumn = SNew(SVerticalBox);
	ClassColumn->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))
	[
		MakeSectionLabel(LOCTEXT("ClassLabel", "职 业").ToString(), FString::Printf(TEXT("%d 项"), Classes.Num()))
	];
	for (int32 Index = 0; Index < Classes.Num(); ++Index)
	{
		ClassColumn->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
		[
			MakeClassCard(Index)
		];
	}

	RootBox->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)

		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)
		[
			SNew(SBox).WidthOverride(430.f)
			[
				ClassColumn
			]
		]

		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(FMargin(26.f, 0.f, 0.f, 0.f))
		[
			SNew(SBox).WidthOverride(470.f)
			[
				MakeScoreBlock()
			]
		]

		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Top).Padding(FMargin(26.f, 0.f, 0.f, 0.f))
		[
			MakeHotbarPreview()
		]
	];

	// ── 页脚：身份 + 确认 ───────────────────────────────────────
	RootBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 20.f, 0.f, 0.f))
	[
		MakeRule(Palette::Hairline)
	];

	TSharedRef<SVerticalBox> NameStack = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock)
			.Text(FText::FromString(LOCTEXT("NameLabel", "姓 名").ToString()))
			.ColorAndOpacity(FSlateColor(Palette::TextDim))
			.Font(Font(9, true, 80))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))
		[
			SNew(SBox).WidthOverride(300.f)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(Palette::Hairline)
				.Padding(FMargin(1.f))
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(Palette::Void)
					[
						SNew(SEditableTextBox)
						.Text(FText::FromString(PlayerName))
						.ForegroundColor(FSlateColor(Palette::TextBody))
						.Font(Font(13))
						.Padding(FMargin(9.f, 5.f))
						.OnTextChanged_Lambda([this](const FText& NewText)
						{
							PlayerName = NewText.ToString();
						})
					]
				]
			]
		];

	TSharedRef<SVerticalBox> BadgeStack = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock)
			.Text(FText::FromString(LOCTEXT("BadgeLabel", "名 牌 字").ToString()))
			.ColorAndOpacity(FSlateColor(Palette::TextDim))
			.Font(Font(9, true, 80))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))
		[
			SNew(SBox).WidthOverride(48.f)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(Palette::GoldBorder)
				.Padding(FMargin(1.f))
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(Palette::Void)
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					[
						SNew(SEditableTextBox)
						.Text(FText::FromString(BadgeChar))
						.ForegroundColor(FSlateColor(Palette::GoldTitle))
						.Font(Font(15, true))
						.Padding(FMargin(6.f, 5.f))
						.OnTextChanged_Lambda([this](const FText& NewText)
						{
							BadgeChar = NewText.ToString().Left(1);
						})
					]
				]
			]
		];

	RootBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 14.f, 0.f, 0.f))
	[
		SNew(SHorizontalBox)

		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)
		[
			NameStack
		]

		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(FMargin(20.f, 0.f, 0.f, 0.f))
		[
			BadgeStack
		]

		+ SHorizontalBox::Slot().FillWidth(1.f)[ SNew(SSpacer) ]

		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 10.f, 0.f))
		[
			MakeGhostButton(LOCTEXT("Skip", "沿用默认（调查员）").ToString(),
				[this]() -> FReply { Skip(); return FReply::Handled(); },
				true, FMargin(16.f, 9.f))
		]

		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)
		[
			MakePrimaryButton(LOCTEXT("Confirm", "开 始 冒 险").ToString(),
				[this]() -> FReply { Confirm(); return FReply::Handled(); },
				true, FMargin(28.f, 11.f))
		]
	];
}

TSharedRef<SWidget> STCCharacterCreationPanel::MakeClassCard(int32 ClassIndex)
{
	const TArray<FTCClassCard>& Classes = UTCItemCatalog::GetAllClasses();
	if (!Classes.IsValidIndex(ClassIndex))
	{
		return SNew(SSpacer);
	}

	const FTCClassCard& Card = Classes[ClassIndex];
	const bool bSelected = (SelectedIndex == ClassIndex);
	const FString WeaponText = MainHandName(Card);

	TSharedRef<SWidget> Body = SNew(SHorizontalBox)

		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).WidthOverride(2.f)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(bSelected ? Palette::Gold : FLinearColor(0.f, 0.f, 0.f, 0.f))
			]
		]

		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(12.f, 0.f, 12.f, 0.f))
		[
			SNew(SBox).WidthOverride(34.f).HeightOverride(34.f)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(bSelected ? Palette::GoldBorder : Palette::HairlineSoft)
				.Padding(FMargin(1.f))
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(Palette::Void)
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(Card.BadgeChar))
						.ColorAndOpacity(FSlateColor(bSelected ? Palette::GoldTitle : Palette::TextMuted))
						.Font(Font(15, true))
					]
				]
			]
		]

		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(FMargin(0.f, 2.f, 10.f, 2.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock)
				.Text(FText::FromString(Card.DisplayName))
				.ColorAndOpacity(FSlateColor(bSelected ? Palette::TextBody : Palette::TextMuted))
				.Font(Font(14, true, 40))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 3.f, 0.f, 0.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(FString::Printf(TEXT("%s · %d 动作 · d%u"),
					*WeaponText, Card.AbilityIds.Num(), static_cast<uint32>(FMath::Max(4, Card.HitDieSides)))))
				.ColorAndOpacity(FSlateColor(Palette::TextDim))
				.Font(Font(10, false, 30))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(Card.Summary))
				.ColorAndOpacity(FSlateColor(bSelected ? Palette::TextMuted : Palette::TextDim))
				.Font(Font(10))
				.AutoWrapText(true)
			]
		];

	TSharedRef<SWidget> CardWidget = SNew(SButton)
		.ButtonStyle(&GetRowButtonStyle())
		.ContentPadding(FMargin(0.f, 9.f))
		.OnClicked_Lambda([this, ClassIndex]()
		{
			SelectClass(ClassIndex);
			return FReply::Handled();
		})
		[
			Body
		];

	// 选中项：外框换金线 + 底色提亮；未选中只给发丝边
	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
		.BorderBackgroundColor(bSelected ? Palette::GoldBorder : Palette::HairlineSoft)
		.Padding(FMargin(1.f))
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(bSelected ? Palette::PanelCardSelected : FLinearColor(0.f, 0.f, 0.f, 0.f))
			[
				CardWidget
			]
		];
}

TSharedRef<SWidget> STCCharacterCreationPanel::MakeScoreBlock()
{
	TSharedRef<SVerticalBox> Column = SNew(SVerticalBox);

	const int32 Remaining = RemainingPoints();

	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			MakeSectionLabel(LOCTEXT("ScoresLabel", "六 维").ToString())
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(10.f, 0.f, 0.f, 0.f))
		[
			MakePill(FString::Printf(TEXT("余 %d / %d"), Remaining, FreePointBudget),
				Remaining > 0 ? Palette::Gold : Palette::MutedBorder,
				Remaining > 0 ? Palette::GoldTitle : Palette::TextDim)
		]
	];

	for (int32 AttributeIndex = 0; AttributeIndex < 6; ++AttributeIndex)
	{
		const int32 Value = ScoreValue(DraftScores, AttributeIndex);
		const int32 TemplateValue = ScoreValue(TemplateScores, AttributeIndex);
		const int32 Delta = Value - TemplateValue;
		const bool bCanDecrease = (Value > 8);
		const bool bCanIncrease = (Value < 18) && (Remaining > 0);

		Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 3.f))
		[
			SNew(SHorizontalBox)

			// 名称 + 英文缩写
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(74.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(ScoreFullNames[AttributeIndex]))
						.ColorAndOpacity(FSlateColor(Palette::TextMuted))
						.Font(Font(12, true, 20))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(ScoreTagNames[AttributeIndex]))
						.ColorAndOpacity(FSlateColor(Palette::TextDim))
						.Font(Font(9, false, 80))
					]
				]
			]

			// − / 数值 / ＋
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
			[
				SNew(SBox).WidthOverride(26.f).HeightOverride(26.f)
				[
					SNew(SButton)
					.ButtonStyle(&GetRowButtonStyle())
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					.IsEnabled(bCanDecrease)
					.OnClicked_Lambda([this, AttributeIndex]() -> FReply { AdjustScore(AttributeIndex, -1); return FReply::Handled(); })
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("−")))
						.ColorAndOpacity(FSlateColor(bCanDecrease ? Palette::TextBody : Palette::TextDim))
						.Font(Font(14, true))
					]
				]
			]

			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(86.f).HAlign(HAlign_Center)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString::FromInt(Value)))
						.ColorAndOpacity(FSlateColor(Delta != 0 ? Palette::GoldTitle : Palette::TextBody))
						.Font(Font(22, true))
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(7.f, 0.f, 0.f, 0.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString::Printf(TEXT("(%s)"), *ModifierText(Value))))
						.ColorAndOpacity(FSlateColor(Palette::TextDim))
						.Font(Font(10, false, 20))
					]
				]
			]

			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(6.f, 0.f, 12.f, 0.f))
			[
				SNew(SBox).WidthOverride(26.f).HeightOverride(26.f)
				[
					SNew(SButton)
					.ButtonStyle(&GetRowButtonStyle())
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					.IsEnabled(bCanIncrease)
					.OnClicked_Lambda([this, AttributeIndex]() -> FReply { AdjustScore(AttributeIndex, 1); return FReply::Handled(); })
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("＋")))
						.ColorAndOpacity(FSlateColor(bCanIncrease ? Palette::GoldTitle : Palette::TextDim))
						.Font(Font(14, true))
					]
				]
			]

			// 相对模板的变化：只在改过时变金色，避免满屏噪声
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Delta == 0
					? FString::Printf(TEXT("基础 %d"), TemplateValue)
					: FString::Printf(TEXT("基础 %d   %+d"), TemplateValue, Delta)))
				.ColorAndOpacity(FSlateColor(Delta == 0 ? Palette::TextDim : Palette::GoldBorder))
				.Font(Font(10, false, 30))
			]
		];
	}

	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 10.f, 0.f, 0.f))
	[
		SNew(STextBlock)
		.Text(FText::FromString(LOCTEXT("ScoreHint", "加点直接写进本局角色卡（与 CSV / 资产同一条通道）；单属性 8–18，下调模板属性可退回点数。").ToString()))
		.ColorAndOpacity(FSlateColor(Palette::TextDim))
		.Font(Font(10))
		.AutoWrapText(true)
	];

	return Column;
}

TSharedRef<SWidget> STCCharacterCreationPanel::MakeHotbarPreview()
{
	TSharedRef<SVerticalBox> Column = SNew(SVerticalBox);

	const TArray<FTCClassCard>& Classes = UTCItemCatalog::GetAllClasses();
	if (!Classes.IsValidIndex(SelectedIndex))
	{
		return Column;
	}

	const FTCClassCard& Card = Classes[SelectedIndex];

	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))
	[
		MakeSectionLabel(LOCTEXT("HotbarLabel", "开 局 技 能 栏").ToString(),
			FString::Printf(TEXT("%d / %d 项上栏"), FMath::Min(10, Card.AbilityIds.Num()), Card.AbilityIds.Num()))
	];

	// 两列 × 若干行：每格 = 键位方牌 + 动作名 + 消耗/效果
	TSharedRef<SHorizontalBox> Columns = SNew(SHorizontalBox);
	const int32 PerColumn = FMath::Max(1, FMath::DivideAndRoundUp(Card.AbilityIds.Num(), 2));

	for (int32 Col = 0; Col < 2; ++Col)
	{
		TSharedRef<SVerticalBox> ColBox = SNew(SVerticalBox);
		for (int32 Row = 0; Row < PerColumn; ++Row)
		{
			const int32 SlotIdx = Col * PerColumn + Row;
			if (!Card.AbilityIds.IsValidIndex(SlotIdx))
			{
				break;
			}

			const FName AbilityId = Card.AbilityIds[SlotIdx];
			const FTCCombatActionDef* Def = UTCCombatActionCatalog::FindActionDef(AbilityId);
			const FString Key = (SlotIdx < 9) ? FString::FromInt(SlotIdx + 1) : TEXT("0");
			const bool bDefined = (Def != nullptr);

			ColBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(bDefined ? Palette::HairlineSoft : Palette::Danger)
				.Padding(FMargin(1.f))
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(bDefined
						? (Def->SpellLevel > 0 ? FLinearColor(0.085f, 0.078f, 0.135f, 1.f) : Palette::PanelCard)
						: FLinearColor(0.150f, 0.070f, 0.070f, 1.f))
					.Padding(FMargin(8.f, 6.f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 8.f, 0.f))
						[
							MakeKeycap(Key, bDefined)
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 7.f, 0.f))
						[
							MakeIconBadge(bDefined ? Def->IconBadge : TEXT("?"),
								bDefined ? Def->AccentColor : Palette::Danger, 22.f, false)
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(STextBlock)
								.Text(FText::FromString(bDefined ? Def->DisplayName.ToString() : AbilityId.ToString()))
								.ColorAndOpacity(FSlateColor(bDefined ? Palette::TextBody : Palette::Danger))
								.Font(Font(11, false, 20))
								.AutoWrapText(true)
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 2.f, 0.f, 0.f))
							[
								SNew(STextBlock)
								.Text(FText::FromString(bDefined
									? FString::Printf(TEXT("%s · %s"), *CostBadgeOf(*Def), *Def->DamageOrEffectText)
									: TEXT("动作表里没有这一项")))
								.ColorAndOpacity(FSlateColor(Palette::TextDim))
								.Font(Font(9))
								.AutoWrapText(true)
							]
						]
					]
				]
			];
		}

		Columns->AddSlot().FillWidth(1.f).Padding(FMargin(Col == 0 ? 0.f : 5.f, 0.f, Col == 0 ? 5.f : 0.f, 0.f))
		[
			ColBox
		];
	}

	Column->AddSlot().AutoHeight()
	[
		Columns
	];

	// 开局概览：一眼看到"这局会以什么状态开始"
	const int32 ConMod = FMath::FloorToInt((ScoreValue(DraftScores, 2) - 10) * 0.5f);
	const int32 MaxHP = FMath::Max(1, Card.HitDieSides + ConMod);
	const FString WeaponText = MainHandName(Card);

	auto MakeStat = [](const FString& Label, const FString& Value, float RightPad)
	{
		return SNew(SBox).Padding(FMargin(0.f, 0.f, RightPad, 0.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text(FText::FromString(Label))
						.ColorAndOpacity(FSlateColor(Palette::TextDim)).Font(Font(9, false, 80))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 2.f, 0.f, 0.f))
				[
					SNew(STextBlock).Text(FText::FromString(Value))
						.ColorAndOpacity(FSlateColor(Palette::TextBody)).Font(Font(13, false, 20))
				]
			];
	};

	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 10.f, 0.f, 0.f))
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
		.BorderBackgroundColor(Palette::HairlineSoft)
		.Padding(FMargin(1.f))
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(Palette::Void)
			.Padding(FMargin(12.f, 9.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					MakeStat(TEXT("生命"), FString::FromInt(MaxHP), 18.f)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					MakeStat(TEXT("主手"), WeaponText, 18.f)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					MakeStat(TEXT("熟练"), FString::Printf(TEXT("%d 项"), Card.SkillTags.Num()), 18.f)
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					MakeStat(TEXT("物资"), FString::Printf(TEXT("%d 种"), Card.StartingItems.Num()), 0.f)
				]
			]
		]
	];

	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 8.f, 0.f, 0.f))
	[
		SNew(STextBlock)
		.Text(FText::FromString(LOCTEXT("HotbarHint", "槽位顺序就是职业卡 AbilityIds 的顺序：改表即改栏，不必改代码。").ToString()))
		.ColorAndOpacity(FSlateColor(Palette::TextDim))
		.Font(Font(10))
		.AutoWrapText(true)
	];

	return Column;
}

void STCCharacterCreationPanel::SelectClass(int32 ClassIndex)
{
	const TArray<FTCClassCard>& Classes = UTCItemCatalog::GetAllClasses();
	if (!Classes.IsValidIndex(ClassIndex))
	{
		return;
	}

	SelectedIndex = ClassIndex;
	TemplateScores = Classes[ClassIndex].AbilityScores;
	DraftScores = TemplateScores;
	if (!Classes[ClassIndex].BadgeChar.IsEmpty())
	{
		BadgeChar = Classes[ClassIndex].BadgeChar;
	}

	// 换职业要连"技能栏预览 + 概览"一起换：下一帧重建，避免在按钮回调里删自己
	RequestRebuild();
}

int32 STCCharacterCreationPanel::RemainingPoints() const
{
	int32 Used = 0;
	for (int32 AttributeIndex = 0; AttributeIndex < 6; ++AttributeIndex)
	{
		Used += ScoreValue(DraftScores, AttributeIndex) - ScoreValue(TemplateScores, AttributeIndex);
	}
	return FMath::Clamp(FreePointBudget - Used, 0, FreePointBudget);
}

void STCCharacterCreationPanel::AdjustScore(int32 AttributeIndex, int32 Delta)
{
	const int32 Current = ScoreValue(DraftScores, AttributeIndex);
	const int32 Target = FMath::Clamp(Current + Delta, 8, 18);
	if (Target == Current)
	{
		return;
	}

	if (Delta > 0 && RemainingPoints() <= 0)
	{
		return;
	}

	SetScoreValue(DraftScores, AttributeIndex, Target);
	RequestRebuild();
}

void STCCharacterCreationPanel::Confirm()
{
	const TArray<FTCClassCard>& Classes = UTCItemCatalog::GetAllClasses();
	if (!Classes.IsValidIndex(SelectedIndex))
	{
		Skip();
		return;
	}

	const FTCClassCard& Class = Classes[SelectedIndex];

	// 与自动化演示共用同一条构造路径（见 UTCItemCatalog::MakePlayerCardFromClass）
	FTCCharacterCard Card = UTCItemCatalog::MakePlayerCardFromClass(Class, PlayerName);
	Card.AbilityScores = DraftScores;
	Card.bOverrideAbilityScores = true;
	if (!BadgeChar.IsEmpty())
	{
		Card.BadgeChar = BadgeChar;
	}

	if (UTCUIManagerSubsystem* Manager = UIManager.Get())
	{
		Manager->ConfirmCharacterCreation(Card);
	}
}

void STCCharacterCreationPanel::Skip()
{
	if (UTCUIManagerSubsystem* Manager = UIManager.Get())
	{
		Manager->SkipCharacterCreation();
	}
}

#undef LOCTEXT_NAMESPACE
