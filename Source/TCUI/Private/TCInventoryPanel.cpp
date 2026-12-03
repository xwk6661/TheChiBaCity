// Copyright TheChiBaCity. All Rights Reserved.

#include "TCInventoryPanel.h"
#include "TCUIManagerSubsystem.h"
#include "TCUIStyle.h"
#include "TCItemCatalog.h"
#include "Styling/AppStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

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

	// 顶部：角色切换 + 关闭按钮
	TSharedRef<SHorizontalBox> TopRight = SNew(SHorizontalBox);
	for (const FTCEntityId& MemberId : View.PartyMembers)
	{
		const bool bCurrent = (MemberId == View.ActiveCharacterId);
		TopRight->AddSlot()
			.AutoWidth()
			.Padding(FMargin(0.f, 0.f, 6.f, 0.f))
			[
				TCUIStyle::MakeButton(
					TCUIStyle::FormatEntityDisplayName(MemberId),
					bCurrent ? TCUIStyle::Palette::GoldBadge : TCUIStyle::Palette::PanelCard,
					bCurrent ? TCUIStyle::Palette::GoldTitle : TCUIStyle::Palette::TextMuted,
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
	TopRight->AddSlot()
		.AutoWidth()
		.Padding(FMargin(8.f, 0.f, 0.f, 0.f))
		[
			TCUIStyle::MakeButton(TEXT("关闭 [I / Esc]"), TCUIStyle::Palette::PanelCard, TCUIStyle::Palette::TextMuted,
				[WeakMgr]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get())
					{
						M->CloseModal(ETCModalType::Inventory);
					}
					return FReply::Handled();
				},
				true, FMargin(10.f, 4.f))
		];

	// 左列：角色概要 + 4 格装备槽位
	TSharedRef<SVerticalBox> LeftColumn = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(TCUIStyle::Palette::PanelInset)
			.Padding(FMargin(10.f, 8.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("%s · %s"), *View.CharacterName, *View.ClassName)))
					.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::GoldTitle))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 6.f, 0.f, 4.f))
				[
					TCUIStyle::MakeHPBar(View.Health, View.MaxHealth, TCUIStyle::Palette::Success, 236.f, 6.f)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("生命 %.0f/%.0f · 护甲 AC %d"), View.Health, View.MaxHealth, View.ArmorClass)))
					.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::TextBody))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 3.f, 0.f, 0.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("主武：%s"), *View.WeaponSummary)))
					.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::TextMuted))
				]
			]
		];

	auto AddEquipSlot = [&LeftColumn, WeakMgr, &View](ETCEquipSlot Slot, FName EquippedId)
	{
		const FTCItemDef* Def = UTCItemCatalog::FindItem(EquippedId);
		const FString SlotLabel = TCUIStyle::FormatEquipSlotName(Slot);
		const FString ItemLabel = Def ? Def->DisplayName : TEXT("（空槽位）");
		const bool bHasItem = (Def != nullptr);

		LeftColumn->AddSlot()
			.AutoHeight()
			.Padding(FMargin(0.f, 0.f, 0.f, 6.f))
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(bHasItem ? TCUIStyle::Palette::GoldBorder : TCUIStyle::Palette::MutedBorder)
				.Padding(FMargin(1.f))
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(TCUIStyle::Palette::PanelCard)
					.Padding(FMargin(8.f, 6.f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(STextBlock)
								.Text(FText::FromString(SlotLabel))
								.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::TextDim))
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 2.f, 0.f, 0.f))
							[
								SNew(STextBlock)
								.Text(FText::FromString(ItemLabel))
								.ColorAndOpacity(FSlateColor(bHasItem ? TCUIStyle::Palette::GoldTitle : TCUIStyle::Palette::TextDim))
							]
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							bHasItem
								? TCUIStyle::MakeButton(TEXT("卸下"), TCUIStyle::Palette::PanelInset, TCUIStyle::Palette::TextMuted,
									[WeakMgr, CharId = View.ActiveCharacterId, Slot]() -> FReply
									{
										if (UTCUIManagerSubsystem* M = WeakMgr.Get())
										{
											M->OnUnequipSlotRequested.Broadcast(CharId, Slot);
										}
										return FReply::Handled();
									},
									true, FMargin(8.f, 3.f))
								: SNew(SSpacer)
						]
					]
				]
			];
	};

	AddEquipSlot(ETCEquipSlot::MainHand, View.EquippedMainHand);
	AddEquipSlot(ETCEquipSlot::OffHand, View.EquippedOffHand);
	AddEquipSlot(ETCEquipSlot::Armor, View.EquippedArmor);
	AddEquipSlot(ETCEquipSlot::Accessory, View.EquippedAccessory);

	LeftColumn->AddSlot().AutoHeight().Padding(FMargin(0.f, 8.f, 0.f, 0.f))
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0.f, 0.f, 8.f, 0.f))
		[
			TCUIStyle::MakePill(FString::Printf(TEXT("金币 %d GP"), View.GoldGP),
				FLinearColor(0.28f, 0.20f, 0.06f, 0.95f), TCUIStyle::Palette::GoldTitle)
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			TCUIStyle::MakePill(FString::Printf(TEXT("负重 %.1f/%.0f lb"), View.CurrentWeightLb, View.MaxWeightLb),
				TCUIStyle::Palette::PanelCard, TCUIStyle::Palette::TextMuted)
		]
	];

	// 中列：分类过滤 + 背包物品列表
	TSharedRef<SHorizontalBox> FilterBar = SNew(SHorizontalBox);
	const TCHAR* FilterNames[4] = { TEXT("全部"), TEXT("武器与防具"), TEXT("消耗品"), TEXT("任务与工具") };
	for (int32 FIdx = 0; FIdx < 4; ++FIdx)
	{
		const bool bSel = (ActiveFilter == FIdx);
		FilterBar->AddSlot()
			.AutoWidth()
			.Padding(FMargin(0.f, 0.f, 6.f, 0.f))
			[
				TCUIStyle::MakeButton(FilterNames[FIdx],
					bSel ? TCUIStyle::Palette::GoldBadge : TCUIStyle::Palette::PanelCard,
					bSel ? TCUIStyle::Palette::GoldTitle : TCUIStyle::Palette::TextMuted,
					[WeakMgr, FIdx]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get())
						{
							M->SetInventoryCategoryFilter(FIdx);
						}
						return FReply::Handled();
					},
					true, FMargin(10.f, 4.f))
			];
	}

	TSharedRef<SScrollBox> ItemScroll = SNew(SScrollBox);
	if (View.Items.Num() == 0)
	{
		ItemScroll->AddSlot().Padding(FMargin(8.f, 16.f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("当前分类下没有物品。调查补给箱或搜刮倒地敌人可获取更多装备与线索。")))
			.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::TextMuted))
			.AutoWrapText(true)
		];
	}
	else
	{
		for (const FTCInventoryEntryVM& Item : View.Items)
		{
			const bool bSelected = View.bHasSelectedItem && (View.SelectedItem.ItemId == Item.ItemId);
			TArray<TSharedRef<SWidget>> Pills;
			Pills.Add(TCUIStyle::MakePill(Item.StatsSummary, TCUIStyle::Palette::PanelInset, TCUIStyle::Palette::TextMuted));
			Pills.Add(TCUIStyle::MakePill(FString::Printf(TEXT("x%d"), Item.Count),
				FLinearColor(0.14f, 0.18f, 0.26f, 0.95f), TCUIStyle::Palette::GoldTitle));

			ItemScroll->AddSlot()
				.Padding(FMargin(0.f, 0.f, 0.f, 5.f))
				[
					TCUIStyle::MakeActionCard(
						Item.IconBadge,
						Item.DisplayName,
						Pills,
						Item.ValueGP > 0 ? FString::Printf(TEXT("%d GP"), Item.ValueGP) : FString(),
						bSelected ? TCUIStyle::Palette::GoldTitle : TCUIStyle::Palette::MutedBorder,
						true,
						[WeakMgr, ItemId = Item.ItemId]() -> FReply
						{
							if (UTCUIManagerSubsystem* M = WeakMgr.Get())
							{
								M->SetSelectedInventoryItem(ItemId);
							}
							return FReply::Handled();
						})
				];
		}
	}

	// 右列：选中物品详情 + 操作按钮
	TSharedRef<SVerticalBox> InspectorBox = SNew(SVerticalBox);
	if (View.bHasSelectedItem)
	{
		const FTCInventoryEntryVM& Sel = View.SelectedItem;
		const bool bCanEquip = (Sel.EquipSlot != ETCEquipSlot::None);
		const bool bInBag = View.Items.ContainsByPredicate([&Sel](const FTCInventoryEntryVM& Entry)
		{
			return Entry.ItemId == Sel.ItemId;
		});

		InspectorBox->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0.f, 0.f, 8.f, 0.f))
			[
				TCUIStyle::MakePill(Sel.IconBadge, TCUIStyle::Palette::GoldBadge, FLinearColor::White)
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Sel.DisplayName))
				.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::GoldTitle))
			]
		];

		InspectorBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 8.f, 0.f, 4.f))
		[
			TCUIStyle::MakePill(Sel.StatsSummary, TCUIStyle::Palette::PanelInset, TCUIStyle::Palette::Stealth)
		];

		InspectorBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 8.f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(FString::Printf(TEXT("分类：%s · 单重 %.1f lb · 价值 %d GP"),
				*TCUIStyle::FormatItemCategoryName(Sel.Category), Sel.WeightLb, Sel.ValueGP)))
			.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::TextDim))
		];

		InspectorBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 12.f))
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(TCUIStyle::Palette::PanelInset)
			.Padding(FMargin(10.f, 8.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(Sel.Description))
				.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::TextBody))
				.AutoWrapText(true)
			]
		];

		if (bCanEquip && bInBag)
		{
			InspectorBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))
			[
				TCUIStyle::MakeButton(
					FString::Printf(TEXT("装备至 %s"), *TCUIStyle::FormatEquipSlotName(Sel.EquipSlot)),
					FLinearColor(0.18f, 0.42f, 0.28f, 1.f), FLinearColor::White,
					[WeakMgr, CharId = View.ActiveCharacterId, Slot = Sel.EquipSlot, ItemId = Sel.ItemId]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get())
						{
							M->OnEquipItemRequested.Broadcast(CharId, Slot, ItemId);
						}
						return FReply::Handled();
					})
			];
		}

		if (Sel.bConsumable && bInBag)
		{
			InspectorBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))
			[
				TCUIStyle::MakeButton(TEXT("使用 / 饮用"),
					FLinearColor(0.22f, 0.44f, 0.68f, 1.f), FLinearColor::White,
					[WeakMgr, CharId = View.ActiveCharacterId, ItemId = Sel.ItemId]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get())
						{
							M->OnUseItemRequested.Broadcast(CharId, ItemId);
						}
						return FReply::Handled();
					})
			];
		}

		if (bInBag && Sel.Category != ETCItemCategory::Quest && Sel.Category != ETCItemCategory::Currency)
		{
			InspectorBox->AddSlot().AutoHeight()
			[
				TCUIStyle::MakeButton(TEXT("丢弃 1 个"),
					FLinearColor(0.32f, 0.12f, 0.12f, 0.95f), FLinearColor(1.f, 0.82f, 0.82f),
					[WeakMgr, ItemId = Sel.ItemId]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get())
						{
							M->OnDropItemRequested.Broadcast(ItemId, 1);
						}
						return FReply::Handled();
					})
			];
		}
	}
	else
	{
		InspectorBox->AddSlot().AutoHeight()
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("点击左侧物品查看属性详情与操作选项。")))
			.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::TextMuted))
		];
	}

	TSharedRef<SVerticalBox> RootPanel = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			TCUIStyle::MakeHeaderBar(TEXT("囊"), TEXT("小队行囊与装备"), TEXT("装备自动同步护甲 AC 与武器骰子"), TopRight)
		]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(FMargin(14.f, 12.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0.f, 0.f, 14.f, 0.f))
			[
				SNew(SBox).WidthOverride(260.f)[ LeftColumn ]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(0.f, 0.f, 14.f, 0.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))[ FilterBar ]
				+ SVerticalBox::Slot().FillHeight(1.f)[ ItemScroll ]
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(265.f)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(TCUIStyle::Palette::PanelCard)
					.Padding(FMargin(12.f, 10.f))
					[
						InspectorBox
					]
				]
			]
		];

	ChildSlot
	[
		SNew(SBox)
		.WidthOverride(980.f)
		.HeightOverride(560.f)
		[
			TCUIStyle::MakePanel(RootPanel, TCUIStyle::Palette::GoldBorder, FMargin(0.f))
		]
	];
}
