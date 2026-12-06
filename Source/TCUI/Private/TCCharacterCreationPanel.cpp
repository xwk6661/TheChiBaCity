// Copyright TheChiBaCity. All Rights Reserved.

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

	FString ScoresLine(const FTCAbilityScores& S)
	{
		return FString::Printf(TEXT("力 %d · 敏 %d · 体 %d · 智 %d · 感 %d · 魅 %d"),
			S.Strength, S.Dexterity, S.Constitution, S.Intelligence, S.Wisdom, S.Charisma);
	}

	FString CostBadgeOf(const FTCCombatActionDef& Def)
	{
		if (Def.CostType == ETCActionCostType::BonusAction)
		{
			return TEXT("附赠");
		}
		return Def.SpellLevel > 0 ? TEXT("1 环") : TEXT("主行动");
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
			.WidthOverride(1240.f)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(Palette::PanelDeep)
				.Padding(FMargin(22.f, 18.f))
				[
					RootBox.ToSharedRef()
				]
			]
		]
	];

	// 首个职业作为默认选中：模板与草稿要同步初始化，否则"剩余 4 点"会算错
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

void STCCharacterCreationPanel::Rebuild()
{
	if (!RootBox.IsValid())
	{
		return;
	}

	RootBox->ClearChildren();

	RootBox->AddSlot().AutoHeight().HAlign(HAlign_Center)
	[
		SNew(STextBlock)
		.Text(LOCTEXT("Title", "创建你的调查员"))
		.ColorAndOpacity(FSlateColor(Palette::GoldTitle))
		.Font(FCoreStyle::GetDefaultFontStyle("Bold", 22))
	];

	RootBox->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.f, 6.f, 0.f, 16.f))
	[
		SNew(STextBlock)
		.Text(LOCTEXT("Subtitle", "职业决定初始装备、熟练与可用动作；六维可在模板上再分配 4 点"))
		.ColorAndOpacity(FSlateColor(Palette::TextMuted))
		.Font(FCoreStyle::GetDefaultFontStyle("Regular", 11))
	];

	// 职业卡整表铺开（条数来自数据；不再固定 3 张）
	const TArray<FTCClassCard>& Classes = UTCItemCatalog::GetAllClasses();
	TSharedRef<SHorizontalBox> Cards = SNew(SHorizontalBox);
	for (int32 Index = 0; Index < Classes.Num() && Index < 5; ++Index)
	{
		Cards->AddSlot().FillWidth(1.f).Padding(FMargin(5.f, 0.f))
		[
			MakeClassCard(Index)
		];
	}
	RootBox->AddSlot().AutoHeight()
	[
		Cards
	];

	RootBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 16.f, 0.f, 14.f))
	[
		MakeDivider(FLinearColor(0.30f, 0.34f, 0.44f, 0.55f))
	];

	// 左：六维加点　右：动作快捷栏预览（换职业立刻能看到技能栏变化）
	RootBox->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)

		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Top)
		[
			SNew(SBox).WidthOverride(620.f)
			[
				MakeScoreBlock()
			]
		]

		+ SHorizontalBox::Slot()
		.FillWidth(1.f)
		.VAlign(VAlign_Top)
		.Padding(FMargin(22.f, 0.f, 0.f, 0.f))
		[
			MakeHotbarPreview()
		]
	];

	// 姓名 + 徽标字
	RootBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 16.f, 0.f, 0.f))
	[
		SNew(SHorizontalBox)

		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 8.f, 0.f))
		[
			SNew(STextBlock)
			.Text(LOCTEXT("NameLabel", "姓名"))
			.ColorAndOpacity(FSlateColor(Palette::TextMuted))
		]

		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(SEditableTextBox)
			.Text(FText::FromString(PlayerName))
			.OnTextChanged_Lambda([this](const FText& NewText)
			{
				PlayerName = NewText.ToString();
			})
		]

		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(18.f, 0.f, 8.f, 0.f))
		[
			SNew(STextBlock)
			.Text(LOCTEXT("BadgeLabel", "名牌字"))
			.ColorAndOpacity(FSlateColor(Palette::TextMuted))
		]

		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(64.f)
			[
				SNew(SEditableTextBox)
				.Text(FText::FromString(BadgeChar))
				.OnTextChanged_Lambda([this](const FText& NewText)
				{
					BadgeChar = NewText.ToString().Left(1);
				})
			]
		]
	];

	// 底部按钮
	RootBox->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(FMargin(0.f, 18.f, 0.f, 0.f))
	[
		SNew(SHorizontalBox)

		+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0.f, 0.f, 10.f, 0.f))
		[
			SNew(SButton)
			.ContentPadding(FMargin(14.f, 8.f))
			.OnClicked_Lambda([this]() { Skip(); return FReply::Handled(); })
			[
				SNew(STextBlock)
				.Text(LOCTEXT("Skip", "沿用默认（调查员）"))
				.ColorAndOpacity(FSlateColor(Palette::TextDim))
			]
		]

		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SButton)
			.ButtonColorAndOpacity(Palette::GoldBadge)
			.ContentPadding(FMargin(22.f, 9.f))
			.OnClicked_Lambda([this]() { Confirm(); return FReply::Handled(); })
			[
				SNew(STextBlock)
				.Text(LOCTEXT("Confirm", "开始冒险"))
				.ColorAndOpacity(FSlateColor(Palette::TextBody))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 13))
			]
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

	FString WeaponText = TEXT("徒手");
	for (const FTCSlotItemEntry& Entry : Card.Equipment)
	{
		if (Entry.Slot == ETCEquipSlot::MainHand && !Entry.ItemId.IsNone())
		{
			WeaponText = UTCItemCatalog::GetItemDisplayName(Entry.ItemId);
			break;
		}
	}

	return SNew(SButton)
		.ButtonStyle(&GetRowButtonStyle())
		.ContentPadding(FMargin(0.f, 12.f))
		.OnClicked_Lambda([this, ClassIndex]()
		{
			SelectClass(ClassIndex);
			return FReply::Handled();
		})
		[
			SNew(SVerticalBox)

			// 选中态用左侧金条表达，不再只靠底色（深底上底色差别不明显）
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)

				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBox).WidthOverride(3.f).HeightOverride(26.f)
					[
						SNew(SBorder)
						.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
						.BorderBackgroundColor(bSelected ? Palette::GoldTitle : FLinearColor(0.f, 0.f, 0.f, 0.f))
					]
				]

				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(10.f, 0.f, 0.f, 0.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("%s %s"), *Card.BadgeChar, *Card.DisplayName)))
					.ColorAndOpacity(FSlateColor(bSelected ? Palette::GoldTitle : Palette::TextBody))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 15))
				]
			]

			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(24.f, 6.f, 12.f, 0.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(ScoresLine(Card.AbilityScores)))
				.ColorAndOpacity(FSlateColor(Palette::TextMuted))
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
				.AutoWrapText(true)
			]

			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(24.f, 4.f, 12.f, 0.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(FString::Printf(TEXT("主手：%s · 动作 %d 项 · d%u 生命骰"),
					*WeaponText, Card.AbilityIds.Num(), static_cast<uint32>(FMath::Max(4, Card.HitDieSides)))))
				.ColorAndOpacity(FSlateColor(Palette::TextDim))
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
			]

			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(24.f, 8.f, 12.f, 0.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(Card.Summary))
				.ColorAndOpacity(FSlateColor(Palette::TextMuted))
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
				.AutoWrapText(true)
			]
		];
}

TSharedRef<SWidget> STCCharacterCreationPanel::MakeScoreBlock()
{
	TSharedRef<SVerticalBox> Column = SNew(SVerticalBox);

	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("ScoresTitle", "六维"))
			.ColorAndOpacity(FSlateColor(Palette::TextMuted))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			MakePill(FString::Printf(TEXT("剩余加点 %d / %d"), RemainingPoints(), FreePointBudget),
				RemainingPoints() > 0 ? FLinearColor(0.30f, 0.22f, 0.08f, 0.95f) : FLinearColor(0.10f, 0.14f, 0.20f, 0.95f),
				RemainingPoints() > 0 ? Palette::GoldTitle : Palette::TextDim)
		]
	];

	for (int32 AttributeIndex = 0; AttributeIndex < 6; ++AttributeIndex)
	{
		const int32 Value = ScoreValue(DraftScores, AttributeIndex);
		const int32 TemplateValue = ScoreValue(TemplateScores, AttributeIndex);
		const int32 Delta = Value - TemplateValue;
		const bool bCanDecrease = (Value > 8);
		const bool bCanIncrease = (Value < 18) && (RemainingPoints() > 0);

		Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 2.f))
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(4.f, 0.f, 12.f, 0.f))
			[
				SNew(SBox).WidthOverride(48.f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString(ScoreFullNames[AttributeIndex])))
					.ColorAndOpacity(FSlateColor(Palette::TextMuted))
				]
			]

			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
			[
				MakeButton(TEXT("−"), FLinearColor(0.10f, 0.11f, 0.16f, 0.95f), Palette::TextBody,
					[this, AttributeIndex]() -> FReply { AdjustScore(AttributeIndex, -1); return FReply::Handled(); },
					bCanDecrease, FMargin(9.f, 2.f))
			]

			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
			[
				SNew(SBox).WidthOverride(46.f).HAlign(HAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("%d (%s)"), Value, *ModifierText(Value))))
					.ColorAndOpacity(FSlateColor(Delta != 0 ? Palette::GoldTitle : Palette::TextBody))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
				]
			]

			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 10.f, 0.f))
			[
				MakeButton(TEXT("＋"), FLinearColor(0.10f, 0.11f, 0.16f, 0.95f), Palette::TextBody,
					[this, AttributeIndex]() -> FReply { AdjustScore(AttributeIndex, 1); return FReply::Handled(); },
					bCanIncrease, FMargin(9.f, 2.f))
			]

			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Delta == 0
					? FString::Printf(TEXT("模板 %d"), TemplateValue)
					: FString::Printf(TEXT("模板 %d · %+d"), TemplateValue, Delta)))
				.ColorAndOpacity(FSlateColor(Palette::TextDim))
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
			]
		];
	}

	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 8.f, 0.f, 0.f))
	[
		SNew(STextBlock)
		.Text(LOCTEXT("ScoreHint", "加点只作用在本局角色卡上（与 CSV / 资产同一条数据通道），单属性范围 8–18。"))
		.ColorAndOpacity(FSlateColor(Palette::TextDim))
		.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
		.AutoWrapText(true)
	];

	return Column;
}

TSharedRef<SWidget> STCCharacterCreationPanel::MakeHotbarPreview()
{
	TSharedRef<SVerticalBox> Column = SNew(SVerticalBox);

	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))
	[
		SNew(STextBlock)
		.Text(LOCTEXT("HotbarTitle", "动作快捷栏预览"))
		.ColorAndOpacity(FSlateColor(Palette::TextMuted))
		.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
	];

	const TArray<FTCClassCard>& Classes = UTCItemCatalog::GetAllClasses();
	if (!Classes.IsValidIndex(SelectedIndex))
	{
		return Column;
	}

	const FTCClassCard& Card = Classes[SelectedIndex];

	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))
	[
		SNew(STextBlock)
		.Text(FText::FromString(FString::Printf(TEXT("热键 1–0 依次对应下列 %d 项（超过 10 项请在角色表 [K] 查看）"),
			FMath::Min(10, Card.AbilityIds.Num()))))
		.ColorAndOpacity(FSlateColor(Palette::TextDim))
		.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
		.AutoWrapText(true)
	];

	// 每行 5 个槽位
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	int32 InRow = 0;
	for (int32 SlotIdx = 0; SlotIdx < Card.AbilityIds.Num(); ++SlotIdx)
	{
		if (InRow == 0)
		{
			Row = SNew(SHorizontalBox);
		}

		const FName AbilityId = Card.AbilityIds[SlotIdx];
		const FTCCombatActionDef* Def = UTCCombatActionCatalog::FindActionDef(AbilityId);
		const FString SlotLabel = (SlotIdx < 9) ? FString::FromInt(SlotIdx + 1) : TEXT("0");
		const bool bDefined = (Def != nullptr);

		Row->AddSlot().AutoWidth().Padding(FMargin(0.f, 0.f, 5.f, 5.f))
		[
			SNew(SBox).WidthOverride(138.f)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(bDefined
					? (Def->SpellLevel > 0 ? FLinearColor(0.14f, 0.12f, 0.24f, 0.96f) : Palette::PanelCard)
					: FLinearColor(0.22f, 0.08f, 0.08f, 0.95f))
				.Padding(FMargin(7.f, 5.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString::Printf(TEXT("[%s] %s"), *SlotLabel,
							bDefined ? *Def->DisplayName.ToString() : *AbilityId.ToString())))
						.ColorAndOpacity(FSlateColor(bDefined ? Palette::TextBody : Palette::Danger))
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
						.AutoWrapText(true)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 2.f, 0.f, 0.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(bDefined
							? FString::Printf(TEXT("%s · %s"), *CostBadgeOf(*Def), *Def->DamageOrEffectText)
							: TEXT("未在动作表定义")))
						.ColorAndOpacity(FSlateColor(Palette::TextDim))
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
						.AutoWrapText(true)
					]
				]
			]
		];

		++InRow;
		if (InRow >= 4 || SlotIdx == Card.AbilityIds.Num() - 1)
		{
			Column->AddSlot().AutoHeight()
			[
				Row
			];
			InRow = 0;
		}
	}

	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 6.f, 0.f, 0.f))
	[
		SNew(STextBlock)
		.Text(LOCTEXT("HotbarHint", "槽位顺序即职业卡 AbilityIds 的顺序；改表即改栏，无需改代码。"))
		.ColorAndOpacity(FSlateColor(Palette::TextDim))
		.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
		.AutoWrapText(true)
	];

	return Column;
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

	// 换职业要连"动作快捷栏预览"一起换：走下一帧重建，避免在按钮回调里删自己
	RequestRebuild();
}

int32 STCCharacterCreationPanel::RemainingPoints() const
{
	int32 Used = 0;
	for (int32 AttributeIndex = 0; AttributeIndex < 6; ++AttributeIndex)
	{
		Used += ScoreValue(DraftScores, AttributeIndex) - ScoreValue(TemplateScores, AttributeIndex);
	}
	// 下调模板属性可以"退回"点数，但不能退成负预算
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
