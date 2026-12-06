// Copyright TheChiBaCity. All Rights Reserved.

#include "TCHUDOverlayWidget.h"
#include "TCUIManagerSubsystem.h"
#include "TCUIStyle.h"
#include "TCInventoryPanel.h"
#include "TCCharacterSheetPanel.h"
#include "TCQuestJournalPanel.h"
#include "TCLootPanel.h"
#include "TCPauseMenuPanel.h"
#include "TCUnitInspectPanel.h"
#include "TCLevelCompletePanel.h"
#include "TCCharacterCreationPanel.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

using namespace TCUIStyle;

void STCHUDOverlayWidget::Construct(const FArguments& InArgs)
{
	UIManagerPtr = InArgs._UIManager;

	ChildSlot
	[
		SNew(SOverlay)
		.Visibility(EVisibility::SelfHitTestInvisible)

		// 1. 顶部居中：战时先攻序列条 / 战后胜负横幅
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Top)
		.Padding(FMargin(0.f, 10.f, 0.f, 0.f))
		[
			SAssignNew(TopRibbonContainer, SVerticalBox)
		]

		// 2. 右上角：任务目标卡片 + 快捷菜单按钮
		+ SOverlay::Slot()
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Top)
		.Padding(FMargin(0.f, 12.f, 16.f, 0.f))
		[
			SAssignNew(ObjectiveContainer, SVerticalBox)
		]

		// 3. 左侧：竖排小队卡片
		+ SOverlay::Slot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Top)
		.Padding(FMargin(16.f, 14.f, 0.f, 0.f))
		[
			SAssignNew(PartyPortraitsContainer, SVerticalBox)
		]

		// 4. 底部居中：战术悬停预览 + 动作热键栏 + 回合经济条
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(0.f, 0.f, 0.f, 14.f))
		[
			SAssignNew(HotbarContainer, SVerticalBox)
		]

		// 5. 右下角：可收起战况日志
		+ SOverlay::Slot()
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(0.f, 0.f, 16.f, 14.f))
		[
			SAssignNew(EventLogContainer, SVerticalBox)
		]

		// 6. 底部居中：电影化对话控制台（960 宽）
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(0.f, 0.f, 0.f, 16.f))
		[
			SAssignNew(DialogueContainer, SVerticalBox)
		]

		// 7. 屏幕中央：多动词交互菜单
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SAssignNew(VerbMenuContainer, SVerticalBox)
		]

		// 8. 模态遮罩：整屏吃掉鼠标事件，防止点击穿透到被面板遮住的地块
		+ SOverlay::Slot()
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Fill)
		[
			SNew(SBorder)
			.BorderBackgroundColor(Palette::Scrim)
			.Visibility_Lambda([this]()
			{
				const UTCUIManagerSubsystem* Manager = UIManagerPtr.Get();
				return (Manager && Manager->GetTopModal() != ETCModalType::None)
					? EVisibility::Visible : EVisibility::Collapsed;
			})
			.OnMouseButtonDown_Lambda([](const FGeometry&, const FPointerEvent&)
			{
				// 消费点击：既不会落到下层 HUD，也不会被世界输入接走
				return FReply::Handled();
			})
		]

		// 9. 全屏居中的功能模态面板（背包/角色属性/日志/搜刮/系统菜单/单位观察）
		+ SOverlay::Slot()
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Fill)
		[
			SAssignNew(ModalContainer, SVerticalBox)
		]

		// 9. 顶部居中偏下：战斗操作浮动提示
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Top)
		.Padding(FMargin(0.f, 108.f, 0.f, 0.f))
		[
			SAssignNew(ToastContainer, SVerticalBox)
		]
	];

	RefreshFromSubsystem();
}

void STCHUDOverlayWidget::RefreshFromSubsystem()
{
	UTCUIManagerSubsystem* Manager = UIManagerPtr.Get();
	if (!Manager)
	{
		return;
	}

	const FTCCombatHUDView Combat = Manager->BuildCombatHUDView();
	const FTCDialogueClientView DialogueView = Manager->GetDialogueView();
	const bool bDialogueActive = DialogueView.bIsActive;
	const ETCModalType TopModal = Manager->GetTopModal();
	const bool bBlockingModalOpen = (TopModal != ETCModalType::None && TopModal != ETCModalType::Dialogue);

	// ---- 0. 浮动提示 ----
	if (ToastContainer.IsValid())
	{
		ToastContainer->ClearChildren();
		if (Manager->IsToastActive())
		{
			const FLinearColor Accent = Manager->GetToastColor();
			ToastContainer->AddSlot()
			.AutoHeight()
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(Palette::Shadow)
				.Padding(FMargin(3.f, 3.f, 0.f, 0.f))
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(Palette::PanelDeep)
					.Padding(FMargin(1.f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SBox).WidthOverride(4.f)
							[
								SNew(SBorder)
								.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
								.BorderBackgroundColor(Accent)
							]
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(14.f, 7.f))
						[
							SNew(STextBlock)
							.Text(Manager->GetToastText())
							.ColorAndOpacity(FSlateColor(Palette::TextBody))
						]
					]
				]
			];
		}
	}

	// ---- 1. 顶部先攻条 / 胜负横幅 ----
	if (TopRibbonContainer.IsValid())
	{
		TopRibbonContainer->ClearChildren();

		if (Combat.bInCombat)
		{
			TSharedRef<SHorizontalBox> InitiativeRow = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 10.f, 0.f))
				[
					SNew(SBox).WidthOverride(4.f).HeightOverride(34.f)
					[
						SNew(SBorder).BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush"))).BorderBackgroundColor(Palette::GoldBorder)
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 12.f, 0.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString::Printf(TEXT("第 %d 轮"), Combat.Round)))
						.ColorAndOpacity(FSlateColor(Palette::GoldTitle))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("先攻序列")))
						.ColorAndOpacity(FSlateColor(Palette::TextDim))
					]
				];

			for (const FTCCombatUnitHUDInfo& Unit : Combat.Units)
			{
				const bool bIsParty = (Unit.PlayerIndex >= 0);
				const FLinearColor Accent = Unit.bIsActiveTurn
					? Palette::GoldTitle
					: (bIsParty ? FLinearColor(0.28f, 0.56f, 0.88f, 0.90f) : FLinearColor(0.75f, 0.24f, 0.24f, 0.90f));
				const FLinearColor HpFill = bIsParty ? Palette::Success : Palette::Danger;

				InitiativeRow->AddSlot().AutoWidth().Padding(FMargin(0.f, 0.f, 6.f, 0.f))
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(Accent)
					.Padding(FMargin(Unit.bIsActiveTurn ? 2.f : 1.f))
					[
						SNew(SBorder)
						.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
						.BorderBackgroundColor(Unit.bAlive ? Palette::PanelCard : FLinearColor(0.04f, 0.04f, 0.05f, 0.85f))
						.Padding(FMargin(8.f, 4.f))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(STextBlock)
								.Text(FText::FromString(FString::Printf(TEXT("%s%s"),
									Unit.bIsActiveTurn ? TEXT("▶ ") : TEXT(""), *Unit.DisplayName)))
								.ColorAndOpacity(FSlateColor(Unit.bAlive
									? (Unit.bIsActiveTurn ? Palette::GoldTitle : Palette::TextBody)
									: Palette::TextDim))
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 3.f, 0.f, 2.f))
							[
								MakeHPBar(Unit.Health, Unit.MaxHealth, HpFill, 98.f, 4.f)
							]
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(STextBlock)
								.Text(FText::FromString(Unit.bAlive
									? FString::Printf(TEXT("%.0f/%.0f · AC %d"), Unit.Health, Unit.MaxHealth, Unit.ArmorClass)
									: TEXT("已阵亡")))
								.ColorAndOpacity(FSlateColor(Palette::TextMuted))
							]
						]
					]
				];
			}

			TopRibbonContainer->AddSlot().AutoHeight()
			[
				MakePanel(InitiativeRow, Palette::GoldBorder, FMargin(10.f, 6.f))
			];
		}
		else if (Combat.LastCombatOutcome >= 0)
		{
			const bool bWin = (Combat.LastCombatOutcome == 1);
			TopRibbonContainer->AddSlot().AutoHeight()
			[
				MakePanel(
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 14.f, 0.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(bWin
							? TEXT("战斗胜利 · 点击倒地守卫打开搜刮面板，获取铁门钥匙与物资")
							: TEXT("战斗失利 · 小队已全员倒下")))
						.ColorAndOpacity(FSlateColor(bWin ? Palette::Success : Palette::Danger))
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						MakeButton(TEXT("关闭"), Palette::PanelCard, Palette::TextMuted,
							[WeakMgr = UIManagerPtr]() -> FReply
							{
								if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->DismissCombatBanner();
								return FReply::Handled();
							},
							true, FMargin(10.f, 4.f))
					],
					bWin ? Palette::Success : Palette::Danger, FMargin(12.f, 8.f))
			];
		}
	}

	// ---- 2. 右上角任务目标 + 快捷菜单条 ----
	if (ObjectiveContainer.IsValid())
	{
		ObjectiveContainer->ClearChildren();

		TSharedRef<SHorizontalBox> MenuStrip = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0.f, 0.f, 5.f, 0.f))
			[
				MakeButton(TEXT("背包 [I]"),
					TopModal == ETCModalType::Inventory ? Palette::GoldBadge : Palette::PanelCard,
					TopModal == ETCModalType::Inventory ? Palette::GoldTitle : Palette::TextBody,
					[WeakMgr = UIManagerPtr]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->ToggleModal(ETCModalType::Inventory);
						return FReply::Handled();
					},
					true, FMargin(9.f, 4.f))
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0.f, 0.f, 5.f, 0.f))
			[
				MakeButton(TEXT("角色 [K]"),
					TopModal == ETCModalType::CharacterSheet ? Palette::GoldBadge : Palette::PanelCard,
					TopModal == ETCModalType::CharacterSheet ? Palette::GoldTitle : Palette::TextBody,
					[WeakMgr = UIManagerPtr]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->ToggleModal(ETCModalType::CharacterSheet);
						return FReply::Handled();
					},
					true, FMargin(9.f, 4.f))
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0.f, 0.f, 5.f, 0.f))
			[
				MakeButton(TEXT("日志 [J]"),
					TopModal == ETCModalType::Journal ? Palette::GoldBadge : Palette::PanelCard,
					TopModal == ETCModalType::Journal ? Palette::GoldTitle : Palette::TextBody,
					[WeakMgr = UIManagerPtr]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->ToggleModal(ETCModalType::Journal);
						return FReply::Handled();
					},
					true, FMargin(9.f, 4.f))
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				MakeButton(TEXT("系统 [Esc]"),
					TopModal == ETCModalType::Pause ? Palette::GoldBadge : Palette::PanelCard,
					TopModal == ETCModalType::Pause ? Palette::GoldTitle : Palette::TextMuted,
					[WeakMgr = UIManagerPtr]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->ToggleModal(ETCModalType::Pause);
						return FReply::Handled();
					},
					true, FMargin(9.f, 4.f))
			];

		ObjectiveContainer->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(FMargin(0.f, 0.f, 0.f, 6.f))
		[
			MakePanel(MenuStrip, Palette::GoldBorder, FMargin(6.f, 5.f))
		];

		ObjectiveContainer->AddSlot().AutoHeight()
		[
			SNew(SBox).WidthOverride(370.f)
			[
				MakePanel(
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						MakeHeaderBar(TEXT("令"),
							Combat.ObjectiveTitle.IsEmpty() ? TEXT("探索码头大门") : Combat.ObjectiveTitle,
							FString::Printf(TEXT("%d GP"), Combat.PartyGoldGP))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(12.f, 8.f, 12.f, 8.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(Combat.ObjectiveHint.IsEmpty()
							? TEXT("接近守卫可交谈；红检定失败会直接开战")
							: Combat.ObjectiveHint))
						.ColorAndOpacity(FSlateColor(Palette::TextBody))
						.AutoWrapText(true)
					],
					Palette::GoldBorder, FMargin(0.f))
			]
		];
	}

	// ---- 3. 左侧小队卡片 ----
	if (PartyPortraitsContainer.IsValid())
	{
		PartyPortraitsContainer->ClearChildren();
		for (const FTCCombatUnitHUDInfo& Unit : Combat.Units)
		{
			if (Unit.PlayerIndex < 0)
			{
				continue;
			}

			const bool bIsSelected = Combat.bInCombat ? Unit.bIsActiveTurn : (Unit.EntityId == Combat.ControlledEntity);
			const FLinearColor Accent = (Unit.EntityId.Id == FName(TEXT("Party_Cleric")))
				? FLinearColor(0.92f, 0.75f, 0.25f, 1.f)
				: FLinearColor(0.28f, 0.62f, 0.96f, 1.f);
			const FTCEntityId UnitId = Unit.EntityId;

			TSharedRef<SVerticalBox> CardContent = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 8.f, 0.f))
					[
						SNew(SBox).WidthOverride(26.f).HeightOverride(26.f)
						[
							SNew(SBorder)
							.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
							.BorderBackgroundColor(bIsSelected ? Palette::GoldBadge : FLinearColor(Accent.R * 0.6f, Accent.G * 0.6f, Accent.B * 0.6f, 0.95f))
							.HAlign(HAlign_Center).VAlign(VAlign_Center)
							[
								SNew(STextBlock).Text(FText::FromString(GetEntityBadgeChar(Unit.EntityId))).ColorAndOpacity(FSlateColor(FLinearColor::White))
							]
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock)
							.Text(FText::FromString(Unit.DisplayName))
							.ColorAndOpacity(FSlateColor(bIsSelected ? Palette::GoldTitle : Palette::TextBody))
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock)
							.Text(FText::FromString(Unit.bAlive
								? FString::Printf(TEXT("%.0f / %.0f%s"), Unit.Health, Unit.MaxHealth,
									Unit.TempHealth > 0.f ? *FString::Printf(TEXT(" (+%.0f)"), Unit.TempHealth) : TEXT(""))
								: TEXT("已倒下")))
							.ColorAndOpacity(FSlateColor(Palette::TextMuted))
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						MakePill(FString::Printf(TEXT("AC %d"), Unit.ArmorClass), Palette::PanelInset, Palette::TextMuted)
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 5.f, 0.f, 0.f))
				[
					MakeHPBar(Unit.Health, Unit.MaxHealth,
						Unit.bAlive ? Palette::Success : FLinearColor(0.35f, 0.35f, 0.35f, 1.f), 184.f, 5.f)
				];

			if (Combat.bInCombat && Unit.bAlive)
			{
				const FString EcoText = FString::Printf(TEXT("主%s 附%s 反%s%s"),
					Unit.ActionPoints >= 1.f ? TEXT("●") : TEXT("○"),
					Unit.BonusActionPoints >= 1.f ? TEXT("▲") : TEXT("△"),
					Unit.ReactionPoints >= 1.f ? TEXT("◆") : TEXT("◇"),
					Unit.MaxSpellSlotLv1 > 0 ? *FString::Printf(TEXT(" · 1环 %d/%d"), Unit.SpellSlotLv1, Unit.MaxSpellSlotLv1) : TEXT(""));
				CardContent->AddSlot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(EcoText))
					.ColorAndOpacity(FSlateColor(Palette::TextMuted))
				];
			}

			if (Unit.ActiveConditions.Num() > 0)
			{
				TSharedRef<SHorizontalBox> CondRow = SNew(SHorizontalBox);
				for (int32 c = 0; c < FMath::Min(3, Unit.ActiveConditions.Num()); ++c)
				{
					CondRow->AddSlot().AutoWidth().Padding(FMargin(0.f, 0.f, 4.f, 0.f))
					[
						MakePill(Unit.ActiveConditions[c], FLinearColor(0.18f, 0.14f, 0.24f, 0.95f), Palette::Warning)
					];
				}
				CardContent->AddSlot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))[ CondRow ];
			}

			PartyPortraitsContainer->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
			[
				SNew(SBox).WidthOverride(214.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SBox).WidthOverride(4.f)
						[
							SNew(SBorder).BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
							.BorderBackgroundColor(bIsSelected ? Palette::GoldTitle : Accent)
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1.f)
					[
						SNew(SButton)
						.ButtonColorAndOpacity(Palette::PanelCard)
						.ContentPadding(FMargin(8.f, 6.f))
						.OnClicked_Lambda([WeakMgr = UIManagerPtr, UnitId]() -> FReply
						{
							if (UTCUIManagerSubsystem* M = WeakMgr.Get())
							{
								M->SetInspectedCharacterId(UnitId);
								M->OnPartyMemberSelected.Broadcast(UnitId);
							}
							return FReply::Handled();
						})
						[
							CardContent
						]
					]
				]
			];
		}
	}

	// ---- 4. 底部战术悬停预览 + 回合经济条 + 热键动作栏 ----
	if (HotbarContainer.IsValid())
	{
		HotbarContainer->ClearChildren();
		if (!bDialogueActive && !bBlockingModalOpen)
		{
			// 4.1 战术悬停预览条（仅战中有效悬停时显示）
			if (Combat.bInCombat && Combat.HoverPreview.bValid)
			{
				const FTCCombatHoverPreview& Prev = Combat.HoverPreview;
				TSharedRef<SHorizontalBox> PrevRow = SNew(SHorizontalBox);

				if (Prev.bIsMovePreview)
				{
					PrevRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 10.f, 0.f))
					[
						MakePill(TEXT("移动路径"), Palette::PanelCard, Palette::Stealth)
					];
					if (Prev.bExecutable)
					{
						PrevRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 8.f, 0.f))
						[
							SNew(STextBlock)
							.Text(FText::FromString(FString::Printf(TEXT("消耗 %d / %d 移动力（余 %d）"),
								Prev.MoveCostUnits, Prev.RemainingBudgetUnits, Prev.RemainingBudgetUnits - Prev.MoveCostUnits)))
							.ColorAndOpacity(FSlateColor(Palette::TextBody))
						];
						if (Prev.bProvokesOpportunityAttack)
						{
							PrevRow->AddSlot().AutoWidth().VAlign(VAlign_Center)
							[
								MakePill(TEXT("⚠ 经过敌方威胁区，将触发借机攻击！"),
									FLinearColor(0.45f, 0.14f, 0.08f, 0.96f), Palette::Warning)
							];
						}
					}
					else
					{
						PrevRow->AddSlot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(STextBlock).Text(Prev.BlockedReason).ColorAndOpacity(FSlateColor(Palette::Danger))
						];
					}
				}
				else
				{
					const FString TargetLabel = Prev.TargetEntityId.IsValid()
						? FormatEntityDisplayName(Prev.TargetEntityId)
						: FString::Printf(TEXT("坐标 (%d,%d)"), Prev.TargetCell.X, Prev.TargetCell.Y);

					PrevRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 8.f, 0.f))
					[
						MakePill(Prev.ActionTitle.ToString(), Palette::GoldBadge, Palette::GoldTitle)
					];
					PrevRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 8.f, 0.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString::Printf(TEXT("→ %s"), *TargetLabel)))
						.ColorAndOpacity(FSlateColor(Palette::TextBody))
					];

					if (Prev.bExecutable)
					{
						const FLinearColor HitColor = Prev.HitChancePct >= 65
							? Palette::Success
							: (Prev.HitChancePct >= 45 ? Palette::Warning : Palette::Danger);
						PrevRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
						[
							MakePill(FString::Printf(TEXT("命中 %d%%"), Prev.HitChancePct), Palette::PanelCard, HitColor)
						];

						if (Prev.AdvantageMode != ETCAdvantageMode::Normal)
						{
							PrevRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
							[
								MakePill(Prev.AdvantageMode == ETCAdvantageMode::Advantage ? TEXT("优势(2d20取高)") : TEXT("劣势(2d20取低)"),
									Palette::PanelInset,
									Prev.AdvantageMode == ETCAdvantageMode::Advantage ? Palette::Success : Palette::Danger)
							];
						}
						if (Prev.bHighGround)
						{
							PrevRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
							[
								MakePill(TEXT("高地 +2"), FLinearColor(0.14f, 0.28f, 0.18f, 0.95f), Palette::Success)
							];
						}
						if (Prev.CoverLevel != ETCCoverLevel::None)
						{
							PrevRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
							[
								MakePill(FormatCoverName(Prev.CoverLevel), Palette::PanelInset, Palette::Warning)
							];
						}
						if (!Prev.EffectDiceText.IsEmpty())
						{
							PrevRow->AddSlot().AutoWidth().VAlign(VAlign_Center)
							[
								MakePill(FString::Printf(TEXT("%s (%d~%d)"), *Prev.EffectDiceText, Prev.MinEffect, Prev.MaxEffect),
									Palette::PanelCard, Palette::TextBody)
							];
						}
					}
					else
					{
						PrevRow->AddSlot().AutoWidth().VAlign(VAlign_Center)
						[
							MakePill(Prev.BlockedReason.ToString(), FLinearColor(0.38f, 0.10f, 0.10f, 0.95f), Palette::Danger)
						];
					}
				}

				HotbarContainer->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.f, 0.f, 0.f, 6.f))
				[
					MakePanel(PrevRow, Prev.bExecutable ? Palette::GoldBorder : Palette::Danger, FMargin(10.f, 5.f))
				];
			}

			// 4.2 战时经济条（移动力 + 主行动 + 附赠 + 反应 + 法术位 + 专注取消）
			if (Combat.bInCombat)
			{
				TSharedRef<SHorizontalBox> EcoRow = SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 8.f, 0.f))
					[
						MakePill(FString::Printf(TEXT("移动 %d/%d"),
							FMath::RoundToInt(Combat.MovementBudgetUnits), FMath::RoundToInt(Combat.MaxMovementUnits)),
							Palette::PanelCard,
							Combat.MovementBudgetUnits >= 10.f ? Palette::Success : Palette::TextDim)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
					[
						MakePill(Combat.ActionPoints >= 1.f ? TEXT("● 主行动") : TEXT("○ 主行动"),
							Palette::PanelCard, Combat.ActionPoints >= 1.f ? Palette::GoldTitle : Palette::TextDim)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
					[
						MakePill(Combat.BonusActionPoints >= 1.f ? TEXT("▲ 附赠动作") : TEXT("△ 附赠动作"),
							Palette::PanelCard, Combat.BonusActionPoints >= 1.f ? Palette::BonusTeal : Palette::TextDim)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
					[
						MakePill(Combat.ReactionPoints >= 1.f ? TEXT("◆ 反应") : TEXT("◇ 反应"),
							Palette::PanelCard, Combat.ReactionPoints >= 1.f ? Palette::Stealth : Palette::TextDim)
					];

				if (Combat.MaxSpellSlotLv1 > 0)
				{
					EcoRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
					[
						MakePill(FString::Printf(TEXT("一环法术位 %d/%d"), Combat.SpellSlotLv1, Combat.MaxSpellSlotLv1),
							Palette::PanelCard, Combat.SpellSlotLv1 > 0 ? Palette::Arcane : Palette::TextDim)
					];
				}

				if (Combat.bActiveConcentrating)
				{
					EcoRow->AddSlot().AutoWidth().VAlign(VAlign_Center)
					[
						MakeButton(TEXT("专注中 [点击取消]"), FLinearColor(0.32f, 0.24f, 0.08f, 0.95f), Palette::Warning,
							[WeakMgr = UIManagerPtr, ActiveId = Combat.ActiveEntity]() -> FReply
							{
								if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->OnCancelConcentrationRequested.Broadcast(ActiveId);
								return FReply::Handled();
							},
							true, FMargin(8.f, 2.f))
					];
				}

				if (!Combat.SelectedCombatAbilityId.IsNone())
				{
					EcoRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(8.f, 0.f, 0.f, 0.f))
					[
						MakePill(TEXT("瞄准中：左键目标释放 · 右键/Esc 取消"),
							FLinearColor(0.45f, 0.14f, 0.14f, 0.95f), FLinearColor(1.f, 0.85f, 0.85f))
					];
				}

				EcoRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(6.f, 0.f, 4.f, 0.f))
				[
					MakeButton(Combat.bIsCrouched ? TEXT("起身 [C]") : TEXT("潜行 [C]"),
						Combat.bIsCrouched ? FLinearColor(0.16f, 0.42f, 0.30f, 1.f) : Palette::PanelCard,
						Palette::TextBody,
						[WeakMgr = UIManagerPtr]() -> FReply
						{
							if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->OnStealthActionRequested.Broadcast();
							return FReply::Handled();
						},
						true, FMargin(8.f, 3.f))
				];

				EcoRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 5.f, 0.f))
				[
					MakeButton(TEXT("回中 [F]"), Palette::PanelCard, Palette::TextMuted,
						[WeakMgr = UIManagerPtr]() -> FReply
						{
							if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->OnFocusCameraRequested.Broadcast();
							return FReply::Handled();
						},
						true, FMargin(8.f, 3.f))
				];

				EcoRow->AddSlot().AutoWidth().VAlign(VAlign_Center)
				[
					MakeButton(TEXT("结束回合 [Space]"),
						FLinearColor(0.36f, 0.25f, 0.08f, 1.f), Palette::GoldTitle,
						[WeakMgr = UIManagerPtr]() -> FReply
						{
							if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->OnEndTurnRequested.Broadcast();
							return FReply::Handled();
						},
						true, FMargin(11.f, 3.f))
				];

				HotbarContainer->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.f, 0.f, 0.f, 5.f))
				[
					MakePanel(EcoRow, Palette::MutedBorder, FMargin(8.f, 4.f), false)
				];
			}

			// 4.3 动作热键栏 [1..9]（非战斗态追加潜行 / 回中）
			TSharedRef<SHorizontalBox> BarRow = SNew(SHorizontalBox);
			// 槽位 1-9 对应热键 1-9，第 10 槽映射到 `0`（与 ATCPlayerController 的 HotkeyKeys 同口径）
			for (int32 SlotIdx = 0; SlotIdx < Combat.HotbarActions.Num() && SlotIdx < 10; ++SlotIdx)
			{
				const FTCCombatActionDef& Act = Combat.HotbarActions[SlotIdx];
				const bool bTargeted = (Combat.SelectedCombatAbilityId == Act.AbilityId);

				bool bAvailable = true;
				if (Combat.bInCombat)
				{
					if (Act.CostType == ETCActionCostType::Action && Combat.ActionPoints < 1.f) bAvailable = false;
					if (Act.CostType == ETCActionCostType::BonusAction && Combat.BonusActionPoints < 1.f) bAvailable = false;
					if (Act.SpellLevel == 1 && Combat.SpellSlotLv1 <= 0) bAvailable = false;
				}
				else
				{
					// 非战时允许：武器攻击（左键直接进战）与允许战外使用的消耗品/治疗
					bAvailable = (Act.bAllowOutOfCombat || Act.AbilityId == FName(TEXT("Attack")) || Act.AbilityId == FName(TEXT("RangedAttack")));
				}

				const FLinearColor SlotTint = bTargeted
					? FLinearColor(0.65f, 0.22f, 0.18f, 1.f)
					: (bAvailable
						? (Act.SpellLevel > 0 ? FLinearColor(0.14f, 0.12f, 0.24f, 0.96f)
						   : (Act.CostType == ETCActionCostType::BonusAction ? FLinearColor(0.08f, 0.18f, 0.20f, 0.96f) : Palette::PanelCard))
						: FLinearColor(0.05f, 0.06f, 0.08f, 0.85f));

				const FString CostBadge = (Act.CostType == ETCActionCostType::BonusAction)
					? TEXT("附")
					: (Act.SpellLevel > 0 ? TEXT("1环") : TEXT("主"));

				BarRow->AddSlot().AutoWidth().Padding(FMargin(0.f, 0.f, 5.f, 0.f))
				[
					SNew(SButton)
					.ButtonColorAndOpacity(SlotTint)
					.ContentPadding(FMargin(7.f, 4.f))
					.IsEnabled(bAvailable)
					.ToolTipText(FText::FromString(FString::Printf(TEXT("%s\n%s\n效果：%s"),
						*Act.DisplayName.ToString(), *Act.ShortDescription.ToString(), *Act.DamageOrEffectText)))
					.OnClicked_Lambda([WeakMgr = UIManagerPtr, AbilityId = Act.AbilityId]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->OnCombatActionSelected.Broadcast(AbilityId);
						return FReply::Handled();
					})
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
						[
							SNew(STextBlock)
							.Text(FText::FromString(FString::Printf(TEXT("[%d] %s"),
								SlotIdx < 9 ? SlotIdx + 1 : 0, *Act.DisplayName.ToString())))
							.ColorAndOpacity(FSlateColor(bTargeted ? Palette::GoldTitle : (bAvailable ? Palette::TextBody : Palette::TextDim)))
						]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.f, 2.f, 0.f, 0.f))
						[
							SNew(STextBlock)
							.Text(FText::FromString(FString::Printf(TEXT("%s · %s"), *CostBadge, *Act.DamageOrEffectText)))
							.ColorAndOpacity(FSlateColor(bAvailable ? Palette::TextDim : FLinearColor(0.32f, 0.34f, 0.38f)))
						]
					]
				];
			}

			if (!Combat.bInCombat)
			{
				BarRow->AddSlot().AutoWidth().Padding(FMargin(4.f, 0.f, 5.f, 0.f))
				[
					MakeButton(Combat.bIsCrouched ? TEXT("起身 [C]") : TEXT("潜行 [C]"),
						Combat.bIsCrouched ? FLinearColor(0.16f, 0.42f, 0.30f, 1.f) : Palette::PanelCard,
						Palette::TextBody,
						[WeakMgr = UIManagerPtr]() -> FReply
						{
							if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->OnStealthActionRequested.Broadcast();
							return FReply::Handled();
						},
						true, FMargin(9.f, 6.f))
				];

				BarRow->AddSlot().AutoWidth()
				[
					MakeButton(TEXT("回中 [F]"), Palette::PanelCard, Palette::TextMuted,
						[WeakMgr = UIManagerPtr]() -> FReply
						{
							if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->OnFocusCameraRequested.Broadcast();
							return FReply::Handled();
						},
						true, FMargin(9.f, 6.f))
				];
			}

			HotbarContainer->AddSlot().AutoHeight().HAlign(HAlign_Center)
			[
				MakePanel(BarRow, Palette::GoldBorder, FMargin(8.f, 6.f))
			];
		}
	}

	// ---- 5. 多动词交互菜单 ----
	if (VerbMenuContainer.IsValid())
	{
		VerbMenuContainer->ClearChildren();
		if (Manager->IsVerbMenuOpen() && !bBlockingModalOpen)
		{
			TSharedRef<SVerticalBox> MenuBox = SNew(SVerticalBox);
			MenuBox->AddSlot().AutoHeight()
			[
				MakeHeaderBar(TEXT("手"), Manager->GetVerbMenuTitle().ToString(), TEXT("按 1-4 或点击"))
			];

			const TArray<FTCAffordanceOption>& Options = Manager->GetVerbMenuOptions();
			for (int32 Idx = 0; Idx < Options.Num(); ++Idx)
			{
				const FTCAffordanceOption& Opt = Options[Idx];
				TArray<TSharedRef<SWidget>> Pills;
				if (Opt.SkillTag.IsValid() && Opt.DC > 0)
				{
					Pills.Add(MakePill(FormatSkillName(Opt.SkillTag.GetTagName().ToString()),
						Palette::PanelCard, Palette::TextMuted));
					Pills.Add(MakePill(FString::Printf(TEXT("DC %d"), Opt.DC),
						FLinearColor(0.30f, 0.22f, 0.08f, 0.95f), Palette::GoldTitle));
				}

				MenuBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))
				[
					MakeActionCard(FString::FromInt(Idx + 1), Opt.DisplayLabel.ToString(), Pills, TEXT(""),
						Opt.bEnabled ? Palette::GoldBorder : FLinearColor(0.30f, 0.32f, 0.36f, 1.f),
						Opt.bEnabled,
						[WeakMgr = UIManagerPtr, Idx]() -> FReply
						{
							if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->SelectVerbOption(Idx);
							return FReply::Handled();
						},
						Opt.DisabledReason.ToString())
				];
			}

			MenuBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 8.f, 0.f, 0.f))
			[
				MakeButton(TEXT("取消 [Esc]"), Palette::PanelCard, Palette::TextMuted,
					[WeakMgr = UIManagerPtr]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->CloseVerbMenu();
						return FReply::Handled();
					})
			];

			VerbMenuContainer->AddSlot().AutoHeight()
			[
				SNew(SBox).WidthOverride(390.f)
				[
					MakePanel(MenuBox, Palette::GoldBorder, FMargin(12.f, 10.f))
				]
			];
		}
	}

	// ---- 6. 全屏居中功能模态面板 ----
	if (ModalContainer.IsValid())
	{
		ModalContainer->ClearChildren();
		if (bBlockingModalOpen)
		{
			TSharedPtr<SWidget> ActiveModalWidget;
			switch (TopModal)
			{
			case ETCModalType::Inventory:
				ActiveModalWidget = SNew(STCInventoryPanel).UIManager(Manager);
				break;
			case ETCModalType::CharacterSheet:
				ActiveModalWidget = SNew(STCCharacterSheetPanel).UIManager(Manager);
				break;
			case ETCModalType::Journal:
				ActiveModalWidget = SNew(STCQuestJournalPanel).UIManager(Manager);
				break;
			case ETCModalType::Loot:
				ActiveModalWidget = SNew(STCLootPanel).UIManager(Manager);
				break;
			case ETCModalType::Pause:
				ActiveModalWidget = SNew(STCPauseMenuPanel).UIManager(Manager);
				break;
			case ETCModalType::UnitInspect:
				ActiveModalWidget = SNew(STCUnitInspectPanel).UIManager(Manager);
				break;
			case ETCModalType::LevelComplete:
				ActiveModalWidget = SNew(STCLevelCompletePanel).UIManager(Manager);
				break;
			case ETCModalType::CharacterCreation:
				ActiveModalWidget = SNew(STCCharacterCreationPanel).UIManager(Manager);
				break;
			default:
				break;
			}

			if (ActiveModalWidget.IsValid())
			{
				ModalContainer->SetVisibility(EVisibility::Visible);
				ModalContainer->AddSlot().FillHeight(1.f)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(Palette::Scrim)
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					[
						ActiveModalWidget.ToSharedRef()
					]
				];
			}
		}
		else
		{
			ModalContainer->SetVisibility(EVisibility::Collapsed);
		}
	}

	// ---- 7. 对话控制台（贴底 960 宽） ----
	if (DialogueContainer.IsValid())
	{
		DialogueContainer->ClearChildren();

		if (bDialogueActive)
		{
			TSharedRef<SVerticalBox> Console = SNew(SVerticalBox);

			// 顶部：说话人 + 场景回合 + 主动离开（无退出入口会让玩家被"锁"在对话里）
			TSharedRef<SWidget> HeaderRight = MakeButton(TEXT("离开 [Esc]"), Palette::PanelCard, Palette::TextMuted,
				[WeakMgr = UIManagerPtr]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->OnDialogueExitRequested.Broadcast();
					return FReply::Handled();
				},
				true, FMargin(9.f, 3.f));

			Console->AddSlot().AutoHeight()
			[
				MakeHeaderBar(
					GetEntityBadgeChar(DialogueView.DecisionOwner),
					FormatSpeakerName(DialogueView.SpeakerName),
					FString::Printf(TEXT("码头警岗 · 夜班 · 第 %d 句"), FMath::Max(1, DialogueView.History.Num())),
					HeaderRight)
			];

			// 历史台词：DE 风格的滚动记录，让玩家看得见刚才说了什么（最多回显 3 句）
			if (DialogueView.History.Num() >= 2)
			{
				TSharedRef<SVerticalBox> HistoryBox = SNew(SVerticalBox);
				const int32 FirstHistoryIdx = FMath::Max(0, DialogueView.History.Num() - 4);
				for (int32 HistoryIdx = FirstHistoryIdx; HistoryIdx < DialogueView.History.Num() - 1; ++HistoryIdx)
				{
					const FTCDialogueLine& Line = DialogueView.History[HistoryIdx];
					const FString SpeakerLabel = FormatSpeakerName(Line.SpeakerName);
					HistoryBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 1.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString::Printf(TEXT("%s：%s"), *SpeakerLabel, *Line.LineText.ToString())))
						.ColorAndOpacity(FSlateColor(Line.bIsPassive ? Line.VoiceColor : Palette::TextDim))
						.AutoWrapText(true)
					];
				}

				Console->AddSlot().AutoHeight().Padding(FMargin(14.f, 8.f, 14.f, 0.f))
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(Palette::PanelInset)
					.Padding(FMargin(12.f, 7.f))
					[
						HistoryBox
					]
				];
			}

			// 当前台词：加粗放大 + 被动内心旁白用声线色，一眼分清"谁在说话"
			const bool bCurrentIsPassive = DialogueView.History.Num() > 0 && DialogueView.History.Last().bIsPassive;
			const FLinearColor CurrentLineColor = bCurrentIsPassive
				? DialogueView.History.Last().VoiceColor
				: Palette::TextBody;

			Console->AddSlot().AutoHeight().Padding(FMargin(14.f, 10.f, 14.f, 0.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBox).WidthOverride(4.f)
					[
						SNew(SBorder).BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush"))).BorderBackgroundColor(Palette::GoldBorder)
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(Palette::PanelInset)
					.Padding(FMargin(14.f, 10.f))
					[
						SNew(STextBlock)
						.Text(DialogueView.LineText)
						.ColorAndOpacity(FSlateColor(CurrentLineColor))
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 15))
						.AutoWrapText(true)
					]
				]
			];

			if (DialogueView.bHasLastRoll)
			{
				const FTCRollResult& Roll = DialogueView.LastRoll;

				// 加值拆解：让"为什么是 +5"可见，而不是只给一个总数（DE 式透明概率）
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

				TSharedRef<SHorizontalBox> RollRow = SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
					[
						MakePill(TEXT("检定"), Palette::GoldBadge, Palette::GoldTitle)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
					[
						MakePill(FString::Printf(TEXT("d20(%d)"), Roll.ChosenDie), Palette::PanelCard, Palette::TextBody)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
					[
						MakePill(FString::Printf(TEXT("加值 %+d"), Roll.TotalBonus), Palette::PanelCard, Palette::TextBody)
					];

				if (Roll.BonusDieTotal != 0)
				{
					RollRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
					[
						MakePill(FString::Printf(TEXT("辅助骰 %+d"), Roll.BonusDieTotal),
							FLinearColor(0.12f, 0.26f, 0.22f, 0.95f), Palette::BonusTeal)
					];
				}

				if (Roll.AppliedAdvMode != ETCAdvantageMode::Normal)
				{
					const bool bTookHigh = (Roll.AppliedAdvMode == ETCAdvantageMode::Advantage);
					RollRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
					[
						MakePill(FString::Printf(TEXT("2d20 取%s（%d/%d）"), bTookHigh ? TEXT("高") : TEXT("低"),
							Roll.RawDie1, Roll.RawDie2),
							Palette::PanelInset, bTookHigh ? Palette::Success : Palette::Danger)
					];
				}

				RollRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
				[
					MakePill(FString::Printf(TEXT("DC %d"), Roll.DC), FLinearColor(0.30f, 0.22f, 0.08f, 0.95f), Palette::GoldTitle)
				];
				RollRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
				[
					MakePill(FString::Printf(TEXT("= %d"), Roll.FinalTotal), Palette::PanelCard, Palette::TextBody)
				];
				RollRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
				[
					MakePill(Roll.bCritSuccess ? TEXT("大成功") : (Roll.bCritFail ? TEXT("大失败") : (Roll.bSuccess ? TEXT("成功") : TEXT("失败"))),
						Roll.bSuccess ? FLinearColor(0.10f, 0.28f, 0.16f, 0.95f) : FLinearColor(0.32f, 0.10f, 0.10f, 0.95f),
						Roll.bSuccess ? Palette::Success : Palette::Danger)
				];

				Console->AddSlot().AutoHeight().Padding(FMargin(18.f, 8.f, 14.f, 0.f))
				[
					RollRow
				];

				if (!ModifierText.IsEmpty())
				{
					Console->AddSlot().AutoHeight().Padding(FMargin(18.f, 3.f, 14.f, 0.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString::Printf(TEXT("构成：%s"), *ModifierText)))
						.ColorAndOpacity(FSlateColor(Palette::TextDim))
					];
				}
			}

			const TArray<FTCDialogueChoiceVM>& Choices = DialogueView.Choices;
			int32 RenderedChoices = 0;
			int32 SelectableChoices = 0;
			for (const FTCDialogueChoiceVM& Choice : Choices)
			{
				if (!Choice.bIsImplicitContinue)
				{
					++SelectableChoices;
				}
			}

			for (int32 Idx = 0; Idx < Choices.Num() && RenderedChoices < 6; ++Idx)
			{
				const FTCDialogueChoiceVM& Choice = Choices[Idx];
				if (Choice.bIsImplicitContinue)
				{
					continue;
				}
				++RenderedChoices;

				TArray<TSharedRef<SWidget>> Pills;
				if (Choice.bIsSkillCheck)
				{
					Pills.Add(MakePill(FormatSkillName(Choice.SkillId.ToString()), Palette::PanelCard, Palette::TextMuted));
					Pills.Add(MakePill(FString::Printf(TEXT("DC %d"), Choice.DC), FLinearColor(0.30f, 0.22f, 0.08f, 0.95f), Palette::GoldTitle));
					Pills.Add(MakePill(FString::Printf(TEXT("成功率 %.0f%%"), Choice.SuccessChancePct), Palette::PanelCard,
						Choice.SuccessChancePct >= 65.f ? Palette::Success
							: (Choice.SuccessChancePct >= 40.f ? Palette::Warning : Palette::Danger)));
				}
				if (Choice.bIsRedCheck)
				{
					Pills.Add(MakePill(TEXT("红检定 · 失败有代价"), FLinearColor(0.38f, 0.10f, 0.10f, 0.95f), FLinearColor(1.f, 0.72f, 0.72f)));
				}
				if (Choice.bIsLocked)
				{
					Pills.Add(MakePill(TEXT("锁定"), FLinearColor(0.18f, 0.18f, 0.22f, 0.95f), Palette::TextDim));
				}

				const FLinearColor Accent = Choice.bIsLocked
					? FLinearColor(0.30f, 0.32f, 0.36f, 1.f)
					: (Choice.bIsRedCheck ? Palette::Danger : Palette::GoldBorder);

				Console->AddSlot().AutoHeight().Padding(FMargin(14.f, 6.f, 14.f, 0.f))
				[
					MakeActionCard(FString::FromInt(RenderedChoices), Choice.DisplayText.ToString(), Pills, TEXT(""),
						Accent, !Choice.bIsLocked,
						[WeakMgr = UIManagerPtr, ChoiceIdx = Choice.ChoiceIndex]() -> FReply
						{
							if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->OnDialogueChoiceSelected.Broadcast(ChoiceIdx);
							return FReply::Handled();
						},
						Choice.bIsLocked ? Choice.LockReason.ToString() : FString())
				];
			}

			TSharedRef<SHorizontalBox> AssistRow = SNew(SHorizontalBox);
			auto AddAssistButton = [&AssistRow](const FString& Label, bool bActive, FName AssistId, TWeakObjectPtr<UTCUIManagerSubsystem> WeakMgr)
			{
				AssistRow->AddSlot().AutoWidth().Padding(FMargin(0.f, 0.f, 6.f, 0.f))
				[
					MakeButton(Label, bActive ? FLinearColor(0.18f, 0.48f, 0.28f, 1.f) : Palette::PanelCard, Palette::TextBody,
						[WeakMgr, AssistId]() -> FReply
						{
							if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->OnDialogueAssistToggled.Broadcast(AssistId);
							return FReply::Handled();
						},
						true, FMargin(9.f, 4.f))
				];
			};

			AddAssistButton(DialogueView.bHelpActive ? TEXT("[已开] 协助 · 检定优势") : TEXT("协助 · 检定优势（队友帮腔）"),
				DialogueView.bHelpActive, FName(TEXT("Help")), UIManagerPtr);
			AddAssistButton(DialogueView.bGuidanceActive ? TEXT("[已开] 神导术 · +1d4") : TEXT("神导术 · 触前 +1d4"),
				DialogueView.bGuidanceActive, FName(TEXT("Guidance")), UIManagerPtr);

			AssistRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(10.f, 0.f, 0.f, 0.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(SelectableChoices > 0
					? FString::Printf(TEXT("↑ 请选择回应（1-%d）"), FMath::Min(SelectableChoices, 6))
					: TEXT("Space 继续旁白")))
				.ColorAndOpacity(FSlateColor(Palette::TextDim))
			];

			AssistRow->AddSlot().FillWidth(1.f)[ SNew(SSpacer) ];
			AssistRow->AddSlot().AutoWidth()
			[
				MakeButton(TEXT("继续 [Space]"),
					SelectableChoices > 0 ? Palette::PanelInset : FLinearColor(0.85f, 0.65f, 0.22f, 1.f),
					SelectableChoices > 0 ? Palette::TextDim : FLinearColor(0.05f, 0.05f, 0.07f),
					[WeakMgr = UIManagerPtr]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->OnDialogueContinued.Broadcast();
						return FReply::Handled();
					},
					SelectableChoices == 0, FMargin(12.f, 5.f))
			];

			Console->AddSlot().AutoHeight().Padding(FMargin(14.f, 8.f, 14.f, 6.f))[ AssistRow ];

			Console->AddSlot().AutoHeight().Padding(FMargin(14.f, 0.f, 14.f, 10.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("1-6 选择回应   ·   Space 继续   ·   Esc 离开对话")))
				.ColorAndOpacity(FSlateColor(Palette::TextDim))
			];

			DialogueContainer->AddSlot().AutoHeight()
			[
				SNew(SBox).WidthOverride(1080.f)
				[
					MakePanel(Console, Palette::GoldBorder, FMargin(0.f))
				]
			];
		}
	}

	// ---- 8. 右下角战况日志 ----
	if (EventLogContainer.IsValid())
	{
		EventLogContainer->ClearChildren();

		if (!bDialogueActive && !bBlockingModalOpen)
		{
			const TArray<FString>& Logs = Manager->GetRecentEventLogs();
			const bool bCollapsed = Manager->IsCombatLogCollapsed();

			TSharedRef<SVerticalBox> LogBox = SNew(SVerticalBox);
			LogBox->AddSlot().AutoHeight()
			[
				MakeHeaderBar(TEXT("录"), TEXT("战况"), bCollapsed ? TEXT("已收起") : TEXT("最近 6 条"),
					MakeButton(bCollapsed ? TEXT("展开") : TEXT("收起"), Palette::PanelCard, Palette::TextMuted,
						[WeakMgr = UIManagerPtr]() -> FReply
						{
							if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->ToggleCombatLog();
							return FReply::Handled();
						},
						true, FMargin(8.f, 3.f)))
			];

			if (!bCollapsed)
			{
				const int32 StartIdx = FMath::Max(0, Logs.Num() - 6);
				for (int32 Idx = StartIdx; Idx < Logs.Num(); ++Idx)
				{
					LogBox->AddSlot().AutoHeight().Padding(FMargin(10.f, 3.f, 10.f, 3.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(Logs[Idx]))
						.ColorAndOpacity(FSlateColor(Palette::TextMuted))
						.AutoWrapText(true)
					];
				}
			}

			EventLogContainer->AddSlot().AutoHeight()
			[
				SNew(SBox).WidthOverride(330.f)
				[
					MakePanel(LogBox, Palette::MutedBorder, FMargin(0.f))
				]
			];
		}
	}
}
