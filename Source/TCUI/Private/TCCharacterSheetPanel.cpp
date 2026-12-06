// Copyright TheChiBaCity. All Rights Reserved.

#include "TCCharacterSheetPanel.h"
#include "TCUIManagerSubsystem.h"
#include "TCUIStyle.h"
#include "TCDnDRuleLibrary.h"
#include "Styling/AppStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Text/STextBlock.h"

void STCCharacterSheetPanel::Construct(const FArguments& InArgs)
{
	TWeakObjectPtr<UTCUIManagerSubsystem> WeakMgr = InArgs._UIManager;
	UTCUIManagerSubsystem* Manager = WeakMgr.Get();
	if (!Manager)
	{
		return;
	}

	const FTCCharacterSheetView View = Manager->BuildCharacterSheetView();
	const int32 ActiveTab = Manager->GetCharacterSheetTab();

	// 顶部角色切换 + 关闭
	TSharedRef<SHorizontalBox> TopRight = SNew(SHorizontalBox);
	for (const FTCEntityId& MemberId : View.PartyMembers)
	{
		const bool bCur = (MemberId == View.EntityId);
		TopRight->AddSlot()
			.AutoWidth()
			.Padding(FMargin(0.f, 0.f, 6.f, 0.f))
			[
				TCUIStyle::MakeButton(TCUIStyle::FormatEntityDisplayName(MemberId),
					bCur ? TCUIStyle::Palette::GoldBadge : TCUIStyle::Palette::PanelCard,
					bCur ? TCUIStyle::Palette::GoldTitle : TCUIStyle::Palette::TextMuted,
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
			TCUIStyle::MakeButton(TEXT("关闭 [K / Esc]"), TCUIStyle::Palette::PanelCard, TCUIStyle::Palette::TextMuted,
				[WeakMgr]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get())
					{
						M->CloseModal(ETCModalType::CharacterSheet);
					}
					return FReply::Handled();
				},
				true, FMargin(10.f, 4.f))
		];

	// 左列：档案概要 + 六维属性网格 + 战斗核心数值 + 状态列表
	TSharedRef<SVerticalBox> LeftCol = SNew(SVerticalBox)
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
					.Text(FText::FromString(FString::Printf(TEXT("%s · Lv.%d %s"), *View.DisplayName, View.Level, *View.ClassName)))
					.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::GoldTitle))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 2.f, 0.f, 6.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("背景：%s"), *View.BackgroundName)))
					.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::Stealth))
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(View.Summary))
					.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::TextMuted))
					.AutoWrapText(true)
				]
			]
		];

	// 六维属性（两行三列）
	struct FAbilityBoxData { const TCHAR* Name; int32 Score; };
	const FAbilityBoxData Abilities[6] = {
		{ TEXT("力量 STR"), View.Strength },
		{ TEXT("敏捷 DEX"), View.Dexterity },
		{ TEXT("体质 CON"), View.Constitution },
		{ TEXT("智力 INT"), View.Intelligence },
		{ TEXT("感知 WIS"), View.Wisdom },
		{ TEXT("魅力 CHA"), View.Charisma }
	};

	for (int32 Row = 0; Row < 2; ++Row)
	{
		TSharedRef<SHorizontalBox> StatRow = SNew(SHorizontalBox);
		for (int32 Col = 0; Col < 3; ++Col)
		{
			const FAbilityBoxData& Ab = Abilities[Row * 3 + Col];
			const int32 Mod = UTCDnDRuleLibrary::GetAbilityModifier(Ab.Score);
			StatRow->AddSlot()
				.FillWidth(1.f)
				.Padding(FMargin(Col == 0 ? 0.f : 4.f, 0.f, 0.f, 0.f))
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(TCUIStyle::Palette::MutedBorder)
					.Padding(FMargin(1.f))
					[
						SNew(SBorder)
						.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
						.BorderBackgroundColor(TCUIStyle::Palette::PanelCard)
						.Padding(FMargin(8.f, 6.f))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
							[
								SNew(STextBlock)
								.Text(FText::FromString(Ab.Name))
								.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::TextDim))
							]
							+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.f, 2.f))
							[
								SNew(STextBlock)
								.Text(FText::FromString(FString::Printf(TEXT("%d (%+d)"), Ab.Score, Mod)))
								.ColorAndOpacity(FSlateColor(Mod > 0 ? TCUIStyle::Palette::GoldTitle : TCUIStyle::Palette::TextBody))
							]
						]
					]
				];
		}
		LeftCol->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))[ StatRow ];
	}

	// 核心战斗数值与 AC 拆解
	TSharedRef<SVerticalBox> VitalsBox = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock)
			.Text(FText::FromString(FString::Printf(
				TEXT("生命：%.0f/%.0f%s   ·   熟练加值：+%d"),
				View.Health, View.MaxHealth,
				View.TempHealth > 0.f ? *FString::Printf(TEXT(" (+%.0f临时)"), View.TempHealth) : TEXT(""),
				View.ProficiencyBonus)))
			.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::TextBody))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(FString::Printf(
				TEXT("护甲 AC：%d   ·   先攻：%+d   ·   移动：%dft"),
				View.ArmorClass, View.InitiativeBonus, View.SpeedFt)))
			.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::GoldTitle))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(FString::Printf(TEXT("武器：%s"), *View.WeaponSummary)))
			.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::TextMuted))
		];

	if (View.MaxSpellSlotLv1 > 0)
	{
		VitalsBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(FString::Printf(TEXT("一环法术位：%d / %d"), View.SpellSlotLv1, View.MaxSpellSlotLv1)))
			.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::Arcane))
		];
	}

	FString ACSources;
	for (const FTCModifierBreakdown& B : View.ACBreakdown)
	{
		if (!ACSources.IsEmpty()) ACSources += TEXT(" + ");
		ACSources += FString::Printf(TEXT("%s(%d)"), *B.SourceLabel.ToString(), B.DeltaValue);
	}
	if (!ACSources.IsEmpty())
	{
		VitalsBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(FString::Printf(TEXT("AC 构成：%s"), *ACSources)))
			.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::TextDim))
			.AutoWrapText(true)
		];
	}

	LeftCol->AddSlot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 8.f))
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
		.BorderBackgroundColor(TCUIStyle::Palette::PanelInset)
		.Padding(FMargin(10.f, 8.f))
		[
			VitalsBox
		]
	];

	// 活跃状态效果
	TSharedRef<SVerticalBox> EffectsBox = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 4.f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("当前状态效果")))
			.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::GoldTitle))
		];

	if (View.ActiveEffects.Num() == 0)
	{
		EffectsBox->AddSlot().AutoHeight()
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("无活跃减益或法术状态")))
			.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::TextDim))
		];
	}
	else
	{
		for (const FTCActiveEffectVM& Eff : View.ActiveEffects)
		{
			EffectsBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 2.f, 0.f, 0.f))
			[
				TCUIStyle::MakePill(
					FString::Printf(TEXT("%s · 剩 %d 轮%s"),
						*Eff.DisplayName, Eff.RemainingRounds, Eff.bIsConcentration ? TEXT(" [专注]") : TEXT("")),
					TCUIStyle::Palette::PanelCard,
					Eff.bIsConcentration ? TCUIStyle::Palette::Warning : TCUIStyle::Palette::TextBody)
			];
		}
	}
	LeftCol->AddSlot().AutoHeight()[ EffectsBox ];

	// 右列：选项卡（0 = 18 项技能与 DE 内心声音，1 = 战斗动作与法术）
	TSharedRef<SHorizontalBox> TabBar = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0.f, 0.f, 6.f, 0.f))
		[
			TCUIStyle::MakeButton(TEXT("18 项 D&D 技能与内心声线"),
				ActiveTab == 0 ? TCUIStyle::Palette::GoldBadge : TCUIStyle::Palette::PanelCard,
				ActiveTab == 0 ? TCUIStyle::Palette::GoldTitle : TCUIStyle::Palette::TextMuted,
				[WeakMgr]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->SetCharacterSheetTab(0);
					return FReply::Handled();
				},
				true, FMargin(12.f, 5.f))
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			TCUIStyle::MakeButton(TEXT("战斗技能与法术书"),
				ActiveTab == 1 ? TCUIStyle::Palette::GoldBadge : TCUIStyle::Palette::PanelCard,
				ActiveTab == 1 ? TCUIStyle::Palette::GoldTitle : TCUIStyle::Palette::TextMuted,
				[WeakMgr]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->SetCharacterSheetTab(1);
					return FReply::Handled();
				},
				true, FMargin(12.f, 5.f))
		];

	TSharedRef<SScrollBox> RightScroll = SNew(SScrollBox);
	if (ActiveTab == 0)
	{
		for (const FTCSkillEntryVM& Skill : View.Skills)
		{
			RightScroll->AddSlot().Padding(FMargin(0.f, 0.f, 0.f, 4.f))
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(Skill.bProficient ? FLinearColor(0.11f, 0.16f, 0.24f, 0.96f) : TCUIStyle::Palette::PanelCard)
				.Padding(FMargin(10.f, 5.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 8.f, 0.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(Skill.bProficient ? TEXT("●") : TEXT("○")))
						.ColorAndOpacity(FSlateColor(Skill.bProficient ? TCUIStyle::Palette::GoldTitle : TCUIStyle::Palette::TextDim))
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 8.f, 0.f))
					[
						TCUIStyle::MakePill(Skill.AbilityAbbrev, TCUIStyle::Palette::PanelInset, TCUIStyle::Palette::TextDim)
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(Skill.DisplayName))
						.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::TextBody))
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 10.f, 0.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(Skill.InnerVoiceName.IsEmpty() ? FString() : FString::Printf(TEXT("「%s」"), *Skill.InnerVoiceName)))
						.ColorAndOpacity(FSlateColor(Skill.PersonalityColor))
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 8.f, 0.f))
					[
						TCUIStyle::MakePill(FString::Printf(TEXT("%+d"), Skill.Modifier),
							Skill.bProficient ? TCUIStyle::Palette::GoldBadge : TCUIStyle::Palette::PanelInset,
							Skill.bProficient ? TCUIStyle::Palette::GoldTitle : TCUIStyle::Palette::TextBody)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString::Printf(TEXT("被动 %d"), Skill.PassiveScore)))
						.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::TextDim))
					]
				]
			];
		}
	}
	else
	{
		for (const FTCCombatActionDef& Act : View.KnownActions)
		{
			const FString CostLabel = (Act.CostType == ETCActionCostType::BonusAction)
				? TEXT("附赠")
				: (Act.CostType == ETCActionCostType::Action ? TEXT("主行动") : TEXT("自由"));
			const FString SlotSuffix = Act.SpellLevel > 0 ? FString::Printf(TEXT(" · %d环"), Act.SpellLevel) : FString();

			RightScroll->AddSlot().Padding(FMargin(0.f, 0.f, 0.f, 6.f))
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(TCUIStyle::Palette::PanelCard)
				.Padding(FMargin(10.f, 7.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0.f, 0.f, 8.f, 0.f))
						[
							TCUIStyle::MakePill(Act.IconBadge, TCUIStyle::Palette::GoldBadge, FLinearColor::White)
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(Act.DisplayName)
							.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::GoldTitle))
						]
						+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(4.f, 0.f, 0.f, 0.f))
						[
							TCUIStyle::MakePill(CostLabel + SlotSuffix, TCUIStyle::Palette::PanelInset, TCUIStyle::Palette::BonusTeal)
						]
						+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(4.f, 0.f, 0.f, 0.f))
						[
							TCUIStyle::MakePill(Act.DamageOrEffectText, TCUIStyle::Palette::PanelInset, TCUIStyle::Palette::TextBody)
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))
					[
						SNew(STextBlock)
						.Text(Act.ShortDescription)
						.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::TextMuted))
						.AutoWrapText(true)
					]
				]
			];
		}
	}

	TSharedRef<SVerticalBox> RootPanel = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			TCUIStyle::MakeHeaderBar(TEXT("典"), TEXT("角色档案与 D&D 5e 属性"), TEXT("实时读取 GAS AttributeSet 与 DT_Skills"), TopRight)
		]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(FMargin(14.f, 12.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0.f, 0.f, 16.f, 0.f))
			[
				SNew(SBox).WidthOverride(340.f)[ LeftCol ]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))[ TabBar ]
				+ SVerticalBox::Slot().FillHeight(1.f)[ RightScroll ]
			]
		];

	ChildSlot
	[
		SNew(SBox)
		.WidthOverride(1140.f)
		.HeightOverride(580.f)
		[
			TCUIStyle::MakePanel(RootPanel, TCUIStyle::Palette::GoldBorder, FMargin(0.f))
		]
	];
}
