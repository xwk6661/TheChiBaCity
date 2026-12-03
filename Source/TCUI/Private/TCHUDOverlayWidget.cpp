// Copyright TheChiBaCity. All Rights Reserved.

#include "TCHUDOverlayWidget.h"
#include "TCUIManagerSubsystem.h"
#include "Styling/AppStyle.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	FString FormatEntityDisplayName(const FTCEntityId& Id)
	{
		if (Id.Id == FName(TEXT("Party_Investigator")))
		{
			return TEXT("调查员");
		}
		if (Id.Id == FName(TEXT("Party_Cleric")))
		{
			return TEXT("牧师");
		}
		if (Id.Id == FName(TEXT("NPC_DockGuard_01")))
		{
			return TEXT("码头守卫队长");
		}
		if (Id.Id == FName(TEXT("NPC_DockGuard_02")))
		{
			return TEXT("高台弩手");
		}
		return Id.ToString();
	}

	TSharedRef<SWidget> MakeHPBar(float Health, float MaxHealth, const FLinearColor& FillColor, float WidthPx = 140.f, float HeightPx = 6.f)
	{
		const float Ratio = (MaxHealth > KINDA_SMALL_NUMBER) ? FMath::Clamp(Health / MaxHealth, 0.f, 1.f) : 0.f;
		const float FillWidth = FMath::Max(0.f, WidthPx * Ratio);

		return SNew(SBox)
			.WidthOverride(WidthPx)
			.HeightOverride(HeightPx)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(FLinearColor(0.08f, 0.08f, 0.11f, 0.95f))
				.Padding(FMargin(1.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SBox)
						.WidthOverride(FillWidth)
						[
							SNew(SBorder)
							.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
							.BorderBackgroundColor(FillColor)
						]
					]
				]
			];
	}
}

void STCHUDOverlayWidget::Construct(const FArguments& InArgs)
{
	UIManagerPtr = InArgs._UIManager;

	ChildSlot
	[
		SNew(SOverlay)
		.Visibility(EVisibility::SelfHitTestInvisible)

		// 1. 顶部居中：战时先攻序列条（BG3 风格）/ 战后胜负横幅
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Top)
		.Padding(FMargin(0.f, 12.f, 0.f, 0.f))
		[
			SAssignNew(TopRibbonContainer, SVerticalBox)
		]

		// 2. 右上角：紧凑任务目标卡片与核心操作引导
		+ SOverlay::Slot()
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Top)
		.Padding(FMargin(0.f, 14.f, 16.f, 0.f))
		[
			SAssignNew(ObjectiveContainer, SVerticalBox)
		]

		// 3. 左侧：BG3 风格竖排小队头像状态卡片
		+ SOverlay::Slot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Top)
		.Padding(FMargin(16.f, 16.f, 0.f, 0.f))
		[
			SAssignNew(PartyPortraitsContainer, SVerticalBox)
		]

		// 4. 底部居中：CRPG 快捷技能与动作栏（含可收折背包抽屉）
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(0.f, 0.f, 0.f, 14.f))
		[
			SAssignNew(HotbarContainer, SVerticalBox)
		]

		// 5. 右下角：可收起战况与世界日志
		+ SOverlay::Slot()
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(0.f, 0.f, 16.f, 14.f))
		[
			SAssignNew(EventLogContainer, SVerticalBox)
		]

		// 6. 右侧居中：DE/BG3 滚动叙事对话面板
		+ SOverlay::Slot()
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Center)
		.Padding(FMargin(0.f, 0.f, 20.f, 0.f))
		[
			SAssignNew(DialogueContainer, SVerticalBox)
		]

		// 7. 屏幕中央：多动词交互弹窗
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SAssignNew(VerbMenuContainer, SVerticalBox)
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

	const FLinearColor PanelBg(0.05f, 0.06f, 0.09f, 0.90f);
	const FLinearColor GoldBorder(0.68f, 0.54f, 0.28f, 0.85f);
	const FLinearColor TextGold(0.95f, 0.80f, 0.42f, 1.f);
	const FLinearColor TextCream(0.90f, 0.88f, 0.82f, 1.f);

	// ---- 1. 顶部先攻队列 / 战后胜负横幅 ----
	if (TopRibbonContainer.IsValid())
	{
		TopRibbonContainer->ClearChildren();

		if (Combat.bInCombat)
		{
			TSharedRef<SHorizontalBox> InitiativeRow = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(FMargin(0.f, 0.f, 10.f, 0.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("第 %d 轮"), Combat.Round)))
					.ColorAndOpacity(FSlateColor(TextGold))
				];

			for (const FTCCombatUnitHUDInfo& Unit : Combat.Units)
			{
				const bool bIsParty = (Unit.PlayerIndex >= 0);
				const FLinearColor CardBorder = Unit.bIsActiveTurn
					? FLinearColor(0.98f, 0.82f, 0.28f, 1.f)
					: (bIsParty ? FLinearColor(0.28f, 0.56f, 0.88f, 0.85f) : FLinearColor(0.75f, 0.24f, 0.24f, 0.85f));
				const FLinearColor FillColor = bIsParty ? FLinearColor(0.28f, 0.78f, 0.45f, 1.f) : FLinearColor(0.88f, 0.28f, 0.28f, 1.f);

				InitiativeRow->AddSlot()
				.AutoWidth()
				.Padding(FMargin(0.f, 0.f, 6.f, 0.f))
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(CardBorder)
					.Padding(FMargin(Unit.bIsActiveTurn ? 2.f : 1.f))
					[
						SNew(SBorder)
						.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
						.BorderBackgroundColor(Unit.bAlive ? FLinearColor(0.08f, 0.09f, 0.13f, 0.95f) : FLinearColor(0.04f, 0.04f, 0.05f, 0.80f))
						.Padding(FMargin(8.f, 4.f))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot()
							.AutoHeight()
							[
								SNew(STextBlock)
								.Text(FText::FromString(FString::Printf(TEXT("%s%s"),
									Unit.bIsActiveTurn ? TEXT("▶ ") : TEXT(""),
									*FormatEntityDisplayName(Unit.EntityId))))
								.ColorAndOpacity(FSlateColor(Unit.bAlive ? (Unit.bIsActiveTurn ? TextGold : TextCream) : FLinearColor(0.45f, 0.45f, 0.45f, 1.f)))
							]
							+ SVerticalBox::Slot()
							.AutoHeight()
							.Padding(FMargin(0.f, 2.f))
							[
								MakeHPBar(Unit.Health, Unit.MaxHealth, FillColor, 92.f, 4.f)
							]
							+ SVerticalBox::Slot()
							.AutoHeight()
							[
								SNew(STextBlock)
								.Text(FText::FromString(Unit.bAlive
									? FString::Printf(TEXT("HP %.0f/%.0f · AC %d"), Unit.Health, Unit.MaxHealth, Unit.ArmorClass)
									: TEXT("已阵亡")))
								.ColorAndOpacity(FSlateColor(FLinearColor(0.70f, 0.72f, 0.78f, 1.f)))
							]
						]
					]
				];
			}

			TopRibbonContainer->AddSlot()
			.AutoHeight()
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(PanelBg)
				.Padding(FMargin(12.f, 6.f))
				[
					InitiativeRow
				]
			];
		}
		else if (Combat.LastCombatOutcome >= 0)
		{
			const bool bWin = (Combat.LastCombatOutcome == 1);
			TopRibbonContainer->AddSlot()
			.AutoHeight()
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(PanelBg)
				.Padding(FMargin(14.f, 8.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(FMargin(0.f, 0.f, 12.f, 0.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(bWin ? TEXT("战斗胜利！可搜刮倒地守卫获取钥匙，前往开启码头铁门") : TEXT("战斗失利：小队已全员倒下")))
						.ColorAndOpacity(FSlateColor(bWin ? FLinearColor(0.35f, 0.95f, 0.48f, 1.f) : FLinearColor(1.0f, 0.35f, 0.35f, 1.f)))
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SButton)
						.OnClicked_Lambda([WeakMgr = UIManagerPtr]() -> FReply
						{
							if (UTCUIManagerSubsystem* M = WeakMgr.Get())
							{
								M->DismissCombatBanner();
							}
							return FReply::Handled();
						})
						[
							SNew(STextBlock).Text(FText::FromString(TEXT("关闭")))
						]
					]
				]
			];
		}
	}

	// ---- 2. 右上角：紧凑任务目标指引卡片 ----
	if (ObjectiveContainer.IsValid())
	{
		ObjectiveContainer->ClearChildren();
		ObjectiveContainer->AddSlot()
		.AutoHeight()
		[
			SNew(SBox)
			.WidthOverride(320.f)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(GoldBorder)
				.Padding(FMargin(1.f))
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(PanelBg)
					.Padding(FMargin(10.f, 8.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							SNew(STextBlock)
							.Text(FText::FromString(Combat.ObjectiveTitle.IsEmpty() ? TEXT("探索码头大门") : Combat.ObjectiveTitle))
							.ColorAndOpacity(FSlateColor(TextGold))
						]
						+ SVerticalBox::Slot()
						.AutoHeight()
						.Padding(FMargin(0.f, 3.f, 0.f, 4.f))
						[
							SNew(STextBlock)
							.Text(FText::FromString(Combat.ObjectiveHint))
							.ColorAndOpacity(FSlateColor(TextCream))
							.AutoWrapText(true)
						]
						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							SNew(STextBlock)
							.Text(FText::FromString(TEXT("操作: 左键寻路/交互 · 右键敌人开战 · WASD平移镜头 · 滚轮缩放 · 中键/QR旋转")))
							.ColorAndOpacity(FSlateColor(FLinearColor(0.58f, 0.64f, 0.72f, 1.f)))
							.AutoWrapText(true)
						]
					]
				]
			]
		];
	}

	// ---- 3. 左侧：BG3 风格小队角色竖排卡片 ----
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
			const FLinearColor AccentColor = (Unit.EntityId.Id == FName(TEXT("Party_Cleric")))
				? FLinearColor(0.92f, 0.75f, 0.25f, 1.f)
				: FLinearColor(0.28f, 0.62f, 0.96f, 1.f);
			const FLinearColor BorderColor = bIsSelected ? TextGold : AccentColor;

			const FTCEntityId UnitId = Unit.EntityId;
			PartyPortraitsContainer->AddSlot()
			.AutoHeight()
			.Padding(FMargin(0.f, 0.f, 0.f, 8.f))
			[
				SNew(SBox)
				.WidthOverride(196.f)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(BorderColor)
					.Padding(FMargin(bIsSelected ? 2.f : 1.f))
					[
						SNew(SButton)
						.ButtonColorAndOpacity(FLinearColor(0.06f, 0.08f, 0.12f, 0.94f))
						.OnClicked_Lambda([WeakMgr = UIManagerPtr, UnitId]() -> FReply
						{
							if (UTCUIManagerSubsystem* M = WeakMgr.Get())
							{
								M->OnPartyMemberSelected.Broadcast(UnitId);
							}
							return FReply::Handled();
						})
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot()
							.AutoHeight()
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot()
								.FillWidth(1.f)
								[
									SNew(STextBlock)
									.Text(FText::FromString(FString::Printf(TEXT("%s%s"),
										bIsSelected ? TEXT("★ ") : TEXT(""),
										*FormatEntityDisplayName(Unit.EntityId))))
									.ColorAndOpacity(FSlateColor(bIsSelected ? TextGold : AccentColor))
								]
								+ SHorizontalBox::Slot()
								.AutoWidth()
								[
									SNew(STextBlock)
									.Text(FText::FromString(FString::Printf(TEXT("AC %d"), Unit.ArmorClass)))
									.ColorAndOpacity(FSlateColor(FLinearColor(0.75f, 0.80f, 0.88f, 1.f)))
								]
							]
							+ SVerticalBox::Slot()
							.AutoHeight()
							.Padding(FMargin(0.f, 4.f, 0.f, 2.f))
							[
								MakeHPBar(Unit.Health, Unit.MaxHealth,
									Unit.bAlive ? FLinearColor(0.24f, 0.80f, 0.42f, 1.f) : FLinearColor(0.35f, 0.35f, 0.35f, 1.f),
									170.f, 6.f)
							]
							+ SVerticalBox::Slot()
							.AutoHeight()
							[
								SNew(STextBlock)
								.Text(FText::FromString(Unit.bAlive
									? FString::Printf(TEXT("生命 %.0f / %.0f%s"), Unit.Health, Unit.MaxHealth, bIsSelected ? TEXT(" · 操控中") : TEXT(" (点击切换)"))
									: TEXT("已倒下")))
								.ColorAndOpacity(FSlateColor(TextCream))
							]
						]
					]
				]
			];
		}
	}

	// ---- 4. 底部居中：CRPG 动作热键栏 + 背包抽屉 ----
	if (HotbarContainer.IsValid())
	{
		HotbarContainer->ClearChildren();

		if (Manager->IsInventoryDrawerOpen())
		{
			TSharedRef<SVerticalBox> InvBox = SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(FMargin(0.f, 0.f, 0.f, 4.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("队伍背包物资")))
					.ColorAndOpacity(FSlateColor(TextGold))
				];

			if (Combat.InventoryItems.Num() == 0)
			{
				InvBox->AddSlot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("（空）调查补给箱或搜刮守卫可获得物资与钥匙")))
					.ColorAndOpacity(FSlateColor(FLinearColor(0.65f, 0.68f, 0.72f, 1.f)))
				];
			}
			else
			{
				for (const FString& Item : Combat.InventoryItems)
				{
					InvBox->AddSlot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("• ") + Item))
						.ColorAndOpacity(FSlateColor(TextCream))
					];
				}
			}

			HotbarContainer->AddSlot()
			.AutoHeight()
			.HAlign(HAlign_Center)
			.Padding(FMargin(0.f, 0.f, 0.f, 8.f))
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(GoldBorder)
				.Padding(FMargin(1.f))
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(PanelBg)
					.Padding(FMargin(12.f, 8.f))
					[
						InvBox
					]
				]
			];
		}

		if (Combat.bInCombat)
		{
			HotbarContainer->AddSlot()
			.AutoHeight()
			.HAlign(HAlign_Center)
			.Padding(FMargin(0.f, 0.f, 0.f, 4.f))
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(PanelBg)
				.Padding(FMargin(10.f, 3.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("当前回合: %s  |  移动力: %.0f  |  行动点: %.0f"),
						*FormatEntityDisplayName(Combat.ActiveEntity), Combat.MovementBudgetUnits, Combat.ActionPoints)))
					.ColorAndOpacity(FSlateColor(FLinearColor(0.62f, 0.85f, 1.0f, 1.f)))
				]
			];
		}

		const bool bAiming = Manager->IsAttackTargetingMode();
		const FString AttackText = bAiming ? TEXT("瞄准中: 请点击目标 (右键取消)") : TEXT("攻击 / 开战");
		const FString StealthText = Combat.bIsCrouched ? TEXT("[已潜行] 站起 C") : TEXT("潜行 C");
		const FString InvText = FString::Printf(TEXT("背包 (%d)"), Combat.InventoryItems.Num());

		TSharedRef<SHorizontalBox> BarRow = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.Padding(FMargin(0.f, 0.f, 6.f, 0.f))
			[
				SNew(SButton)
				.ButtonColorAndOpacity(bAiming ? FLinearColor(0.95f, 0.45f, 0.20f, 1.f) : FLinearColor(0.75f, 0.24f, 0.22f, 1.f))
				.OnClicked_Lambda([WeakMgr = UIManagerPtr]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get())
					{
						M->OnAttackActionRequested.Broadcast();
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock).Text(FText::FromString(AttackText))
				]
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.Padding(FMargin(0.f, 0.f, 6.f, 0.f))
			[
				SNew(SButton)
				.ButtonColorAndOpacity(Combat.bIsCrouched ? FLinearColor(0.25f, 0.72f, 0.42f, 1.f) : FLinearColor(0.22f, 0.26f, 0.34f, 1.f))
				.OnClicked_Lambda([WeakMgr = UIManagerPtr]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get())
					{
						M->OnStealthActionRequested.Broadcast();
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock).Text(FText::FromString(StealthText))
				]
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.Padding(FMargin(0.f, 0.f, 6.f, 0.f))
			[
				SNew(SButton)
				.ButtonColorAndOpacity(Manager->IsInventoryDrawerOpen() ? FLinearColor(0.72f, 0.56f, 0.24f, 1.f) : FLinearColor(0.22f, 0.26f, 0.34f, 1.f))
				.OnClicked_Lambda([WeakMgr = UIManagerPtr]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get())
					{
						M->ToggleInventoryDrawer();
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock).Text(FText::FromString(InvText))
				]
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SButton)
				.ButtonColorAndOpacity(FLinearColor(0.22f, 0.26f, 0.34f, 1.f))
				.OnClicked_Lambda([WeakMgr = UIManagerPtr]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get())
					{
						M->OnFocusCameraRequested.Broadcast();
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock).Text(FText::FromString(TEXT("镜头回中 F")))
				]
			];

		if (Combat.bInCombat)
		{
			BarRow->AddSlot()
			.AutoWidth()
			.Padding(FMargin(8.f, 0.f, 0.f, 0.f))
			[
				SNew(SButton)
				.ButtonColorAndOpacity(FLinearColor(0.85f, 0.65f, 0.22f, 1.f))
				.OnClicked_Lambda([WeakMgr = UIManagerPtr]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get())
					{
						M->OnEndTurnRequested.Broadcast();
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock).Text(FText::FromString(TEXT("结束回合 [Space]")))
				]
			];
		}

		HotbarContainer->AddSlot()
		.AutoHeight()
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(GoldBorder)
			.Padding(FMargin(1.f))
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(PanelBg)
				.Padding(FMargin(8.f, 6.f))
				[
					BarRow
				]
			]
		];
	}

	// ---- 5. 屏幕中央：多动词交互菜单 ----
	if (VerbMenuContainer.IsValid())
	{
		VerbMenuContainer->ClearChildren();
		if (Manager->IsVerbMenuOpen())
		{
			TSharedRef<SVerticalBox> MenuBox = SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(FMargin(0.f, 0.f, 0.f, 6.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("交互：%s（按 1-3 或点击选择）"), *Manager->GetVerbMenuTitle().ToString())))
					.ColorAndOpacity(FSlateColor(TextGold))
				];

			const TArray<FTCAffordanceOption>& Options = Manager->GetVerbMenuOptions();
			for (int32 Idx = 0; Idx < Options.Num(); ++Idx)
			{
				const FTCAffordanceOption& Opt = Options[Idx];
				FString OptText = FString::Printf(TEXT("[%d] %s"), Idx + 1, *Opt.DisplayLabel.ToString());
				if (Opt.SkillTag.IsValid() && Opt.DC > 0)
				{
					OptText += FString::Printf(TEXT(" (%s DC %d)"), *Opt.SkillTag.GetTagName().ToString(), Opt.DC);
				}
				if (!Opt.bEnabled && !Opt.DisabledReason.IsEmpty())
				{
					OptText += FString::Printf(TEXT(" - %s"), *Opt.DisabledReason.ToString());
				}

				MenuBox->AddSlot()
				.AutoHeight()
				.Padding(FMargin(0.f, 2.f))
				[
					SNew(SButton)
					.IsEnabled(Opt.bEnabled)
					.OnClicked_Lambda([WeakMgr = UIManagerPtr, Idx]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get())
						{
							M->SelectVerbOption(Idx);
						}
						return FReply::Handled();
					})
					[
						SNew(STextBlock)
						.Text(FText::FromString(OptText))
						.ColorAndOpacity(FSlateColor(Opt.bEnabled ? TextCream : FLinearColor(0.55f, 0.55f, 0.55f, 1.f)))
					]
				];
			}

			MenuBox->AddSlot()
			.AutoHeight()
			.Padding(FMargin(0.f, 6.f, 0.f, 0.f))
			[
				SNew(SButton)
				.OnClicked_Lambda([WeakMgr = UIManagerPtr]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get())
					{
						M->CloseVerbMenu();
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock).Text(FText::FromString(TEXT("取消")))
				]
			];

			VerbMenuContainer->AddSlot()
			.AutoHeight()
			[
				SNew(SBox)
				.MinDesiredWidth(320.f)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(GoldBorder)
					.Padding(FMargin(1.f))
					[
						SNew(SBorder)
						.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
						.BorderBackgroundColor(PanelBg)
						.Padding(FMargin(12.f))
						[
							MenuBox
						]
					]
				]
			];
		}
	}

	// ---- 6. 右侧：DE/BG3 滚动对话面板 ----
	if (DialogueContainer.IsValid())
	{
		DialogueContainer->ClearChildren();

		if (DialogueView.bIsActive)
		{
			TSharedRef<SScrollBox> HistoryBox = SNew(SScrollBox);
			for (const FTCDialogueLine& Line : DialogueView.History)
			{
				const FLinearColor LineColor = Line.bIsPassive
					? FLinearColor(0.52f, 0.74f, 1.0f, 1.f)
					: TextCream;
				const FString Prefix = Line.bIsPassive ? TEXT("[内心旁白] ") : TEXT("");
				const FString Formatted = FString::Printf(TEXT("%s%s：%s"),
					*Prefix, *Line.SpeakerName.ToString(), *Line.LineText.ToString());

				HistoryBox->AddSlot()
				.Padding(FMargin(0.f, 3.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(Formatted))
					.ColorAndOpacity(FSlateColor(LineColor))
					.AutoWrapText(true)
				];
			}

			TSharedRef<SVerticalBox> PanelContent = SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(FMargin(0.f, 0.f, 0.f, 6.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("对话：%s"), *DialogueView.SpeakerName.ToString())))
					.ColorAndOpacity(FSlateColor(TextGold))
				]
				+ SVerticalBox::Slot()
				.MaxHeight(240.f)
				.Padding(FMargin(0.f, 0.f, 0.f, 8.f))
				[
					HistoryBox
				];

			if (DialogueView.bHasLastRoll)
			{
				const FTCRollResult& Roll = DialogueView.LastRoll;
				const FString RollBanner = FString::Printf(
					TEXT("掷骰：1d20(%d) %+d %s= %d vs DC %d → %s"),
					Roll.ChosenDie,
					Roll.TotalBonus,
					Roll.BonusDieTotal > 0 ? *FString::Printf(TEXT("+ 辅助(%+d) "), Roll.BonusDieTotal) : TEXT(""),
					Roll.FinalTotal,
					Roll.DC,
					Roll.bSuccess ? TEXT("成功") : TEXT("失败"));

				PanelContent->AddSlot()
				.AutoHeight()
				.Padding(FMargin(0.f, 0.f, 0.f, 6.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(RollBanner))
					.ColorAndOpacity(FSlateColor(Roll.bSuccess ? FLinearColor(0.35f, 0.95f, 0.48f, 1.f) : FLinearColor(1.0f, 0.35f, 0.35f, 1.f)))
					.AutoWrapText(true)
				];
			}

			PanelContent->AddSlot()
			.AutoHeight()
			.Padding(FMargin(0.f, 0.f, 0.f, 6.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(FMargin(0.f, 0.f, 6.f, 0.f))
				[
					SNew(SButton)
					.ButtonColorAndOpacity(DialogueView.bHelpActive ? FLinearColor(0.25f, 0.78f, 0.35f, 1.f) : FLinearColor(0.22f, 0.26f, 0.34f, 1.f))
					.OnClicked_Lambda([WeakMgr = UIManagerPtr]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get())
						{
							M->OnDialogueAssistToggled.Broadcast(FName(TEXT("Help")));
						}
						return FReply::Handled();
					})
					[
						SNew(STextBlock).Text(FText::FromString(DialogueView.bHelpActive ? TEXT("[已开] 协助 Help(优势)") : TEXT("协助 Help(优势)")))
					]
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SButton)
					.ButtonColorAndOpacity(DialogueView.bGuidanceActive ? FLinearColor(0.25f, 0.78f, 0.35f, 1.f) : FLinearColor(0.22f, 0.26f, 0.34f, 1.f))
					.OnClicked_Lambda([WeakMgr = UIManagerPtr]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get())
						{
							M->OnDialogueAssistToggled.Broadcast(FName(TEXT("Guidance")));
						}
						return FReply::Handled();
					})
					[
						SNew(STextBlock).Text(FText::FromString(DialogueView.bGuidanceActive ? TEXT("[已开] 神导术(+1d4)") : TEXT("神导术(+1d4)")))
					]
				]
			];

			if (DialogueView.Choices.Num() == 0)
			{
				PanelContent->AddSlot()
				.AutoHeight()
				[
					SNew(SButton)
					.OnClicked_Lambda([WeakMgr = UIManagerPtr]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get())
						{
							M->OnDialogueContinued.Broadcast();
						}
						return FReply::Handled();
					})
					[
						SNew(STextBlock).Text(FText::FromString(TEXT("[继续 · Space]")))
					]
				];
			}
			else
			{
				for (int32 DisplayIdx = 0; DisplayIdx < DialogueView.Choices.Num(); ++DisplayIdx)
				{
					const FTCDialogueChoiceVM& Choice = DialogueView.Choices[DisplayIdx];
					FString Label = FString::Printf(TEXT("[%d] %s"), DisplayIdx + 1, *Choice.DisplayText.ToString());
					if (Choice.bIsSkillCheck)
					{
						const TCHAR* TypeTag = Choice.bIsRedCheck ? TEXT("红检定") : TEXT("白检定");
						TArray<FString> ModParts;
						for (const FTCModifierBreakdown& Mod : Choice.Breakdown)
						{
							ModParts.Add(FString::Printf(TEXT("%s(%+d)"), *Mod.SourceLabel.ToString(), Mod.DeltaValue));
						}
						const FString ModStr = ModParts.Num() > 0 ? FString::Printf(TEXT(" · %s"), *FString::Join(ModParts, TEXT(" "))) : TEXT("");
						Label = FString::Printf(TEXT("[%d] [%s %s DC%d · %.0f%%%s] %s"),
							DisplayIdx + 1,
							TypeTag,
							*Choice.SkillId.ToString(),
							Choice.DC,
							Choice.SuccessChancePct,
							*ModStr,
							*Choice.DisplayText.ToString());
					}

					const FLinearColor BtnColor = Choice.bIsLocked
						? FLinearColor(0.55f, 0.55f, 0.55f, 1.f)
						: (Choice.bIsRedCheck ? FLinearColor(1.0f, 0.52f, 0.45f, 1.f) : TextCream);

					const int32 ChoiceIdx = Choice.ChoiceIndex;
					PanelContent->AddSlot()
					.AutoHeight()
					.Padding(FMargin(0.f, 2.f))
					[
						SNew(SButton)
						.IsEnabled(!Choice.bIsLocked)
						.OnClicked_Lambda([WeakMgr = UIManagerPtr, ChoiceIdx]() -> FReply
						{
							if (UTCUIManagerSubsystem* M = WeakMgr.Get())
							{
								M->OnDialogueChoiceSelected.Broadcast(ChoiceIdx);
							}
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Text(FText::FromString(Label))
							.ColorAndOpacity(FSlateColor(BtnColor))
							.AutoWrapText(true)
						]
					];

					if (Choice.bIsLocked && !Choice.LockReason.IsEmpty())
					{
						PanelContent->AddSlot()
						.AutoHeight()
						.Padding(FMargin(14.f, 0.f, 0.f, 3.f))
						[
							SNew(STextBlock)
							.Text(Choice.LockReason)
							.ColorAndOpacity(FSlateColor(FLinearColor(0.85f, 0.58f, 0.45f, 1.f)))
							.AutoWrapText(true)
						];
					}
				}
			}

			DialogueContainer->AddSlot()
			.AutoHeight()
			[
				SNew(SBox)
				.WidthOverride(460.f)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(GoldBorder)
					.Padding(FMargin(1.f))
					[
						SNew(SBorder)
						.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
						.BorderBackgroundColor(PanelBg)
						.Padding(FMargin(14.f))
						[
							PanelContent
						]
					]
				]
			];
		}
	}

	// ---- 7. 右下角：可折叠战况与世界日志 ----
	if (EventLogContainer.IsValid())
	{
		EventLogContainer->ClearChildren();
		const TArray<FString>& Logs = Manager->GetRecentEventLogs();
		const bool bCollapsed = Manager->IsCombatLogCollapsed();

		TSharedRef<SVerticalBox> LogBox = SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.FillWidth(1.f)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("战况与日志 (%d)"), Logs.Num())))
					.ColorAndOpacity(FSlateColor(TextGold))
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SButton)
					.OnClicked_Lambda([WeakMgr = UIManagerPtr]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get())
						{
							M->ToggleCombatLog();
						}
						return FReply::Handled();
					})
					[
						SNew(STextBlock).Text(FText::FromString(bCollapsed ? TEXT("展开") : TEXT("收起")))
					]
				]
			];

		if (!bCollapsed)
		{
			for (const FString& Entry : Logs)
			{
				const FLinearColor EntryColor = Entry.Contains(TEXT("[命中]"))
					? FLinearColor(0.95f, 0.78f, 0.40f, 1.f)
					: (Entry.Contains(TEXT("[阵亡]"))
						? FLinearColor(0.95f, 0.42f, 0.42f, 1.f)
						: FLinearColor(0.75f, 0.85f, 0.78f, 1.f));
				LogBox->AddSlot()
				.AutoHeight()
				.Padding(FMargin(0.f, 2.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(Entry))
					.ColorAndOpacity(FSlateColor(EntryColor))
					.AutoWrapText(true)
				];
			}
		}

		EventLogContainer->AddSlot()
		.AutoHeight()
		[
			SNew(SBox)
			.WidthOverride(360.f)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(PanelBg)
				.Padding(FMargin(10.f, 6.f))
				[
					LogBox
				]
			]
		];
	}
}
