// Copyright TheChiBaCity. All Rights Reserved.

#include "TCCharacterCreationPanel.h"

#include "TCItemCatalog.h"
#include "TCUIManagerSubsystem.h"
#include "TCUIStyle.h"

#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Styling/CoreStyle.h"

using namespace TCUIStyle;

#define LOCTEXT_NAMESPACE "TCCharacterCreation"

namespace
{
	FText ScoresLine(const FTCAbilityScores& S)
	{
		return FText::FromString(FString::Printf(TEXT("力 %d · 敏 %d · 体 %d · 智 %d · 感 %d · 魅 %d"),
			S.Strength, S.Dexterity, S.Constitution, S.Intelligence, S.Wisdom, S.Charisma));
	}
}

void STCCharacterCreationPanel::Construct(const FArguments& InArgs)
{
	UIManager = InArgs._UIManager;

	const TArray<FTCClassCard>& Classes = UTCItemCatalog::GetAllClasses();

	TSharedRef<SHorizontalBox> Cards = SNew(SHorizontalBox);
	for (int32 Index = 0; Index < Classes.Num() && Index < 3; ++Index)
	{
		Cards->AddSlot().FillWidth(1.f).Padding(FMargin(6.f, 0.f))
		[
			MakeClassCard(Index)
		];
	}

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(Palette::Scrim)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(1000.f)
			[
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(Palette::PanelDeep)
				.Padding(FMargin(20.f))
				[
					SNew(SVerticalBox)

					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("Title", "创建你的调查员"))
						.ColorAndOpacity(FSlateColor(Palette::GoldTitle))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 22))
					]

					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.f, 6.f, 0.f, 16.f))
					[
						SNew(STextBlock)
						.Text(LOCTEXT("Subtitle", "选择职业决定初始装备、熟练与可用动作；六维由职业模板给定"))
						.ColorAndOpacity(FSlateColor(Palette::TextMuted))
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 11))
					]

					+ SVerticalBox::Slot().AutoHeight()
					[
						Cards
					]

					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 18.f, 0.f, 0.f))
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
					]

					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(FMargin(0.f, 18.f, 0.f, 0.f))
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
					]
				]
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
		.ButtonColorAndOpacity(bSelected ? Palette::PanelCardSelected : Palette::PanelCard)
		.ContentPadding(FMargin(10.f, 12.f))
		.OnClicked_Lambda([this, ClassIndex]()
		{
			SelectedIndex = ClassIndex;
			// 只刷新 HUD 重建面板来体现选中态（再次 OpenModal 会被"已在栈内"短路）
			if (UTCUIManagerSubsystem* Manager = UIManager.Get())
			{
				Manager->NotifyHUDStateChanged();
			}
			return FReply::Handled();
		})
		[
			SNew(SVerticalBox)

			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(STextBlock)
				.Text(FText::FromString(FString::Printf(TEXT("%s %s"), *Card.BadgeChar, *Card.DisplayName)))
				.ColorAndOpacity(FSlateColor(bSelected ? Palette::GoldTitle : Palette::TextBody))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 16))
			]

			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 6.f, 0.f, 0.f))
			[
				SNew(STextBlock)
				.Text(ScoresLine(Card.AbilityScores))
				.ColorAndOpacity(FSlateColor(Palette::TextMuted))
				.AutoWrapText(true)
			]

			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 6.f, 0.f, 0.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(FString::Printf(TEXT("主手：%s · 动作 %d 项"), *WeaponText, Card.AbilityIds.Num())))
				.ColorAndOpacity(FSlateColor(Palette::TextDim))
			]

			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 8.f, 0.f, 0.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(Card.Summary))
				.ColorAndOpacity(FSlateColor(Palette::TextMuted))
				.AutoWrapText(true)
			]
		];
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
	const FTCCharacterCard Card = UTCItemCatalog::MakePlayerCardFromClass(Class, PlayerName);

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
