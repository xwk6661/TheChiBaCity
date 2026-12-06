// Copyright TheChiBaCity. All Rights Reserved.
// 背包与装备面板（[I]）——按"左装备 / 中物品表 / 右详情"三栏重排（2026-12-06 结构改版）。
//
// 与其它全屏面板共用 `MakeScreenFrame` 骨架：页眉 → 发丝线 → 三栏 → 发丝线 → 页脚。
// 物品列表从"图标 + 名称卡片堆"改为真正的表格（物品 / 类别 / 重量 / 数量 / 状态），
// 选中行用左侧金条标记；详情固定三段（身份行 → 属性摘要 → 描述）+ 底部动作按钮。

#include "TCInventoryPanel.h"
#include "TCItemCatalog.h"
#include "TCUIManagerSubsystem.h"
#include "TCUIStyle.h"

#include "Styling/AppStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

using namespace TCUIStyle;

#define LOCTEXT_NAMESPACE "TCInventory"

void STCInventoryPanel::Construct(const FArguments& InArgs)
{
	TWeakObjectPtr<UTCUIManagerSubsystem> WeakMgr = InArgs._UIManager;
	UTCUIManagerSubsystem* Manager = WeakMgr.Get();
	if (!Manager)
	{
		return;
	}

	const FTCInventoryPanelView View = Manager->BuildInventoryView();
	const int32 ActiveFilter = Manager->GetInventoryCategoryFilter();
	const FTCEntityId CharId = View.ActiveCharacterId;

	// ── 页眉右侧：队员切换 + 关闭 ──────────────────────────────
	TSharedRef<SHorizontalBox> HeaderRight = SNew(SHorizontalBox);
	for (const FTCEntityId& MemberId : View.PartyMembers)
	{
		const bool bCurrent = (MemberId == View.ActiveCharacterId);
		HeaderRight->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
		[
			MakeKeycap(GetEntityBadgeChar(MemberId), bCurrent)
		];
		HeaderRight->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 12.f, 0.f))
		[
			MakeGhostButton(FormatEntityDisplayName(MemberId),
				[WeakMgr, MemberId]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get())
					{
						M->SetInspectedCharacterId(MemberId);
					}
					return FReply::Handled();
				},
				true, FMargin(10.f, 4.f))
		];
	}
	HeaderRight->AddSlot().AutoWidth().VAlign(VAlign_Center)
	[
		MakeGhostButton(LOCTEXT("Close", "关闭  I / Esc").ToString(),
			[WeakMgr]() -> FReply
			{
				if (UTCUIManagerSubsystem* M = WeakMgr.Get())
				{
					M->CloseModal(ETCModalType::Inventory);
				}
				return FReply::Handled();
			},
			true, FMargin(12.f, 5.f))
	];

	// ── 左栏：装备槽 ────────────────────────────────────────
	auto MakeSlotTile = [&](ETCEquipSlot Slot, const FName& EquippedId)
	{
		const FString ItemName = EquippedId.IsNone()
			? LOCTEXT("EmptySlot", "— 空 —").ToString()
			: UTCItemCatalog::GetItemDisplayName(EquippedId);

		TSharedRef<SWidget> Row = SNew(SButton)
			.ButtonStyle(&GetRowButtonStyle())
			.ContentPadding(FMargin(10.f, 8.f))
			.IsEnabled(!EquippedId.IsNone())
			.OnClicked_Lambda([WeakMgr, CharId, Slot]() -> FReply
			{
				if (UTCUIManagerSubsystem* M = WeakMgr.Get())
				{
					M->OnUnequipSlotRequested.Broadcast(CharId, Slot);
				}
				return FReply::Handled();
			})
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(FormatEquipSlotName(Slot)))
					.ColorAndOpacity(FSlateColor(Palette::TextDim))
					.Font(Font(9, false, 100))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 3.f, 0.f, 0.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(ItemName))
						.ColorAndOpacity(FSlateColor(EquippedId.IsNone() ? Palette::TextDim : Palette::TextBody))
						.Font(Font(12, true, 10))
						.AutoWrapText(true)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(EquippedId.IsNone() ? TEXT("") : TEXT("卸下")))
						.ColorAndOpacity(FSlateColor(Palette::GoldBorder))
						.Font(Font(9, false, 40))
					]
				]
			];

		return SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(EquippedId.IsNone() ? Palette::HairlineSoft : Palette::Hairline)
			.Padding(FMargin(1.f))
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(Palette::PanelInset)
				[
					Row
				]
			];
	};

	TSharedRef<SVerticalBox> EquipColumn = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 14.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 12.f, 0.f))
			[
				SNew(SBox).WidthOverride(46.f).HeightOverride(46.f)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(Palette::Gold)
					.Padding(FMargin(1.f))
					[
						SNew(SBorder)
						.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
						.BorderBackgroundColor(Palette::Void)
						.HAlign(HAlign_Center).VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(FText::FromString(GetEntityBadgeChar(View.ActiveCharacterId)))
							.ColorAndOpacity(FSlateColor(Palette::GoldTitle))
							.Font(Font(20, true))
						]
					]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(View.CharacterName))
					.ColorAndOpacity(FSlateColor(Palette::TextBody))
					.Font(Font(15, true, 30))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 3.f, 0.f, 0.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("%s · AC %d · %.0f/%.0f"),
						*View.ClassName, View.ArmorClass, View.Health, View.MaxHealth)))
					.ColorAndOpacity(FSlateColor(Palette::TextDim))
					.Font(Font(10, false, 20))
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 14.f))
		[
			MakeColumn(LOCTEXT("Loadout", "装 备").ToString(), FString(),
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))
				[ MakeSlotTile(ETCEquipSlot::MainHand, View.EquippedMainHand) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))
				[ MakeSlotTile(ETCEquipSlot::OffHand, View.EquippedOffHand) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))
				[ MakeSlotTile(ETCEquipSlot::Armor, View.EquippedArmor) ]
				+ SVerticalBox::Slot().AutoHeight()
				[ MakeSlotTile(ETCEquipSlot::Accessory, View.EquippedAccessory) ])
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeColumn(LOCTEXT("Encumbrance", "负 重").ToString(),
				FString::Printf(TEXT("%.0f / %.0f 磅"), View.CurrentWeightLb, View.MaxWeightLb),
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					MakeHPBar(
						View.MaxWeightLb > 0.f ? View.CurrentWeightLb / View.MaxWeightLb : 0.f,
						View.CurrentWeightLb > View.MaxWeightLb * 0.75f ? Palette::Warning : Palette::Success,
						286.f, 6.f)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 6.f, 0.f, 0.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("金币 %d GP · 物品 %d 种"),
						View.GoldGP, View.TotalItemCount)))
					.ColorAndOpacity(FSlateColor(Palette::TextMuted))
					.Font(Font(10, false, 20))
				])
		];

	// ── 中栏：物品表 ────────────────────────────────────────
	TSharedRef<SVerticalBox> ItemRows = SNew(SVerticalBox);
	int32 Alternate = 0;
	for (const FTCInventoryEntryVM& Item : View.Items)
	{
		const bool bSelected = View.bHasSelectedItem && View.SelectedItem.ItemId == Item.ItemId;
		const bool bAlt = (Alternate++ % 2) == 1;
		const FName ItemId = Item.ItemId;

		ItemRows->AddSlot().AutoHeight()
		[
			MakeTableRow(
				{ Item.DisplayName, FormatItemCategoryName(Item.Category),
				  FString::Printf(TEXT("%.1f"), Item.WeightLb),
				  FString::Printf(TEXT("×%d"), Item.Count),
				  Item.bEquipped ? LOCTEXT("EquippedTag", "已装备").ToString() : FString() },
				{ Item.bEquipped ? Palette::GoldTitle : Palette::TextBody, Palette::TextDim,
				  Palette::TextMuted, Palette::TextMuted,
				  Item.bEquipped ? Palette::Gold : Palette::TextDim },
				{ 4.0f, 2.0f, 1.0f, 1.0f, 1.4f },
				bSelected, bAlt,
				[WeakMgr, ItemId]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get())
					{
						M->SetSelectedInventoryItem(ItemId);
					}
					return FReply::Handled();
				})
		];
	}

	if (View.Items.Num() == 0)
	{
		ItemRows->AddSlot().AutoHeight().Padding(FMargin(12.f, 10.f))
		[
			SNew(STextBlock)
			.Text(LOCTEXT("EmptyBag", "这个分类下没有物品"))
			.ColorAndOpacity(FSlateColor(Palette::TextDim))
			.Font(Font(10))
		];
	}

	TSharedRef<SWidget> ItemsTable = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeTableHeader(
				{ LOCTEXT("ColName", "物品").ToString(), LOCTEXT("ColCat", "类别").ToString(),
				  LOCTEXT("ColWeight", "重量").ToString(), LOCTEXT("ColCount", "数量").ToString(),
				  LOCTEXT("ColState", "状态").ToString() },
				{ 4.0f, 2.0f, 1.0f, 1.0f, 1.4f })
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBox).HeightOverride(372.f)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					ItemRows
				]
			]
		];

	// ── 右栏：详情 + 动作 ───────────────────────────────────
	TSharedRef<SVerticalBox> DetailBox = SNew(SVerticalBox);
	if (View.bHasSelectedItem)
	{
		const FTCInventoryEntryVM& Item = View.SelectedItem;
		const FName ItemId = Item.ItemId;

		DetailBox->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(FMargin(0.f, 0.f, 12.f, 0.f))
			[
				SNew(SBox).WidthOverride(44.f).HeightOverride(44.f)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(Palette::Gold)
					.Padding(FMargin(1.f))
					[
						SNew(SBorder)
						.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
						.BorderBackgroundColor(Palette::Void)
						.HAlign(HAlign_Center).VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(FText::FromString(Item.IconBadge.IsEmpty() ? TEXT("?") : Item.IconBadge))
							.ColorAndOpacity(FSlateColor(Palette::GoldTitle))
							.Font(Font(18, true))
						]
					]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Top)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(Item.DisplayName))
					.ColorAndOpacity(FSlateColor(Palette::TextBody))
					.Font(Font(15, true, 30))
					.AutoWrapText(true)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("%s · %.1f 磅 · %d GP · ×%d"),
						*FormatItemCategoryName(Item.Category), Item.WeightLb, Item.ValueGP, Item.Count)))
					.ColorAndOpacity(FSlateColor(Palette::TextDim))
					.Font(Font(10, false, 30))
					.AutoWrapText(true)
				]
			]
		];

		if (!Item.StatsSummary.IsEmpty())
		{
			DetailBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 12.f, 0.f, 0.f))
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
						SNew(STextBlock)
						.Text(FText::FromString(Item.StatsSummary))
						.ColorAndOpacity(FSlateColor(Palette::TextMuted))
						.Font(Font(11))
						.AutoWrapText(true)
					]
				]
			];
		}

		DetailBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 10.f, 0.f, 0.f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(Item.Description))
			.ColorAndOpacity(FSlateColor(Palette::TextDim))
			.Font(Font(10))
			.AutoWrapText(true)
		];

		TSharedRef<SHorizontalBox> Actions = SNew(SHorizontalBox);
		if (Item.EquipSlot != ETCEquipSlot::None)
		{
			const ETCEquipSlot Slot = Item.EquipSlot;
			Actions->AddSlot().AutoWidth().Padding(FMargin(0.f, 0.f, 8.f, 0.f))
			[
				Item.bEquipped
					? MakeGhostButton(LOCTEXT("Unequip", "卸下").ToString(),
						[WeakMgr, CharId, Slot]() -> FReply
						{
							if (UTCUIManagerSubsystem* M = WeakMgr.Get())
							{
								M->OnUnequipSlotRequested.Broadcast(CharId, Slot);
							}
							return FReply::Handled();
						}, true)
					: MakePrimaryButton(LOCTEXT("Equip", "装 备").ToString(),
						[WeakMgr, CharId, Slot, ItemId]() -> FReply
						{
							if (UTCUIManagerSubsystem* M = WeakMgr.Get())
							{
								M->OnEquipItemRequested.Broadcast(CharId, Slot, ItemId);
							}
							return FReply::Handled();
						}, true, FMargin(18.f, 7.f))
			];
		}
		if (Item.bConsumable)
		{
			Actions->AddSlot().AutoWidth().Padding(FMargin(0.f, 0.f, 8.f, 0.f))
			[
				MakeGhostButton(LOCTEXT("Use", "使用").ToString(),
					[WeakMgr, CharId, ItemId]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get())
						{
							M->OnUseItemRequested.Broadcast(CharId, ItemId);
						}
						return FReply::Handled();
					}, true)
			];
		}
		Actions->AddSlot().AutoWidth()
		[
			MakeGhostButton(LOCTEXT("Drop", "丢弃 1 个").ToString(),
				[WeakMgr, ItemId]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get())
					{
						M->OnDropItemRequested.Broadcast(ItemId, 1);
					}
					return FReply::Handled();
				}, true)
		];

		DetailBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 14.f, 0.f, 0.f))
		[
			Actions
		];
	}
	else
	{
		DetailBox->AddSlot().AutoHeight().Padding(FMargin(2.f, 6.f))
		[
			SNew(STextBlock)
			.Text(LOCTEXT("PickItem", "在左侧列表里选一件物品，这里显示属性与可执行动作。"))
			.ColorAndOpacity(FSlateColor(Palette::TextDim))
			.Font(Font(10))
			.AutoWrapText(true)
		];
	}

	// ── 分类筛选（页脚右侧） ────────────────────────────────
	TSharedRef<SHorizontalBox> FilterRow = SNew(SHorizontalBox);
	const TCHAR* FilterLabels[6] = { TEXT("全部"), TEXT("武器"), TEXT("防具"), TEXT("消耗"), TEXT("任务"), TEXT("工具") };
	for (int32 Index = 0; Index < 6; ++Index)
	{
		const int32 FilterIndex = Index;
		auto OnClick = [WeakMgr, FilterIndex]() -> FReply
		{
			if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->SetInventoryCategoryFilter(FilterIndex);
			return FReply::Handled();
		};

		FilterRow->AddSlot().AutoWidth().Padding(FMargin(0.f, 0.f, 6.f, 0.f))
		[
			ActiveFilter == Index
				? MakeButton(FString(FilterLabels[Index]), Palette::GoldBadge, Palette::GoldTitle, OnClick, true, FMargin(10.f, 4.f))
				: MakeGhostButton(FString(FilterLabels[Index]), OnClick, true, FMargin(10.f, 4.f))
		];
	}

	// ── 组装 ─────────────────────────────────────────────────
	TSharedRef<SHorizontalBox> Body = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)
		[
			SNew(SBox).WidthOverride(320.f)
			[
				EquipColumn
			]
		]
		+ SHorizontalBox::Slot().FillWidth(1.3f).VAlign(VAlign_Top).Padding(FMargin(24.f, 0.f, 0.f, 0.f))
		[
			MakeColumn(LOCTEXT("ItemsLabel", "物 品").ToString(),
				FString::Printf(TEXT("%d 项"), View.Items.Num()),
				ItemsTable)
		]
		+ SHorizontalBox::Slot().FillWidth(0.8f).VAlign(VAlign_Top).Padding(FMargin(24.f, 0.f, 0.f, 0.f))
		[
			MakeColumn(LOCTEXT("DetailLabel", "详 情").ToString(),
				View.bHasSelectedItem ? FormatItemCategoryName(View.SelectedItem.Category) : FString(),
				DetailBox)
		];

	ChildSlot
	[
		MakeScreenFrame(
			LOCTEXT("Eyebrow", "背 包 与 装 备").ToString(),
			View.CharacterName,
			FString::Printf(TEXT("%s · 负重 %.0f/%.0f 磅 · %d GP"),
				*View.ClassName, View.CurrentWeightLb, View.MaxWeightLb, View.GoldGP),
			HeaderRight,
			Body,
			LOCTEXT("FooterHint", "左键选中 · 右键装备/使用 · I 或 Esc 关闭").ToString(),
			FilterRow,
			1320.f)
	];
}

#undef LOCTEXT_NAMESPACE
