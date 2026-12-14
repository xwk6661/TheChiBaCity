// Copyright TheChiBaCity. All Rights Reserved.

#include "TCHUDOverlayWidget.h"
#include "TCUIManagerSubsystem.h"
#include "TCUIStyle.h"
#include "TCRevealBox.h"
#include "TCCombatActionCatalog.h"
#include "TCInventoryPanel.h"
#include "TCCharacterSheetPanel.h"
#include "TCQuestJournalPanel.h"
#include "TCLootPanel.h"
#include "TCPauseMenuPanel.h"
#include "TCUnitInspectPanel.h"
#include "TCLevelCompletePanel.h"
#include "TCDefeatPanel.h"
#include "TCCharacterCreationPanel.h"
#include "TCDialogueConsoleWidget.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"

using namespace TCUIStyle;

#define LOCTEXT_NAMESPACE "TCHUD"

namespace
{
	/** 选中槽的呼吸描边：Slate 每帧求值，不占游戏 Tick。 */
	float PulseAlpha(float MinAlpha, float MaxAlpha, float Speed)
	{
		const double Now = FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetCurrentTime() : 0.0;
		const float Wave = 0.5f + 0.5f * FMath::Sin(static_cast<float>(Now) * Speed);
		return FMath::Lerp(MinAlpha, MaxAlpha, Wave);
	}
}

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
		.Padding(TAttribute<FMargin>::CreateLambda([this]()
		{
			const UTCUIManagerSubsystem* Manager = UIManagerPtr.Get();
			return (Manager && Manager->IsCombatActive())
				? FMargin(0.f, 0.f, 16.f, 226.f)
				: FMargin(0.f, 0.f, 16.f, 14.f);
		}))
		[
			SAssignNew(EventLogContainer, SVerticalBox)
		]

		// 6. 对话时的底部压边（只画不挡：HitTestInvisible，鼠标照旧落到选项与场景上）
		+ SOverlay::Slot()
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Bottom)
		[
			SNew(SBox)
			.HeightOverride(340.f)
			.Visibility_Lambda([this]()
			{
				const UTCUIManagerSubsystem* Manager = UIManagerPtr.Get();
				const bool bTalking = Manager && Manager->GetDialogueView().bIsActive;
				return bTalking ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
			})
			[
				SNew(SImage)
				.Image(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.ColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.55f))
			]
		]

		// 7. 底部居中：电影化对话控制台（1340 宽，现代 CRPG 分栏）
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
				// 对话不算"挡世界的模态"：它自己就是可交互面板，scrim 盖上去等于把选项点死
				return (Manager && Manager->HasBlockingModal())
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
				SNew(STCRevealBox)
				.StartTimeSeconds(Manager->GetToastOpenedTimeSeconds())
				.FadeInSeconds(0.14f)
				.FadeOutSeconds(0.26f)
				.LifeSeconds(Manager->GetToastDurationSeconds())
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
					.BorderBackgroundColor_Lambda([bIsActive = Unit.bIsActiveTurn, Accent]()
					{
						return FSlateColor(bIsActive
							? Palette::GoldTitle.CopyWithNewOpacity(PulseAlpha(0.55f, 1.f, 3.2f))
							: Accent);
					})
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
								.Font(Font(10, true, 20))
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
									: (Unit.bDowned ? TEXT("濒死 · 待救") : TEXT("已阵亡"))))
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
		// 全灭时由失败结算卡统一呈现，不再叠加顶部"战斗失利"横幅（避免同义重复遮挡）
		else if (Combat.LastCombatOutcome >= 0
			&& !(Combat.LastCombatOutcome == 0 && TopModal == ETCModalType::Defeat))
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

		if (!Combat.bInCombat && !bDialogueActive && !bBlockingModalOpen)
		{
			MenuStrip->AddSlot().AutoWidth().Padding(FMargin(5.f, 0.f, 5.f, 0.f))
			[
				MakeButton(
					FString::Printf(TEXT("短休 %d/%d [G]"), Combat.ShortRestCharges, Combat.MaxShortRestCharges),
					Combat.ShortRestCharges > 0 ? Palette::PanelCard : Palette::PanelInset,
					Combat.ShortRestCharges > 0 ? Palette::Success : Palette::TextDim,
					[WeakMgr = UIManagerPtr]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->RequestShortRest();
						return FReply::Handled();
					},
					Combat.ShortRestCharges > 0, FMargin(9.f, 4.f))
			];

			MenuStrip->AddSlot().AutoWidth().Padding(FMargin(5.f, 0.f, 5.f, 0.f))
			[
				MakeButton(
					TEXT("长休 [H]"),
					Palette::PanelCard, Palette::GoldTitle,
					[WeakMgr = UIManagerPtr]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->RequestLongRest();
						return FReply::Handled();
					},
					true, FMargin(9.f, 4.f))
			];
		}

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
						SNew(SBox).WidthOverride(30.f).HeightOverride(30.f)
						[
							SNew(SBorder)
							.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
							.BorderBackgroundColor(bIsSelected ? Palette::Gold : Palette::Hairline)
							.Padding(FMargin(1.f))
							[
								SNew(SBorder)
								.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
								.BorderBackgroundColor(FLinearColor(Accent.R * 0.28f, Accent.G * 0.28f, Accent.B * 0.28f, 1.f))
								.HAlign(HAlign_Center).VAlign(VAlign_Center)
								[
									SNew(STextBlock)
									.Text(FText::FromString(GetEntityBadgeChar(Unit.EntityId)))
									.ColorAndOpacity(FSlateColor(bIsSelected ? Palette::GoldTitle : Palette::TextBody))
									.Font(Font(13, true))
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
							.Text(FText::FromString(Unit.DisplayName))
							.ColorAndOpacity(FSlateColor(bIsSelected ? Palette::GoldTitle : Palette::TextBody))
							.Font(Font(12, true, 20))
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock)
							.Text(FText::FromString(Unit.bAlive
								? FString::Printf(TEXT("%.0f / %.0f%s"), Unit.Health, Unit.MaxHealth,
									Unit.TempHealth > 0.f ? *FString::Printf(TEXT(" (+%.0f)"), Unit.TempHealth) : TEXT(""))
								: (Unit.bDowned ? TEXT("濒死 · 待救") : TEXT("已倒下"))))
							.ColorAndOpacity(FSlateColor(Palette::TextMuted))
							.Font(Font(10))
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock)
							.Text(FText::FromString(Unit.XPToNextLevel > 0
								? FString::Printf(TEXT("Lv.%d · XP %d/%d"), Unit.Level, Unit.XPIntoLevel, Unit.XPIntoLevel + Unit.XPToNextLevel)
								: FString::Printf(TEXT("Lv.%d · 满级"), Unit.Level)))
							.ColorAndOpacity(FSlateColor(Palette::GoldTitle.CopyWithNewOpacity(0.72f)))
							.Font(Font(9, false, 30))
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						MakePill(FString::Printf(TEXT("AC %d"), Unit.ArmorClass), Palette::PanelInset, Palette::TextMuted)
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 5.f, 0.f, 2.f))
				[
					MakeHPBar(Unit.Health, Unit.MaxHealth,
						Unit.bAlive ? Palette::Success : FLinearColor(0.35f, 0.35f, 0.35f, 1.f), 202.f, 4.f)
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
					.Font(Font(10, false, 20))
				];
			}

			if (Unit.ActiveConditions.Num() > 0)
			{
				TSharedRef<SHorizontalBox> CondRow = SNew(SHorizontalBox);
				for (int32 c = 0; c < FMath::Min(3, Unit.ActiveConditions.Num()); ++c)
				{
					const FLinearColor CondColor = Unit.ActiveConditionColors.IsValidIndex(c)
						? Unit.ActiveConditionColors[c]
						: Palette::Warning;
					CondRow->AddSlot().AutoWidth().Padding(FMargin(0.f, 0.f, 4.f, 0.f))
					[
						MakePill(Unit.ActiveConditions[c], CondColor.CopyWithNewOpacity(0.16f), CondColor)
					];
				}
				CardContent->AddSlot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))[ CondRow ];
			}

			PartyPortraitsContainer->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
			[
				SNew(SBox).WidthOverride(236.f)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(bIsSelected ? Palette::Gold : Palette::Hairline)
					.Padding(FMargin(1.f))
					[
						SNew(SBorder)
						.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
						.BorderBackgroundColor(bIsSelected ? Palette::PanelCardSelected : Palette::PanelInset)
						.Padding(FMargin(0.f))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth()
							[
								SNew(SBox).WidthOverride(3.f)
								[
									SNew(SBorder).BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
									.BorderBackgroundColor(bIsSelected ? Palette::Gold : Accent)
								]
							]
							+ SHorizontalBox::Slot().FillWidth(1.f)
							[
								SNew(SButton)
								.ButtonStyle(&GetRowButtonStyle())
								.ContentPadding(FMargin(9.f, 7.f))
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
				const FTCCombatActionDef* PrevDef = UTCCombatActionCatalog::FindActionDef(Prev.AbilityId);
				const FLinearColor PreviewAccent = PrevDef ? PrevDef->AccentColor : Palette::GoldBorder;
				TSharedRef<SHorizontalBox> PrevRow = SNew(SHorizontalBox);
				TSharedRef<SHorizontalBox> PrevDetailRow = SNew(SHorizontalBox);
				bool bHasPrevDetail = false;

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
						MakePill(Prev.ActionTitle.ToString(), PreviewAccent.CopyWithNewOpacity(0.34f), Palette::GoldTitle)
					];
					PrevRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 8.f, 0.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString::Printf(TEXT("→ %s"), *TargetLabel)))
						.ColorAndOpacity(FSlateColor(Palette::TextBody))
					];

					if (Prev.bExecutable)
					{
						const FLinearColor RollColor = Prev.HitChancePct >= 65
							? Palette::Success
							: (Prev.HitChancePct >= 45 ? Palette::Warning : Palette::Danger);
						// 攻击类显示"命中%"，豁免类显示"豁免 DC / 生效%"或"范围效果"（避免炸弹出现"命中 0%"）
						FString MainRollLabel;
						FLinearColor MainRollColor = RollColor;
						if (Prev.bIsSavingThrow)
						{
							if (Prev.SaveDC > 0)
							{
								MainRollLabel = FString::Printf(TEXT("豁免 DC %d · 生效 %d%%"), Prev.SaveDC, Prev.HitChancePct);
							}
							else
							{
								MainRollLabel = TEXT("范围效果");
								MainRollColor = Palette::TextMuted;
							}
						}
						else
						{
							MainRollLabel = FString::Printf(TEXT("命中 %d%%"), Prev.HitChancePct);
						}
						PrevRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
						[
							MakePill(MainRollLabel, Palette::PanelCard, MainRollColor)
						];

						if (Prev.AdvantageMode != ETCAdvantageMode::Normal)
						{
							PrevDetailRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
							[
								MakePill(Prev.AdvantageMode == ETCAdvantageMode::Advantage ? TEXT("优势(2d20取高)") : TEXT("劣势(2d20取低)"),
									Palette::PanelInset,
									Prev.AdvantageMode == ETCAdvantageMode::Advantage ? Palette::Success : Palette::Danger)
							];
							bHasPrevDetail = true;

							// 具体来源（近身远程 / 中毒 / 回避 / 倒地…），让玩家明白优劣势从哪来
							FString ReasonLabel;
							for (const FTCModifierBreakdown& Mod : Prev.Modifiers)
							{
								const bool bMatch = (Prev.AdvantageMode == ETCAdvantageMode::Advantage)
									? Mod.bGrantsAdvantage : Mod.bGrantsDisadvantage;
								if (bMatch)
								{
									ReasonLabel = Mod.SourceLabel.ToString();
									break;
								}
							}
							if (!ReasonLabel.IsEmpty())
							{
								PrevDetailRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
								[
									MakePill(ReasonLabel, Palette::PanelInset, Palette::TextMuted)
								];
							}
						}
						if (Prev.bHighGround)
						{
							PrevDetailRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
							[
								MakePill(TEXT("高地 +2"), FLinearColor(0.14f, 0.28f, 0.18f, 0.95f), Palette::Success)
							];
							bHasPrevDetail = true;
						}
						if (Prev.CoverLevel != ETCCoverLevel::None && PrevDef && PrevDef->bIgnoreCover)
						{
							PrevDetailRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
							[
								MakePill(TEXT("无视掩体"), Palette::PanelInset, Palette::Stealth)
							];
							bHasPrevDetail = true;
						}
						else if (Prev.CoverLevel != ETCCoverLevel::None)
						{
							PrevDetailRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
							[
								MakePill(FormatCoverName(Prev.CoverLevel), Palette::PanelInset, Palette::Warning)
							];
							bHasPrevDetail = true;
						}
						if (!Prev.EffectDiceText.IsEmpty())
						{
							PrevDetailRow->AddSlot().AutoWidth().VAlign(VAlign_Center)
							[
								MakePill(FString::Printf(TEXT("%s (%d~%d)"), *Prev.EffectDiceText, Prev.MinEffect, Prev.MaxEffect),
									Palette::PanelCard, Palette::TextBody)
							];
							bHasPrevDetail = true;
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

				TSharedRef<SVerticalBox> PrevContent = SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						PrevRow
					];
				if (bHasPrevDetail)
				{
					PrevContent->AddSlot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))
					[
						PrevDetailRow
					];
				}

				HotbarContainer->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.f, 0.f, 0.f, 6.f))
				[
					MakePanel(PrevContent, Prev.bExecutable ? PreviewAccent.CopyWithNewOpacity(0.85f) : Palette::Danger, FMargin(10.f, 5.f))
				];
			}

			// 4.2 战时经济条（移动力 + 主行动 + 附赠 + 反应 + 法术位 + 专注取消）
			if (Combat.bInCombat)
			{
				// 资源片：统一高度 26 / 标签 9pt 加字距 / 数值 11pt / 左侧 2px 语义条
				auto MakeEcoChip = [](const FString& Label, const FString& Value, const FLinearColor& Color, bool bActive)
				{
					return SNew(SBox)
						.HeightOverride(26.f)
						[
							SNew(SBorder)
							.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
							.BorderBackgroundColor(Palette::HairlineSoft)
							.Padding(FMargin(1.f))
							[
								SNew(SBorder)
								.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
								.BorderBackgroundColor(Palette::PanelInset)
								[
									SNew(SHorizontalBox)
									+ SHorizontalBox::Slot().AutoWidth()
									[
										SNew(SBox).WidthOverride(2.f)
										[
											SNew(SBorder)
											.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
											.BorderBackgroundColor(bActive ? Color : Palette::Hairline)
										]
									]
									+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(8.f, 0.f, 6.f, 0.f))
									[
										SNew(STextBlock)
										.Text(FText::FromString(Label))
										.ColorAndOpacity(FSlateColor(Palette::TextDim))
										.Font(Font(9, false, 80))
									]
									+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 9.f, 0.f))
									[
										SNew(STextBlock)
										.Text(FText::FromString(Value))
										.ColorAndOpacity(FSlateColor(bActive ? Color : Palette::TextDim))
										.Font(Font(11, true, 20))
									]
								]
							]
						];
				};

				TSharedRef<SHorizontalBox> EcoRow = SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 5.f, 0.f))
					[
						MakeEcoChip(LOCTEXT("EcoMove", "移动").ToString(),
							FString::Printf(TEXT("%d/%d"), FMath::RoundToInt(Combat.MovementBudgetUnits),
								FMath::RoundToInt(Combat.MaxMovementUnits)),
							Palette::Success, Combat.MovementBudgetUnits >= 10.f)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 5.f, 0.f))
					[
						MakeEcoChip(LOCTEXT("EcoAction", "主行动").ToString(),
							Combat.ActionPoints >= 1.f ? TEXT("可用") : TEXT("已用"),
							Palette::GoldTitle, Combat.ActionPoints >= 1.f)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 5.f, 0.f))
					[
						MakeEcoChip(LOCTEXT("EcoBonus", "附赠").ToString(),
							Combat.BonusActionPoints >= 1.f ? TEXT("可用") : TEXT("已用"),
							Palette::BonusTeal, Combat.BonusActionPoints >= 1.f)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 5.f, 0.f))
					[
						MakeEcoChip(LOCTEXT("EcoReaction", "反应").ToString(),
							Combat.ReactionPoints >= 1.f ? TEXT("可用") : TEXT("已用"),
							Palette::Stealth, Combat.ReactionPoints >= 1.f)
					];

				if (Combat.MaxSpellSlotLv1 > 0)
				{
					EcoRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 5.f, 0.f))
					[
						MakeEcoChip(LOCTEXT("EcoSpell", "一环").ToString(),
							FString::Printf(TEXT("%d/%d"), Combat.SpellSlotLv1, Combat.MaxSpellSlotLv1),
							Palette::Arcane, Combat.SpellSlotLv1 > 0)
					];
				}

				if (Combat.bActiveConcentrating)
				{
					EcoRow->AddSlot().AutoWidth().VAlign(VAlign_Center)
					[
						MakeButton(TEXT("专注中 · 点击取消"), FLinearColor(0.30f, 0.22f, 0.07f, 0.95f), Palette::Warning,
							[WeakMgr = UIManagerPtr, ActiveId = Combat.ActiveEntity]() -> FReply
							{
								if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->OnCancelConcentrationRequested.Broadcast(ActiveId);
								return FReply::Handled();
							},
							true, FMargin(8.f, 3.f))
					];
				}

				if (!Combat.SelectedCombatAbilityId.IsNone())
				{
					EcoRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(6.f, 0.f, 0.f, 0.f))
					[
						MakePill(LOCTEXT("Aiming", "瞄准中 · 左键释放 / 右键取消").ToString(),
							Palette::Danger, FLinearColor(1.f, 0.88f, 0.88f))
					];
				}

				// 竖分隔：左边是"资源"，右边是"操作"
				EcoRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(10.f, 0.f, 10.f, 0.f))
				[
					SNew(SBox).WidthOverride(1.f).HeightOverride(20.f)
					[
						SNew(SBorder)
						.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
						.BorderBackgroundColor(Palette::Hairline)
					]
				];

				EcoRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 5.f, 0.f))
				[
					MakeGhostButton(Combat.bIsCrouched ? TEXT("起身  C") : TEXT("潜行  C"),
						[WeakMgr = UIManagerPtr]() -> FReply
						{
							if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->OnStealthActionRequested.Broadcast();
							return FReply::Handled();
						},
						true, FMargin(9.f, 4.f))
				];

				EcoRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 5.f, 0.f))
				[
					MakeGhostButton(TEXT("回中  F"),
						[WeakMgr = UIManagerPtr]() -> FReply
						{
							if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->OnFocusCameraRequested.Broadcast();
							return FReply::Handled();
						},
						true, FMargin(9.f, 4.f))
				];

				EcoRow->AddSlot().AutoWidth().VAlign(VAlign_Center)
				[
					MakeButton(TEXT("结束回合  Space"),
						FLinearColor(0.36f, 0.25f, 0.08f, 1.f), Palette::GoldTitle,
						[WeakMgr = UIManagerPtr]() -> FReply
						{
							if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->OnEndTurnRequested.Broadcast();
							return FReply::Handled();
						},
						true, FMargin(12.f, 4.f))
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
					// 非战时允许：GAS 攻击可直接进战，消耗品/治疗由动作表显式放行。
					bAvailable = Act.bAllowOutOfCombat || Act.ExecutionKind == ETCAbilityExecutionKind::GasAttack;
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
				const FLinearColor IconAccent = bAvailable ? Act.AccentColor : Palette::TextDim;

				BarRow->AddSlot().AutoWidth().Padding(FMargin(0.f, 0.f, 5.f, 0.f))
				[
					SNew(SBox).WidthOverride(112.f).HeightOverride(58.f)
					[
						SNew(SBorder)
						.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
						.BorderBackgroundColor_Lambda([bTargeted, bAvailable, Accent = Act.AccentColor]() -> FSlateColor
						{
							if (bTargeted)
							{
								FLinearColor Gold = Palette::Gold;
								Gold.A = PulseAlpha(0.55f, 1.f, 4.2f);
								return FSlateColor(Gold);
							}
							return FSlateColor(bAvailable ? Accent.CopyWithNewOpacity(0.72f) : Palette::HairlineSoft);
						})
						.Padding(FMargin(1.f))
						[
							SNew(SButton)
							.ButtonStyle(&GetRowButtonStyle())
							.ButtonColorAndOpacity(SlotTint)
							.ContentPadding(FMargin(6.f, 5.f))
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
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(SHorizontalBox)
									+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 6.f, 0.f))
									[
										SNew(SBox).WidthOverride(28.f).HeightOverride(28.f)
										[
											SNew(SOverlay)
											+ SOverlay::Slot()
											[
												MakeIconBadge(Act.IconBadge, IconAccent, 28.f, bTargeted)
											]
											+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top)
											[
												SNew(SBox).WidthOverride(13.f).HeightOverride(12.f)
												[
													SNew(SBorder)
													.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
													.BorderBackgroundColor(Palette::Void.CopyWithNewOpacity(0.94f))
													.HAlign(HAlign_Center)
													.VAlign(VAlign_Center)
													[
														SNew(STextBlock)
														.Text(FText::FromString(FString::FromInt(SlotIdx < 9 ? SlotIdx + 1 : 0)))
														.ColorAndOpacity(FSlateColor(bTargeted ? Palette::GoldTitle : Palette::TextMuted))
														.Font(Font(8, true))
													]
												]
											]
										]
									]
									+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
									[
										SNew(STextBlock)
										.Text(Act.DisplayName)
										.ColorAndOpacity(FSlateColor(bTargeted ? Palette::GoldTitle
											: (bAvailable ? Palette::TextBody : Palette::TextDim)))
										.Font(Font(Act.DisplayName.ToString().Len() > 4 ? 9 : 10, true, 10))
										.AutoWrapText(true)
									]
								]
								+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))
								[
									SNew(SHorizontalBox)
									+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
									[
										SNew(STextBlock)
										.Text(FText::FromString(CostBadge))
										.ColorAndOpacity(FSlateColor(bAvailable ? Act.AccentColor : Palette::TextDim))
										.Font(Font(9, true, 30))
									]
									+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(5.f, 0.f))
									[
										SNew(SBox).WidthOverride(1.f).HeightOverride(9.f)
										[
											SNew(SBorder)
											.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
											.BorderBackgroundColor(bAvailable ? Palette::Hairline : Palette::HairlineSoft)
										]
									]
									+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
									[
										SNew(STextBlock)
										.Text(FText::FromString(Act.DamageOrEffectText))
										.ColorAndOpacity(FSlateColor(bAvailable ? Palette::TextMuted : Palette::TextDim))
										.Font(Font(9))
										.AutoWrapText(false)
									]
								]
							]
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
			case ETCModalType::Defeat:
				ActiveModalWidget = SNew(STCDefeatPanel).UIManager(Manager);
				break;
			case ETCModalType::CharacterCreation:
				ActiveModalWidget = SNew(STCCharacterCreationPanel).UIManager(Manager);
				break;
			default:
				break;
			}

			if (ActiveModalWidget.IsValid())
			{
				const double ModalOpenedAt = Manager->GetModalOpenedTimeSeconds();
				ModalContainer->SetVisibility(EVisibility::Visible);
				ModalContainer->AddSlot().FillHeight(1.f)
				[
					SNew(STCRevealBox)
					.StartTimeSeconds(ModalOpenedAt)
					.FadeInSeconds(0.12f)
					[
						SNew(SBorder)
						.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
						.BorderBackgroundColor(Palette::Scrim)
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						[
							SNew(STCRevealBox)
							.StartTimeSeconds(ModalOpenedAt)
							.FadeInSeconds(0.18f)
							.StartScale(0.985f)
							[
								ActiveModalWidget.ToSharedRef()
							]
						]
					]
				];
			}
		}
		else
		{
			ModalContainer->SetVisibility(EVisibility::Collapsed);
		}
	}

	// ---- 7. 对话控制台（贴底 1340 宽，现代 CRPG 分栏布局） ----
	if (DialogueContainer.IsValid())
	{
		DialogueContainer->ClearChildren();

		if (bDialogueActive)
		{
			DialogueContainer->AddSlot().AutoHeight()
			[
				SNew(STCDialogueConsoleWidget).UIManager(UIManagerPtr)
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
					if (Idx > StartIdx)
					{
						LogBox->AddSlot().AutoHeight().Padding(FMargin(10.f, 0.f, 10.f, 0.f))
						[
							MakeRule(Palette::HairlineSoft)
						];
					}
					LogBox->AddSlot().AutoHeight().Padding(FMargin(10.f, 6.f, 10.f, 6.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(Logs[Idx]))
						.ColorAndOpacity(FSlateColor(Palette::TextBody.CopyWithNewOpacity(0.88f)))
						.Font(Font(11))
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
