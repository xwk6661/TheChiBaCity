// Copyright TheChiBaCity. All Rights Reserved.

#include "TCUnitInspectPanel.h"
#include "TCUIManagerSubsystem.h"
#include "TCUIStyle.h"
#include "TCItemCatalog.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	TSharedRef<SWidget> MakeSectionTitle(const FString& Title, const FString& Hint = FString())
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		Row->AddSlot()
			.AutoWidth()
			[
				SNew(STextBlock)
				.Text(FText::FromString(Title.ToUpper()))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
				.ColorAndOpacity(TCUIStyle::Palette::GoldTitle)
			];
		if (!Hint.IsEmpty())
		{
			Row->AddSlot()
				.FillWidth(1.f)
				.Padding(FMargin(8.f, 0.f, 0.f, 0.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(Hint))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
					.ColorAndOpacity(TCUIStyle::Palette::TextDim)
				];
		}
		return Row;
	}

	TSharedRef<SWidget> MakeBodyLine(const FString& Text, const FLinearColor& Color)
	{
		return SNew(STextBlock)
			.Text(FText::FromString(Text))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 11))
			.ColorAndOpacity(Color)
			.AutoWrapText(true);
	}
}

void STCUnitInspectPanel::Construct(const FArguments& InArgs)
{
	TWeakObjectPtr<UTCUIManagerSubsystem> WeakMgr = InArgs._UIManager;
	UTCUIManagerSubsystem* Manager = WeakMgr.Get();
	if (!Manager)
	{
		return;
	}

	const FTCUnitInspectView View = Manager->GetUnitInspectView();
	const FString Badge = UTCItemCatalog::GetCharacterBadgeChar(View.EntityId);

	TSharedRef<SHorizontalBox> TopRight = SNew(SHorizontalBox);
	TopRight->AddSlot()
		.AutoWidth()
		[
			TCUIStyle::MakeButton(TEXT("关闭 [Esc]"), TCUIStyle::Palette::PanelCard, TCUIStyle::Palette::TextMuted,
				[WeakMgr]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get())
					{
						M->CloseUnitInspect();
					}
					return FReply::Handled();
				},
				true, FMargin(10.f, 4.f))
		];

	// 生命 / AC / 阵营
	TSharedRef<SHorizontalBox> Vitals = SNew(SHorizontalBox);
	Vitals->AddSlot()
		.AutoWidth()
		.Padding(FMargin(0.f, 0.f, 12.f, 0.f))
		[
			TCUIStyle::MakeHPBar(View.Health, FMath::Max(1.f, View.MaxHealth),
				View.bHostile ? TCUIStyle::Palette::Danger : TCUIStyle::Palette::Success, 220.f, 9.f)
		];
	Vitals->AddSlot()
		.AutoWidth()
		.Padding(FMargin(0.f, 0.f, 8.f, 0.f))
		[
			TCUIStyle::MakePill(FString::Printf(TEXT("%d / %d HP"),
				FMath::RoundToInt(View.Health), FMath::RoundToInt(View.MaxHealth)),
				TCUIStyle::Palette::PanelCard, TCUIStyle::Palette::TextBody)
		];
	if (View.TempHealth > 0.f)
	{
		Vitals->AddSlot()
			.AutoWidth()
			.Padding(FMargin(0.f, 0.f, 8.f, 0.f))
			[
				TCUIStyle::MakePill(FString::Printf(TEXT("+%d 临时"), FMath::RoundToInt(View.TempHealth)),
					TCUIStyle::Palette::PanelCard, TCUIStyle::Palette::BonusTeal)
			];
	}
	Vitals->AddSlot()
		.AutoWidth()
		.Padding(FMargin(0.f, 0.f, 8.f, 0.f))
		[
			TCUIStyle::MakePill(FString::Printf(TEXT("AC %d"), View.ArmorClass),
				TCUIStyle::Palette::PanelCard, TCUIStyle::Palette::TextBody)
		];
	Vitals->AddSlot()
		.AutoWidth()
		[
			TCUIStyle::MakePill(View.bAlive ? View.FactionLabel : TEXT("已倒下"),
				View.bHostile ? TCUIStyle::Palette::Danger : TCUIStyle::Palette::GoldBadge,
				View.bHostile ? FLinearColor::White : TCUIStyle::Palette::GoldTitle)
		];

	// 六维
	TSharedRef<SHorizontalBox> AbilityRow = SNew(SHorizontalBox);
	for (int32 Index = 0; Index < View.AbilityLines.Num(); ++Index)
	{
		AbilityRow->AddSlot()
			.AutoWidth()
			.Padding(FMargin(0.f, 0.f, 6.f, 0.f))
			[
				TCUIStyle::MakePill(View.AbilityLines[Index], TCUIStyle::Palette::PanelInset, TCUIStyle::Palette::TextBody)
			];
	}

	TSharedRef<SVerticalBox> StatusList = SNew(SVerticalBox);
	for (const FString& Line : View.StatusLines)
	{
		StatusList->AddSlot()
			.AutoHeight()
			.Padding(FMargin(0.f, 0.f, 0.f, 3.f))
			[
				MakeBodyLine(FString::Printf(TEXT("· %s"), *Line),
					Line == TEXT("无") ? TCUIStyle::Palette::TextDim : TCUIStyle::Palette::Warning)
			];
	}

	TSharedRef<SVerticalBox> EquipmentList = SNew(SVerticalBox);
	for (const FString& Line : View.EquipmentLines)
	{
		EquipmentList->AddSlot()
			.AutoHeight()
			.Padding(FMargin(0.f, 0.f, 0.f, 3.f))
			[
				MakeBodyLine(FString::Printf(TEXT("· %s"), *Line), TCUIStyle::Palette::TextBody)
			];
	}

	TSharedRef<SVerticalBox> InventoryList = SNew(SVerticalBox);
	for (const FString& Line : View.InventoryLines)
	{
		InventoryList->AddSlot()
			.AutoHeight()
			.Padding(FMargin(0.f, 0.f, 0.f, 3.f))
			[
				MakeBodyLine(FString::Printf(TEXT("· %s"), *Line), TCUIStyle::Palette::TextMuted)
			];
	}

	ChildSlot
	[
		SNew(SBox)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		.WidthOverride(760.f)
		[
			TCUIStyle::MakePanel(
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					TCUIStyle::MakeHeaderBar(Badge, View.DisplayName,
						FString::Printf(TEXT("%s · %s"), *View.ClassName, *View.FactionLabel), TopRight)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(FMargin(14.f, 12.f, 14.f, 4.f))
				[
					Vitals
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(FMargin(14.f, 4.f, 14.f, 10.f))
				[
					MakeBodyLine(View.Summary, TCUIStyle::Palette::TextDim)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(FMargin(14.f, 0.f, 14.f, 6.f))
				[
					AbilityRow
				]
				+ SVerticalBox::Slot()
				.FillHeight(1.f)
				.Padding(FMargin(14.f, 4.f, 14.f, 14.f))
				[
					SNew(SScrollBox)
					+ SScrollBox::Slot()
					.Padding(FMargin(0.f, 0.f, 0.f, 10.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[MakeSectionTitle(TEXT("状态效果"))]
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 6.f, 0.f, 0.f))[StatusList]
					]
					+ SScrollBox::Slot()
					.Padding(FMargin(0.f, 0.f, 0.f, 10.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[MakeSectionTitle(TEXT("装备"))]
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 6.f, 0.f, 0.f))[EquipmentList]
					]
					+ SScrollBox::Slot()
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[MakeSectionTitle(TEXT("物资"))]
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 6.f, 0.f, 0.f))[InventoryList]
					]
				],
				TCUIStyle::Palette::GoldBorder)
		]
	];
}
