// Copyright TheChiBaCity. All Rights Reserved.
// 角色档案面板（[K]）——按"左身份 / 中技能表 / 右能力书"三栏重排（2026-12-06 结构改版）。
//
// 结构约定（与背包/暂停/日志同一套骨架）：
//   页眉（小标号 + 姓名 + 职业背景 Lv + 右侧队员切换/关闭）
//   → 发丝线 → 三栏（身份与数值格 / 18 项技能表 / 战斗技能书与状态）→ 发丝线 → 页脚提示
//
// 六维不再用 6 个彩色方块，改为 3 列数值格（标签 + 分数 + 调整值），AC 拆解改成"来源 + 加值"表格行。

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

using namespace TCUIStyle;

#define LOCTEXT_NAMESPACE "TCCharacterSheet"

void STCCharacterSheetPanel::Construct(const FArguments& InArgs)
{
	TWeakObjectPtr<UTCUIManagerSubsystem> WeakMgr = InArgs._UIManager;
	UTCUIManagerSubsystem* Manager = WeakMgr.Get();
	if (!Manager)
	{
		return;
	}

	const FTCCharacterSheetView View = Manager->BuildCharacterSheetView();

	// ── 页眉右侧：队员切换 + 关闭 ──────────────────────────────
	TSharedRef<SHorizontalBox> HeaderRight = SNew(SHorizontalBox);
	for (const FTCEntityId& MemberId : View.PartyMembers)
	{
		const bool bCurrent = (MemberId == View.EntityId);
		HeaderRight->AddSlot().AutoWidth().Padding(FMargin(0.f, 0.f, 6.f, 0.f))
		[
			MakeKeycap(GetEntityBadgeChar(MemberId), bCurrent)
		];
		HeaderRight->AddSlot().AutoWidth().Padding(FMargin(0.f, 0.f, 12.f, 0.f))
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

	HeaderRight->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(4.f, 0.f, 0.f, 0.f))
	[
		MakeGhostButton(LOCTEXT("Close", "关闭  K / Esc").ToString(),
			[WeakMgr]() -> FReply
			{
				if (UTCUIManagerSubsystem* M = WeakMgr.Get())
				{
					M->CloseModal(ETCModalType::CharacterSheet);
				}
				return FReply::Handled();
			},
			true, FMargin(12.f, 5.f))
	];

	// ── 左栏：身份卡 + 数值格 + AC 拆解 ────────────────────────
	auto MakeAbilityTile = [](const TCHAR* Label, int32 Score)
	{
		const int32 Mod = UTCDnDRuleLibrary::GetAbilityModifier(Score);
		return MakeStatTile(Label, FString::FromInt(Score), FString::Printf(TEXT("%+d"), Mod));
	};

	TSharedRef<SVerticalBox> AbilityGrid = SNew(SVerticalBox);
	const TCHAR* AbilityLabels[6] = { TEXT("力量"), TEXT("敏捷"), TEXT("体质"), TEXT("智力"), TEXT("感知"), TEXT("魅力") };
	const int32 AbilityScores[6] = {
		View.Strength, View.Dexterity, View.Constitution,
		View.Intelligence, View.Wisdom, View.Charisma
	};
	for (int32 Row = 0; Row < 3; ++Row)
	{
		TSharedRef<SHorizontalBox> TileRow = SNew(SHorizontalBox);
		for (int32 Col = 0; Col < 2; ++Col)
		{
			const int32 Index = Row * 2 + Col;
			TileRow->AddSlot().FillWidth(1.f).Padding(FMargin(Col == 0 ? 0.f : 5.f, 0.f, 0.f, 0.f))
			[
				MakeAbilityTile(AbilityLabels[Index], AbilityScores[Index])
			];
		}
		AbilityGrid->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 5.f))
		[
			TileRow
		];
	}

	TSharedRef<SVerticalBox> AcRows = SNew(SVerticalBox);
	for (const FTCModifierBreakdown& Mod : View.ACBreakdown)
	{
		const FString SourceLabel = Mod.SourceLabel.ToString();
		if (SourceLabel.IsEmpty())
		{
			continue;
		}
		AcRows->AddSlot().AutoHeight()
		[
			MakeTableRow(
				{ SourceLabel, FString::Printf(TEXT("%+d"), Mod.DeltaValue) },
				{ Palette::TextMuted, Mod.DeltaValue >= 0 ? Palette::Success : Palette::Danger },
				{ 3.f, 1.f },
				false, false, nullptr)
		];
	}

	TSharedRef<SWidget> IdentityCard = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 12.f, 0.f))
			[
				SNew(SBox).WidthOverride(52.f).HeightOverride(52.f)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(Palette::Gold)
					.Padding(FMargin(1.f))
					[
						SNew(SBorder)
						.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
						.BorderBackgroundColor(FLinearColor(0.115f, 0.100f, 0.062f, 1.f))
						.HAlign(HAlign_Center).VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(FText::FromString(GetEntityBadgeChar(View.EntityId)))
							.ColorAndOpacity(FSlateColor(Palette::GoldTitle))
							.Font(Font(22, true))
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
					.Text(FText::FromString(View.DisplayName))
					.ColorAndOpacity(FSlateColor(Palette::TextBody))
					.Font(Font(17, true, 30))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 3.f, 0.f, 0.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("Lv.%d · %s · %s"),
						View.Level, *View.ClassName, *View.BackgroundName)))
					.ColorAndOpacity(FSlateColor(Palette::TextDim))
					.Font(Font(10, false, 50))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						MakeHPBar(View.XPIntoLevel, View.XPIntoLevel + View.XPToNextLevel,
							Palette::Gold, 150.f, 4.f)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(8.f, 0.f, 0.f, 0.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(View.XPToNextLevel > 0
							? FString::Printf(TEXT("XP %d/%d"), View.XPIntoLevel, View.XPIntoLevel + View.XPToNextLevel)
							: TEXT("满级")))
						.ColorAndOpacity(FSlateColor(Palette::GoldTitle.CopyWithNewOpacity(0.75f)))
						.Font(Font(9, false, 30))
					]
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 12.f, 0.f, 0.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 8.f, 0.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("生命")))
				.ColorAndOpacity(FSlateColor(Palette::TextDim))
				.Font(Font(9, false, 100))
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				MakeHPBar(View.Health, View.MaxHealth, Palette::Success, 190.f, 6.f)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(10.f, 0.f, 0.f, 0.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(FString::Printf(TEXT("%.0f/%.0f%s"),
					View.Health, View.MaxHealth,
					View.TempHealth > 0.f ? *FString::Printf(TEXT(" (+%.0f)"), View.TempHealth) : TEXT(""))))
				.ColorAndOpacity(FSlateColor(Palette::TextMuted))
				.Font(Font(10, false, 20))
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 8.f, 0.f, 0.f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(View.Summary))
			.ColorAndOpacity(FSlateColor(Palette::TextDim))
			.Font(Font(10))
			.AutoWrapText(true)
		];

	TSharedRef<SVerticalBox> LeftColumn = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 14.f))
		[
			IdentityCard
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 14.f))
		[
			MakeColumn(LOCTEXT("Abilities", "六 维").ToString(), FString(),
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))
				[
					AbilityGrid
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(0.f, 0.f, 5.f, 0.f))
					[
						MakeStatTile(LOCTEXT("ACLabel", "护甲等级").ToString(), FString::FromInt(View.ArmorClass), FString())
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(5.f, 0.f, 0.f, 0.f))
					[
						MakeStatTile(LOCTEXT("InitLabel", "先攻").ToString(),
							FString::Printf(TEXT("%+d"), View.InitiativeBonus), FString())
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 5.f, 0.f, 0.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(0.f, 0.f, 5.f, 0.f))
					[
						MakeStatTile(LOCTEXT("SpeedLabel", "速度").ToString(),
							FString::Printf(TEXT("%d"), View.SpeedFt), TEXT("尺"))
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(5.f, 0.f, 0.f, 0.f))
					[
						MakeStatTile(LOCTEXT("ProfLabel", "熟练").ToString(),
							FString::Printf(TEXT("+%d"), View.ProficiencyBonus), FString())
					]
				])
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeColumn(LOCTEXT("ACBreakdown", "护甲拆解").ToString(), FString::FromInt(View.ArmorClass),
				AcRows)
		];

	// ── 中栏：18 项技能表（真正的表格，不再是 18 个按钮块） ────
	TSharedRef<SVerticalBox> SkillRows = SNew(SVerticalBox);
	int32 Alternate = 0;
	for (const FTCSkillEntryVM& Skill : View.Skills)
	{
		const bool bAlt = (Alternate++ % 2) == 1;
		const FString ModText = FString::Printf(TEXT("%+d"), Skill.Modifier);
		const FString ProfText = Skill.bProficient ? TEXT("●") : TEXT("·");
		const FString PassiveText = FString::Printf(TEXT("%d"), Skill.PassiveScore);

		SkillRows->AddSlot().AutoHeight()
		[
			MakeTableRow(
				{ Skill.DisplayName, Skill.AbilityAbbrev, ModText, ProfText, PassiveText, Skill.InnerVoiceName },
				{ Palette::TextBody, Palette::TextDim,
				  Skill.Modifier >= 0 ? Palette::TextBody : Palette::Danger,
				  Skill.bProficient ? Palette::Gold : Palette::TextDim,
				  Palette::TextMuted,
				  Skill.PersonalityColor },
				{ 1.8f, 1.0f, 1.0f, 0.7f, 1.0f, 2.6f },
				false, bAlt, nullptr)
		];
	}

	TSharedRef<SWidget> SkillsTable = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeTableHeader(
				{ LOCTEXT("ColSkill", "技能").ToString(), LOCTEXT("ColAttr", "属性").ToString(),
				  LOCTEXT("ColMod", "加值").ToString(), LOCTEXT("ColProf", "熟练").ToString(),
				  LOCTEXT("ColPassive", "被动").ToString(), LOCTEXT("ColVoice", "内心声线").ToString() },
				{ 1.8f, 1.0f, 1.0f, 0.7f, 1.0f, 2.6f })
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SkillRows
		];

	// ── 右栏：战斗技能书 + 活跃状态 ─────────────────────────────
	TSharedRef<SVerticalBox> ActionRows = SNew(SVerticalBox);
	for (const FTCCombatActionDef& Action : View.KnownActions)
	{
		const FString CostText = (Action.CostType == ETCActionCostType::BonusAction)
			? TEXT("附赠")
			: (Action.SpellLevel > 0 ? TEXT("1环") : TEXT("主"));

		ActionRows->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 7.f, 0.f))
			[
				MakeIconBadge(Action.IconBadge, Action.AccentColor, 20.f, false)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 8.f, 0.f))
			[
				MakePill(CostText, Action.SpellLevel > 0 ? Palette::Arcane : Palette::MutedBorder,
					Action.SpellLevel > 0 ? Palette::Arcane : Palette::TextDim)
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(Action.DisplayName)
				.ColorAndOpacity(FSlateColor(Palette::TextBody))
				.Font(Font(11, false, 20))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(6.f, 0.f, 0.f, 0.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(Action.DamageOrEffectText))
				.ColorAndOpacity(FSlateColor(Palette::TextDim))
				.Font(Font(9))
			]
		];
	}

	TSharedRef<SVerticalBox> EffectRows = SNew(SVerticalBox);
	if (View.ActiveEffects.Num() == 0)
	{
		EffectRows->AddSlot().AutoHeight()
		[
			SNew(STextBlock)
			.Text(LOCTEXT("NoEffects", "当前没有持续性状态"))
			.ColorAndOpacity(FSlateColor(Palette::TextDim))
			.Font(Font(10))
		];
	}
	for (const FTCActiveEffectVM& Effect : View.ActiveEffects)
	{
		EffectRows->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 4.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Effect.DisplayName))
				.ColorAndOpacity(FSlateColor(Palette::Warning))
				.Font(Font(11))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Effect.bIsConcentration
					? FString::Printf(TEXT("专注 · 剩 %d 轮"), Effect.RemainingRounds)
					: FString::Printf(TEXT("剩 %d 轮"), Effect.RemainingRounds)))
				.ColorAndOpacity(FSlateColor(Palette::TextDim))
				.Font(Font(9))
			]
		];
	}

	TSharedRef<SWidget> RightColumn = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 16.f))
		[
			SNew(SBox).HeightOverride(260.f)
			[
				MakeColumn(LOCTEXT("ActionsLabel", "战 斗 技 能").ToString(),
					FString::Printf(TEXT("%d 项"), View.KnownActions.Num()),
					SNew(SScrollBox)
					+ SScrollBox::Slot()
					[
						ActionRows
					])
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeColumn(LOCTEXT("EffectsLabel", "状 态").ToString(),
				FString::Printf(TEXT("%d 项"), View.ActiveEffects.Num()),
				EffectRows)
		];

	// ── 组装 ─────────────────────────────────────────────────
	TSharedRef<SHorizontalBox> Body = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)
		[
			SNew(SBox).WidthOverride(360.f)
			[
				LeftColumn
			]
		]
		+ SHorizontalBox::Slot().FillWidth(1.7f).VAlign(VAlign_Top).Padding(FMargin(22.f, 0.f, 0.f, 0.f))
		[
			MakeColumn(LOCTEXT("SkillsLabel", "技 能").ToString(),
				FString::Printf(TEXT("%d 项 · 熟练 %d"),
					View.Skills.Num(),
					View.Skills.FilterByPredicate([](const FTCSkillEntryVM& S) { return S.bProficient; }).Num()),
				SkillsTable)
		]
		+ SHorizontalBox::Slot().FillWidth(0.62f).VAlign(VAlign_Top).Padding(FMargin(22.f, 0.f, 0.f, 0.f))
		[
			RightColumn
		];

	ChildSlot
	[
		MakeScreenFrame(
			LOCTEXT("Eyebrow", "调 查 员 档 案").ToString(),
			View.DisplayName,
			FString::Printf(TEXT("Lv.%d · %s · %s"), View.Level, *View.ClassName, *View.BackgroundName),
			HeaderRight,
			Body,
			LOCTEXT("FooterHint", "数值实时读取 GAS AttributeSet 与 DT_Skills；技能表「熟练」一列为熟练项标记").ToString(),
			SNew(SBox).WidthOverride(0.f),
			1260.f)
	];
}

#undef LOCTEXT_NAMESPACE
