// Copyright TheChiBaCity. All Rights Reserved.
// 单位观察面板（右键敌人 / 自己）——结构改为"左数值与状态 / 右能力·装备·物资"（2026-12-06）。
//
// 与角色档案共用一套读数语言：生命/AC/阵营用数值格，状态用带语义色的列表；
// 骨架走 `MakeScreenFrame`，不再把标签和段落堆在一条竖线上的浮窗。

#include "TCUnitInspectPanel.h"
#include "TCItemCatalog.h"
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

#define LOCTEXT_NAMESPACE "TCUnitInspect"

void STCUnitInspectPanel::Construct(const FArguments& InArgs)
{
	TWeakObjectPtr<UTCUIManagerSubsystem> WeakMgr = InArgs._UIManager;
	UTCUIManagerSubsystem* Manager = WeakMgr.Get();
	if (!Manager)
	{
		return;
	}

	const FTCUnitInspectView View = Manager->GetUnitInspectView();

	// 数值格：生命 / 护甲 / 阵营
	TSharedRef<SHorizontalBox> Vitals = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
		[
			MakeStatTile(LOCTEXT("HpLabel", "生命").ToString(),
				FString::Printf(TEXT("%d"), FMath::RoundToInt(View.Health)),
				View.TempHealth > 0.f
					? FString::Printf(TEXT("/ %d  +%d 临时"), FMath::RoundToInt(View.MaxHealth), FMath::RoundToInt(View.TempHealth))
					: FString::Printf(TEXT("/ %d"), FMath::RoundToInt(View.MaxHealth)))
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(3.f, 0.f, 3.f, 0.f))
		[
			MakeStatTile(LOCTEXT("AcLabel", "护甲").ToString(), FString::FromInt(View.ArmorClass), FString())
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(6.f, 0.f, 0.f, 0.f))
		[
			MakeStatTile(LOCTEXT("FacLabel", "阵营").ToString(),
				View.bAlive ? View.FactionLabel : LOCTEXT("Down", "已倒下").ToString(),
				View.bHostile ? LOCTEXT("Hostile", "敌对").ToString() : FString())
		];

	// 左栏：状态列表
	TSharedRef<SVerticalBox> StatusRows = SNew(SVerticalBox);
	if (View.StatusLines.Num() == 0)
	{
		StatusRows->AddSlot().AutoHeight()
		[
			SNew(STextBlock)
			.Text(FText::FromString(LOCTEXT("NoStatus", "无状态效果").ToString()))
			.ColorAndOpacity(FSlateColor(Palette::TextDim))
			.Font(Font(10))
		];
	}
	for (const FString& Line : View.StatusLines)
	{
		StatusRows->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 3.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 8.f, 0.f))
			[
				SNew(SBox).WidthOverride(3.f).HeightOverride(12.f)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(Line == TEXT("无") ? Palette::Hairline : Palette::Warning)
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Line))
				.ColorAndOpacity(FSlateColor(Line == TEXT("无") ? Palette::TextDim : Palette::Warning))
				.Font(Font(11))
				.AutoWrapText(true)
			]
		];
	}

	TSharedRef<SWidget> LeftColumn = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 12.f))
		[
			Vitals
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 14.f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(View.Summary))
			.ColorAndOpacity(FSlateColor(Palette::TextDim))
			.Font(Font(10))
			.AutoWrapText(true)
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeColumn(LOCTEXT("StatusLabel", "状 态").ToString(),
				FString::Printf(TEXT("%d 项"), View.StatusLines.Num()),
				StatusRows)
		];

	// 右栏：能力 / 装备 / 物资
	auto MakeLines = [](const TArray<FString>& Lines, const FString& Empty, const FLinearColor& Color)
	{
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		if (Lines.Num() == 0)
		{
			Box->AddSlot().AutoHeight()
			[
				SNew(STextBlock)
				.Text(FText::FromString(Empty))
				.ColorAndOpacity(FSlateColor(Palette::TextDim))
				.Font(Font(10))
			];
			return Box;
		}
		for (const FString& Line : Lines)
		{
			Box->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 3.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(Line))
				.ColorAndOpacity(FSlateColor(Color))
				.Font(Font(10))
				.AutoWrapText(true)
			];
		}
		return Box;
	};

	TSharedRef<SWidget> RightScroll = SNew(SScrollBox)
		+ SScrollBox::Slot().Padding(FMargin(0.f, 0.f, 0.f, 16.f))
		[
			MakeColumn(LOCTEXT("AbilityLabel", "能 力").ToString(),
				FString::Printf(TEXT("%d 项"), View.AbilityLines.Num()),
				MakeLines(View.AbilityLines, LOCTEXT("NoAbility", "无可用能力").ToString(), Palette::TextBody))
		]
		+ SScrollBox::Slot().Padding(FMargin(0.f, 0.f, 0.f, 16.f))
		[
			MakeColumn(LOCTEXT("EquipLabel", "装 备").ToString(),
				FString::Printf(TEXT("%d 件"), View.EquipmentLines.Num()),
				MakeLines(View.EquipmentLines, LOCTEXT("NoEquip", "没有装备").ToString(), Palette::TextMuted))
		]
		+ SScrollBox::Slot()
		[
			MakeColumn(LOCTEXT("LootLabel", "物 资").ToString(),
				FString::Printf(TEXT("%d 项"), View.InventoryLines.Num()),
				MakeLines(View.InventoryLines, LOCTEXT("NoLoot", "身上没有可搜刮的东西").ToString(), Palette::TextMuted))
		];

	TSharedRef<SHorizontalBox> Body = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)
		[
			SNew(SBox).WidthOverride(380.f)
			[
				LeftColumn
			]
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Top).Padding(FMargin(26.f, 0.f, 0.f, 0.f))
		[
			SNew(SBox).HeightOverride(340.f)
			[
				RightScroll
			]
		];

	ChildSlot
	[
		MakeScreenFrame(
			LOCTEXT("Eyebrow", "单 位 观 察").ToString(),
			View.DisplayName,
			FString::Printf(TEXT("%s · %s"), *View.ClassName, *View.FactionLabel),
			MakeGhostButton(LOCTEXT("Close", "关闭  Esc").ToString(),
				[WeakMgr]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get())
					{
						M->CloseUnitInspect();
					}
					return FReply::Handled();
				},
				true, FMargin(12.f, 5.f)),
			Body,
			LOCTEXT("FooterHint", "敌我同源：属性读 ASC、装备读世界账本、状态读回合登记表").ToString(),
			SNew(SBox).WidthOverride(0.f),
			980.f)
	];
}

#undef LOCTEXT_NAMESPACE
