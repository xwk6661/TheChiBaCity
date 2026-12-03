// Copyright TheChiBaCity. All Rights Reserved.
// 0-Tick 无头安全 Slate HUD 覆层：仅在事件刷新时重建内容（docs/05 输入与 UI 红线）。
//
// 视觉语言参考 CausalWorld 的 Canvas HUD：
//   · 黑曜石底（近黑藏蓝）+ 暖金描边 + 6px 投影，营造"暗色 CRPG 典籍"质感
//   · 42px 标题横幅（26px 方形徽章 + 金色标题 + 灰色副标题）
//   · 卡片列表（42px 高、6px 间距、左侧 4~5px 强调条、悬停变亮）
//   · 台词框 4px 左侧强调条 + 大字号正文；检定信息用 pill 呈现
//   · 屏幕顶部浮动提示（暗底 + 彩色强调条）用于战斗反馈

#include "TCHUDOverlayWidget.h"
#include "TCUIManagerSubsystem.h"
#include "Styling/AppStyle.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	// ============================ CausalWorld 调色板 ============================
	namespace Palette
	{
		static const FLinearColor Shadow(0.f, 0.f, 0.f, 0.72f);
		static const FLinearColor PanelDeep(0.025f, 0.032f, 0.048f, 0.95f);   // 主面板
		static const FLinearColor PanelHeader(0.045f, 0.062f, 0.095f, 0.98f); // 标题横幅
		static const FLinearColor PanelInset(0.015f, 0.020f, 0.032f, 0.92f);  // 台词框/内嵌
		static const FLinearColor PanelCard(0.10f, 0.13f, 0.19f, 0.95f);      // 卡片
		static const FLinearColor PanelCardHover(0.75f, 0.58f, 0.20f, 0.95f); // 卡片悬停（金）
		static const FLinearColor GoldBorder(0.85f, 0.68f, 0.28f, 0.92f);
		static const FLinearColor GoldTitle(1.0f, 0.88f, 0.42f, 1.f);
		static const FLinearColor GoldBadge(0.65f, 0.48f, 0.16f, 0.95f);
		static const FLinearColor TextBody(0.95f, 0.96f, 0.98f, 1.f);
		static const FLinearColor TextMuted(0.72f, 0.78f, 0.86f, 0.95f);
		static const FLinearColor TextDim(0.52f, 0.56f, 0.64f, 1.f);
		static const FLinearColor Success(0.35f, 0.92f, 0.52f, 1.f);
		static const FLinearColor Danger(0.95f, 0.30f, 0.30f, 1.f);
		static const FLinearColor Warning(1.0f, 0.82f, 0.25f, 1.f);
		static const FLinearColor Stealth(0.52f, 0.74f, 1.0f, 1.f);
	}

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

	/** 实体名字首字，用作 26px 方形徽章里的单字标识（CausalWorld 头像位） */
	FString GetEntityBadgeChar(const FTCEntityId& Id)
	{
		if (Id.Id == FName(TEXT("Party_Cleric")))
		{
			return TEXT("牧");
		}
		if (Id.Id == FName(TEXT("Party_Investigator")))
		{
			return TEXT("查");
		}
		if (Id.Id.ToString().Contains(TEXT("Guard")))
		{
			return TEXT("卫");
		}
		return TEXT("？");
	}

	/** SUDS 剧本里的说话人 ID 是英文（Guard / Player），UI 展示统一走中文名 */
	FString FormatSpeakerName(const FText& SpeakerName)
	{
		const FString Raw = SpeakerName.ToString();
		if (Raw == TEXT("Guard"))
		{
			return TEXT("码头守卫");
		}
		if (Raw == TEXT("Player"))
		{
			return TEXT("调查员");
		}
		return Raw;
	}

	/** 技能 GameplayTag -> 中文显示名（避免 UI 里出现 Skill.Persuasion 这类原始标签） */
	FString FormatSkillName(const FString& SkillTagName)
	{
		static const TMap<FString, FString> SkillNames = {
			{ TEXT("Skill.Persuasion"), TEXT("游说") },
			{ TEXT("Skill.Intimidation"), TEXT("威吓") },
			{ TEXT("Skill.Deception"), TEXT("欺瞒") },
			{ TEXT("Skill.Insight"), TEXT("洞察") },
			{ TEXT("Skill.Perception"), TEXT("察觉") },
			{ TEXT("Skill.Investigation"), TEXT("调查") },
			{ TEXT("Skill.SleightOfHand"), TEXT("巧手") },
			{ TEXT("Skill.Stealth"), TEXT("隐匿") },
			{ TEXT("Skill.Athletics"), TEXT("运动") },
			{ TEXT("Skill.Acrobatics"), TEXT("体操") },
			{ TEXT("Skill.Arcana"), TEXT("奥秘") },
			{ TEXT("Skill.History"), TEXT("历史") },
			{ TEXT("Skill.Medicine"), TEXT("医药") },
			{ TEXT("Skill.Nature"), TEXT("自然") },
			{ TEXT("Skill.Religion"), TEXT("宗教") },
			{ TEXT("Skill.Survival"), TEXT("生存") },
			{ TEXT("Skill.AnimalHandling"), TEXT("驯兽") },
			{ TEXT("Skill.Performance"), TEXT("表演") }
		};

		if (const FString* Found = SkillNames.Find(SkillTagName))
		{
			return *Found;
		}

		FString Trimmed = SkillTagName;
		Trimmed.RemoveFromStart(TEXT("Skill."));
		return Trimmed;
	}

	/** 投影 + 1px 金色描边 + 深色底 的通用面板（CausalWorld 的 Layered Obsidian Backdrop） */
	TSharedRef<SWidget> MakePanel(TSharedRef<SWidget> Content, const FLinearColor& BorderColor,
		FMargin InnerPadding = FMargin(12.f, 10.f), bool bWithShadow = true)
	{
		TSharedRef<SWidget> Core = SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(BorderColor)
			.Padding(FMargin(1.f))
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(Palette::PanelDeep)
				.Padding(InnerPadding)
				[
					Content
				]
			];

		if (!bWithShadow)
		{
			return Core;
		}

		return SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(FMargin(5.f, 5.f, 0.f, 0.f))
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(Palette::Shadow)
					.Padding(FMargin(0.f))
					[
						SNew(SSpacer)
					]
				]
				+ SOverlay::Slot()
				.Padding(FMargin(0.f, 0.f, 5.f, 5.f))
				[
					Core
				]
			];
	}

	/** 42px 标题横幅：方形徽章 + 金色标题 + 灰色副标题（可选右侧操作区） */
	TSharedRef<SWidget> MakeHeaderBar(const FString& BadgeChar, const FString& Title, const FString& Subtitle,
		TSharedRef<SWidget> RightContent = SNew(SSpacer))
	{
		return SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(Palette::PanelHeader)
			.Padding(FMargin(14.f, 6.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(FMargin(0.f, 0.f, 10.f, 0.f))
				[
					SNew(SBox)
					.WidthOverride(26.f)
					.HeightOverride(26.f)
					[
						SNew(SBorder)
						.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
						.BorderBackgroundColor(Palette::GoldBadge)
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(FText::FromString(BadgeChar))
							.ColorAndOpacity(FSlateColor(FLinearColor::White))
						]
					]
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Title))
					.ColorAndOpacity(FSlateColor(Palette::GoldTitle))
				]
				+ SHorizontalBox::Slot()
				.FillWidth(1.f)
				.VAlign(VAlign_Center)
				.Padding(FMargin(12.f, 0.f, 0.f, 0.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(Subtitle))
					.ColorAndOpacity(FSlateColor(Palette::TextMuted))
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					RightContent
				]
			];
	}

	/** 小号信息 pill（DC / 技能 / 成功率 / 状态） */
	TSharedRef<SWidget> MakePill(const FString& Text, const FLinearColor& Fill, const FLinearColor& TextColor)
	{
		return SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(Fill)
			.Padding(FMargin(6.f, 1.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(Text))
				.ColorAndOpacity(FSlateColor(TextColor))
			];
	}

	/** 生命条：内嵌暗底 + 填充 + 顶部 1px 高光，宽度固定便于对齐 */
	TSharedRef<SWidget> MakeHPBar(float Health, float MaxHealth, const FLinearColor& FillColor,
		float WidthPx = 140.f, float HeightPx = 6.f)
	{
		const float Ratio = (MaxHealth > KINDA_SMALL_NUMBER) ? FMath::Clamp(Health / MaxHealth, 0.f, 1.f) : 0.f;
		const float FillWidth = FMath::Max(0.f, WidthPx * Ratio);

		return SNew(SBox)
			.WidthOverride(WidthPx)
			.HeightOverride(HeightPx)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(FLinearColor(0.05f, 0.06f, 0.09f, 0.95f))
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

	/** 可点击卡片：左强调条 + 内容（对话选项 / 动词菜单共用） */
	TSharedRef<SWidget> MakeActionCard(
		const FString& IndexBadge,
		const FString& MainText,
		const TArray<TSharedRef<SWidget>>& Pills,
		const FString& TrailingText,
		const FLinearColor& Accent,
		bool bEnabled,
		TFunction<FReply()> OnClick,
		const FString& DisabledReason = FString())
	{
		const FLinearColor CardBg = bEnabled ? Palette::PanelCard : FLinearColor(0.06f, 0.07f, 0.10f, 0.90f);
		const FLinearColor TextColor = bEnabled ? Palette::TextBody : Palette::TextDim;

		TSharedRef<SHorizontalBox> Body = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(FMargin(8.f, 0.f, 8.f, 0.f))
			[
				SNew(SBox)
				.WidthOverride(20.f)
				.HeightOverride(20.f)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(bEnabled ? Accent : FLinearColor(0.20f, 0.22f, 0.26f, 1.f))
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(IndexBadge))
						.ColorAndOpacity(FSlateColor(bEnabled ? FLinearColor(0.04f, 0.05f, 0.08f) : Palette::TextDim))
					]
				]
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.f)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(FText::FromString(MainText))
				.ColorAndOpacity(FSlateColor(TextColor))
				.AutoWrapText(true)
			];

		for (const TSharedRef<SWidget>& Pill : Pills)
		{
			Body->AddSlot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(FMargin(4.f, 0.f, 0.f, 0.f))
				[
					Pill
				];
		}

		if (!TrailingText.IsEmpty())
		{
			Body->AddSlot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(FMargin(8.f, 0.f, 0.f, 0.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(TrailingText))
					.ColorAndOpacity(FSlateColor(bEnabled ? Accent : Palette::TextDim))
				];
		}

		TSharedRef<SWidget> Card = SNew(SButton)
			.ButtonColorAndOpacity(CardBg)
			.ContentPadding(FMargin(0.f, 7.f))
			.IsEnabled(bEnabled)
			.OnClicked_Lambda([OnClick]() -> FReply { return OnClick ? OnClick() : FReply::Handled(); })
			[
				Body
			];

		TSharedRef<SVerticalBox> Stack = SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				// 左侧 4px 强调条 + 卡片主体
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SBox)
					.WidthOverride(4.f)
					[
						SNew(SBorder)
						.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
						.BorderBackgroundColor(bEnabled ? Accent : FLinearColor(0.18f, 0.20f, 0.24f, 1.f))
					]
				]
				+ SHorizontalBox::Slot()
				.FillWidth(1.f)
				[
					Card
				]
			];

		if (!bEnabled && !DisabledReason.IsEmpty())
		{
			Stack->AddSlot()
				.AutoHeight()
				.Padding(FMargin(14.f, 2.f, 8.f, 2.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(DisabledReason))
					.ColorAndOpacity(FSlateColor(Palette::Danger))
					.AutoWrapText(true)
				];
		}

		return Stack;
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

		// 2. 右上角：任务目标卡片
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

		// 4. 底部居中：动作热键栏 + 背包抽屉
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

		// 6. 底部居中：DE/BG3 风格电影化对话控制台（贴底 960×344）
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

		// 8. 顶部居中偏下：战斗操作浮动提示
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Top)
		.Padding(FMargin(0.f, 84.f, 0.f, 0.f))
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
						+ SHorizontalBox::Slot()
						.AutoWidth()
						[
							SNew(SBox)
							.WidthOverride(4.f)
							[
								SNew(SBorder)
								.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
								.BorderBackgroundColor(Accent)
							]
						]
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.VAlign(VAlign_Center)
						.Padding(FMargin(14.f, 7.f))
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
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(FMargin(0.f, 0.f, 10.f, 0.f))
				[
					SNew(SBox)
					.WidthOverride(4.f)
					.HeightOverride(30.f)
					[
						SNew(SBorder)
						.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
						.BorderBackgroundColor(Palette::GoldBorder)
					]
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(FMargin(0.f, 0.f, 12.f, 0.f))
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

				InitiativeRow->AddSlot()
				.AutoWidth()
				.Padding(FMargin(0.f, 0.f, 6.f, 0.f))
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
									Unit.bIsActiveTurn ? TEXT("▶ ") : TEXT(""),
									*FormatEntityDisplayName(Unit.EntityId))))
								.ColorAndOpacity(FSlateColor(Unit.bAlive
									? (Unit.bIsActiveTurn ? Palette::GoldTitle : Palette::TextBody)
									: Palette::TextDim))
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 3.f, 0.f, 2.f))
							[
								MakeHPBar(Unit.Health, Unit.MaxHealth, HpFill, 92.f, 4.f)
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

			TopRibbonContainer->AddSlot()
			.AutoHeight()
			[
				MakePanel(InitiativeRow, Palette::GoldBorder, FMargin(10.f, 6.f))
			];
		}
		else if (Combat.LastCombatOutcome >= 0)
		{
			const bool bWin = (Combat.LastCombatOutcome == 1);
			TopRibbonContainer->AddSlot()
			.AutoHeight()
			[
				MakePanel(
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(FMargin(0.f, 0.f, 14.f, 0.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(bWin
							? TEXT("战斗胜利 · 可搜刮倒地守卫取钥匙，开启码头铁门")
							: TEXT("战斗失利 · 小队已全员倒下")))
						.ColorAndOpacity(FSlateColor(bWin ? Palette::Success : Palette::Danger))
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SButton)
						.ButtonColorAndOpacity(Palette::PanelCard)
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
					],
					bWin ? Palette::Success : Palette::Danger, FMargin(12.f, 8.f))
			];
		}
	}

	// ---- 2. 右上角任务目标 ----
	if (ObjectiveContainer.IsValid())
	{
		ObjectiveContainer->ClearChildren();
		ObjectiveContainer->AddSlot()
		.AutoHeight()
		[
			SNew(SBox)
			.WidthOverride(370.f)
			[
				MakePanel(
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						MakeHeaderBar(TEXT("令"),
							Combat.ObjectiveTitle.IsEmpty() ? TEXT("探索码头大门") : Combat.ObjectiveTitle,
							TEXT("当前目标"))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(12.f, 10.f, 12.f, 10.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock)
							.Text(FText::FromString(Combat.ObjectiveHint.IsEmpty()
								? TEXT("接近守卫可交谈；红检定失败会直接开战")
								: Combat.ObjectiveHint))
							.ColorAndOpacity(FSlateColor(Palette::TextBody))
							.AutoWrapText(true)
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 6.f, 0.f, 0.f))
						[
							SNew(STextBlock)
							.Text(FText::FromString(TEXT("左键 寻路/交互 · 右键 开战 · C 潜行 · Space 结束回合")))
							.ColorAndOpacity(FSlateColor(Palette::TextDim))
							.AutoWrapText(true)
						]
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

			TSharedRef<SWidget> CardContent = SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(FMargin(0.f, 0.f, 8.f, 0.f))
					[
						SNew(SBox)
						.WidthOverride(26.f)
						.HeightOverride(26.f)
						[
							SNew(SBorder)
							.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
							.BorderBackgroundColor(bIsSelected ? Palette::GoldBadge : FLinearColor(Accent.R * 0.6f, Accent.G * 0.6f, Accent.B * 0.6f, 0.95f))
							.HAlign(HAlign_Center)
							.VAlign(VAlign_Center)
							[
								SNew(STextBlock)
								.Text(FText::FromString(GetEntityBadgeChar(Unit.EntityId)))
								.ColorAndOpacity(FSlateColor(FLinearColor::White))
							]
						]
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					.VAlign(VAlign_Center)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock)
							.Text(FText::FromString(FormatEntityDisplayName(Unit.EntityId)))
							.ColorAndOpacity(FSlateColor(bIsSelected ? Palette::GoldTitle : Palette::TextBody))
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock)
							.Text(FText::FromString(Unit.bAlive
								? FString::Printf(TEXT("%.0f / %.0f"), Unit.Health, Unit.MaxHealth)
								: TEXT("已倒下")))
							.ColorAndOpacity(FSlateColor(Palette::TextMuted))
						]
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						MakePill(FString::Printf(TEXT("AC %d"), Unit.ArmorClass),
							FLinearColor(0.06f, 0.08f, 0.12f, 0.95f), Palette::TextMuted)
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 5.f, 0.f, 0.f))
				[
					MakeHPBar(Unit.Health, Unit.MaxHealth,
						Unit.bAlive ? Palette::Success : FLinearColor(0.35f, 0.35f, 0.35f, 1.f), 168.f, 5.f)
				];

			PartyPortraitsContainer->AddSlot()
			.AutoHeight()
			.Padding(FMargin(0.f, 0.f, 0.f, 8.f))
			[
				SNew(SBox)
				.WidthOverride(198.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SBox)
						.WidthOverride(4.f)
						[
							SNew(SBorder)
							.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
							.BorderBackgroundColor(bIsSelected ? Palette::GoldTitle : Accent)
						]
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.f)
					[
						SNew(SButton)
						.ButtonColorAndOpacity(Palette::PanelCard)
						.ContentPadding(FMargin(8.f, 6.f))
						.OnClicked_Lambda([WeakMgr = UIManagerPtr, UnitId]() -> FReply
						{
							if (UTCUIManagerSubsystem* M = WeakMgr.Get())
							{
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

	// ---- 4. 底部热键栏（对话激活时隐藏，让位给对话控制台） ----
	if (HotbarContainer.IsValid())
	{
		HotbarContainer->ClearChildren();
		if (!bDialogueActive)
		{
			if (Manager->IsInventoryDrawerOpen())
			{
				TSharedRef<SVerticalBox> InvBox = SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						MakeHeaderBar(TEXT("囊"), TEXT("队伍物资"), TEXT("搜刮守卫与补给箱"))
					];

				if (Combat.InventoryItems.Num() == 0)
				{
					InvBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 6.f, 0.f, 0.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("（空）调查补给箱或搜刮倒地守卫可获得物资与钥匙")))
						.ColorAndOpacity(FSlateColor(Palette::TextMuted))
					];
				}
				else
				{
					for (const FString& Item : Combat.InventoryItems)
					{
						InvBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 2.f, 0.f, 0.f))
						[
							MakePill(Item, Palette::PanelCard, Palette::TextBody)
						];
					}
				}

				HotbarContainer->AddSlot()
				.AutoHeight()
				.Padding(FMargin(0.f, 0.f, 0.f, 6.f))
				[
					SNew(SBox)
					.WidthOverride(360.f)
					[
						MakePanel(InvBox, Palette::GoldBorder, FMargin(0.f))
					]
				];
			}

			// 动作栏
			TSharedRef<SHorizontalBox> BarRow = SNew(SHorizontalBox);

			auto AddBarButton = [&BarRow](const FString& Label, const FLinearColor& Tint, TFunction<FReply()> OnClick)
			{
				BarRow->AddSlot()
				.AutoWidth()
				.Padding(FMargin(0.f, 0.f, 6.f, 0.f))
				[
					SNew(SButton)
					.ButtonColorAndOpacity(Tint)
					.ContentPadding(FMargin(10.f, 5.f))
					.OnClicked_Lambda([OnClick]() -> FReply { return OnClick ? OnClick() : FReply::Handled(); })
					[
						SNew(STextBlock)
						.Text(FText::FromString(Label))
						.ColorAndOpacity(FSlateColor(Palette::TextBody))
					]
				];
			};

			AddBarButton(Manager->IsAttackTargetingMode() ? TEXT("[瞄准中] 攻击") : TEXT("攻击/开战 [F]"),
				Manager->IsAttackTargetingMode() ? FLinearColor(0.55f, 0.20f, 0.20f, 1.f) : Palette::PanelCard,
				[WeakMgr = UIManagerPtr]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get())
					{
						M->OnAttackActionRequested.Broadcast();
					}
					return FReply::Handled();
				});

			AddBarButton(Combat.bIsCrouched ? TEXT("[已潜行] 站起 [C]") : TEXT("潜行 [C]"),
				Combat.bIsCrouched ? FLinearColor(0.16f, 0.42f, 0.30f, 1.f) : Palette::PanelCard,
				[WeakMgr = UIManagerPtr]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get())
					{
						M->OnStealthActionRequested.Broadcast();
					}
					return FReply::Handled();
				});

			AddBarButton(TEXT("镜头回中 [F]"), Palette::PanelCard,
				[WeakMgr = UIManagerPtr]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get())
					{
						M->OnFocusCameraRequested.Broadcast();
					}
					return FReply::Handled();
				});

			AddBarButton(Manager->IsInventoryDrawerOpen() ? TEXT("收起背包") : TEXT("背包 [I]"), Palette::PanelCard,
				[WeakMgr = UIManagerPtr]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get())
					{
						M->ToggleInventoryDrawer();
					}
					return FReply::Handled();
				});

			if (Combat.bInCombat)
			{
				BarRow->AddSlot()
				.AutoWidth()
				.Padding(FMargin(6.f, 0.f, 0.f, 0.f))
				[
					MakePill(FString::Printf(TEXT("移动力 %d"), FMath::RoundToInt(Combat.MovementBudgetUnits)),
						FLinearColor(0.10f, 0.13f, 0.19f, 0.95f), Palette::TextMuted)
				];
				BarRow->AddSlot()
				.AutoWidth()
				.Padding(FMargin(4.f, 0.f, 0.f, 0.f))
				[
					MakePill(Combat.ActionPoints >= 1.f ? TEXT("行动 ●") : TEXT("行动 ○"),
						FLinearColor(0.10f, 0.13f, 0.19f, 0.95f),
						Combat.ActionPoints >= 1.f ? Palette::GoldTitle : Palette::TextDim)
				];
				BarRow->AddSlot()
				.AutoWidth()
				.Padding(FMargin(6.f, 0.f, 0.f, 0.f))
				[
					SNew(SButton)
					.ButtonColorAndOpacity(FLinearColor(0.85f, 0.65f, 0.22f, 1.f))
					.ContentPadding(FMargin(10.f, 5.f))
					.OnClicked_Lambda([WeakMgr = UIManagerPtr]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get())
						{
							M->OnEndTurnRequested.Broadcast();
						}
						return FReply::Handled();
					})
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("结束回合 [Space]")))
						.ColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.07f)))
					]
				];
			}

			HotbarContainer->AddSlot()
			.AutoHeight()
			[
				MakePanel(BarRow, Palette::GoldBorder, FMargin(8.f, 6.f))
			];
		}
	}

	// ---- 5. 多动词交互菜单 ----
	if (VerbMenuContainer.IsValid())
	{
		VerbMenuContainer->ClearChildren();
		if (Manager->IsVerbMenuOpen())
		{
			TSharedRef<SVerticalBox> MenuBox = SNew(SVerticalBox);
			MenuBox->AddSlot().AutoHeight()
			[
				MakeHeaderBar(TEXT("手"), Manager->GetVerbMenuTitle().ToString(), TEXT("按 1-3 或点击"))
			];

			const TArray<FTCAffordanceOption>& Options = Manager->GetVerbMenuOptions();
			for (int32 Idx = 0; Idx < Options.Num(); ++Idx)
			{
				const FTCAffordanceOption& Opt = Options[Idx];

				TArray<TSharedRef<SWidget>> Pills;
				if (Opt.SkillTag.IsValid() && Opt.DC > 0)
				{
					Pills.Add(MakePill(FormatSkillName(Opt.SkillTag.GetTagName().ToString()),
						FLinearColor(0.10f, 0.13f, 0.19f, 0.95f), Palette::TextMuted));
					Pills.Add(MakePill(FString::Printf(TEXT("DC %d"), Opt.DC),
						FLinearColor(0.30f, 0.22f, 0.08f, 0.95f), Palette::GoldTitle));
				}

				MenuBox->AddSlot()
				.AutoHeight()
				.Padding(FMargin(0.f, 4.f, 0.f, 0.f))
				[
					MakeActionCard(FString::FromInt(Idx + 1), Opt.DisplayLabel.ToString(), Pills, TEXT(""),
						Opt.bEnabled ? Palette::GoldBorder : FLinearColor(0.30f, 0.32f, 0.36f, 1.f),
						Opt.bEnabled,
						[WeakMgr = UIManagerPtr, Idx]() -> FReply
						{
							if (UTCUIManagerSubsystem* M = WeakMgr.Get())
							{
								M->SelectVerbOption(Idx);
							}
							return FReply::Handled();
						},
						Opt.DisabledReason.ToString())
				];
			}

			MenuBox->AddSlot()
			.AutoHeight()
			.Padding(FMargin(0.f, 8.f, 0.f, 0.f))
			[
				SNew(SButton)
				.ButtonColorAndOpacity(FLinearColor(0.10f, 0.13f, 0.19f, 0.95f))
				.ContentPadding(FMargin(10.f, 5.f))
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
					.ColorAndOpacity(FSlateColor(Palette::TextMuted))
				]
			];

			VerbMenuContainer->AddSlot()
			.AutoHeight()
			[
				SNew(SBox)
				.WidthOverride(380.f)
				[
					MakePanel(MenuBox, Palette::GoldBorder, FMargin(12.f, 10.f))
				]
			];
		}
	}

	// ---- 6. 对话控制台（贴底 960 宽） ----
	if (DialogueContainer.IsValid())
	{
		DialogueContainer->ClearChildren();

		if (bDialogueActive)
		{
			TSharedRef<SVerticalBox> Console = SNew(SVerticalBox);

			// 6.1 标题横幅
			Console->AddSlot()
			.AutoHeight()
			[
				MakeHeaderBar(
					GetEntityBadgeChar(DialogueView.DecisionOwner),
					FormatSpeakerName(DialogueView.SpeakerName),
					TEXT("码头警岗 · 夜班"))
			];

			// 6.2 台词框：4px 强调条 + 大字号正文
			Console->AddSlot()
			.AutoHeight()
			.Padding(FMargin(14.f, 10.f, 14.f, 0.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SBox)
					.WidthOverride(4.f)
					[
						SNew(SBorder)
						.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
						.BorderBackgroundColor(Palette::GoldBorder)
					]
				]
				+ SHorizontalBox::Slot()
				.FillWidth(1.f)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(Palette::PanelInset)
					.Padding(FMargin(14.f, 10.f))
					[
						SNew(STextBlock)
						.Text(DialogueView.LineText)
						.ColorAndOpacity(FSlateColor(Palette::TextBody))
						.AutoWrapText(true)
					]
				]
			];

			// 6.3 掷骰横幅
			if (DialogueView.bHasLastRoll)
			{
				const FTCRollResult& Roll = DialogueView.LastRoll;
				const FString RollText = FString::Printf(TEXT("检定 1d20(%d) %+d%s = %d  vs  DC %d   →   %s"),
					Roll.ChosenDie, Roll.TotalBonus,
					Roll.BonusDieTotal > 0 ? *FString::Printf(TEXT(" + 辅助 %+d"), Roll.BonusDieTotal) : TEXT(""),
					Roll.FinalTotal, Roll.DC,
					Roll.bSuccess ? TEXT("成功") : TEXT("失败"));

				Console->AddSlot()
				.AutoHeight()
				.Padding(FMargin(18.f, 8.f, 14.f, 0.f))
				[
					MakePill(RollText,
						Roll.bSuccess ? FLinearColor(0.10f, 0.28f, 0.16f, 0.95f) : FLinearColor(0.32f, 0.10f, 0.10f, 0.95f),
						Roll.bSuccess ? Palette::Success : Palette::Danger)
				];
			}

			// 6.4 选项卡片（跳过 SUDS 的隐式"继续"边，由右下「继续」按钮推进）
			const TArray<FTCDialogueChoiceVM>& Choices = DialogueView.Choices;
			const int32 MaxVisible = 4;
			int32 RenderedChoices = 0;
			for (int32 Idx = 0; Idx < Choices.Num() && RenderedChoices < MaxVisible; ++Idx)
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
					Pills.Add(MakePill(FormatSkillName(Choice.SkillId.ToString()),
						FLinearColor(0.10f, 0.13f, 0.19f, 0.95f), Palette::TextMuted));
					Pills.Add(MakePill(FString::Printf(TEXT("DC %d"), Choice.DC),
						FLinearColor(0.30f, 0.22f, 0.08f, 0.95f), Palette::GoldTitle));
					Pills.Add(MakePill(FString::Printf(TEXT("%.0f%%"), Choice.SuccessChancePct),
						FLinearColor(0.10f, 0.13f, 0.19f, 0.95f), Palette::TextMuted));
				}
				if (Choice.bIsRedCheck)
				{
					Pills.Add(MakePill(TEXT("红检定"), FLinearColor(0.38f, 0.10f, 0.10f, 0.95f), FLinearColor(1.f, 0.72f, 0.72f)));
				}

				const FLinearColor Accent = Choice.bIsLocked
					? FLinearColor(0.30f, 0.32f, 0.36f, 1.f)
					: (Choice.bIsRedCheck ? Palette::Danger : Palette::GoldBorder);

				Console->AddSlot()
				.AutoHeight()
				.Padding(FMargin(14.f, 6.f, 14.f, 0.f))
				[
					MakeActionCard(FString::FromInt(Idx + 1), Choice.DisplayText.ToString(), Pills, TEXT(""),
						Accent, !Choice.bIsLocked,
						[WeakMgr = UIManagerPtr, ChoiceIdx = Choice.ChoiceIndex]() -> FReply
						{
							if (UTCUIManagerSubsystem* M = WeakMgr.Get())
							{
								M->OnDialogueChoiceSelected.Broadcast(ChoiceIdx);
							}
							return FReply::Handled();
						},
						Choice.bIsLocked ? Choice.LockReason.ToString() : FString())
				];
			}

			// 6.5 辅助与继续
			TSharedRef<SHorizontalBox> AssistRow = SNew(SHorizontalBox);

			auto AddAssistButton = [&AssistRow](const FString& Label, bool bActive, FName AssistId, TWeakObjectPtr<UTCUIManagerSubsystem> WeakMgr)
			{
				AssistRow->AddSlot()
				.AutoWidth()
				.Padding(FMargin(0.f, 0.f, 6.f, 0.f))
				[
					SNew(SButton)
					.ButtonColorAndOpacity(bActive ? FLinearColor(0.18f, 0.48f, 0.28f, 1.f) : Palette::PanelCard)
					.ContentPadding(FMargin(9.f, 4.f))
					.OnClicked_Lambda([WeakMgr, AssistId]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get())
						{
							M->OnDialogueAssistToggled.Broadcast(AssistId);
						}
						return FReply::Handled();
					})
					[
						SNew(STextBlock)
						.Text(FText::FromString(Label))
						.ColorAndOpacity(FSlateColor(Palette::TextBody))
					]
				];
			};

			AddAssistButton(DialogueView.bHelpActive ? TEXT("[已开] 协助 · 优势") : TEXT("协助 · 优势"),
				DialogueView.bHelpActive, FName(TEXT("Help")), UIManagerPtr);
			AddAssistButton(DialogueView.bGuidanceActive ? TEXT("[已开] 神导术 · +1d4") : TEXT("神导术 · +1d4"),
				DialogueView.bGuidanceActive, FName(TEXT("Guidance")), UIManagerPtr);

			AssistRow->AddSlot()
				.FillWidth(1.f)
				[
					SNew(SSpacer)
				];

			AssistRow->AddSlot()
				.AutoWidth()
				[
					SNew(SButton)
					.ButtonColorAndOpacity(FLinearColor(0.85f, 0.65f, 0.22f, 1.f))
					.ContentPadding(FMargin(12.f, 5.f))
					.OnClicked_Lambda([WeakMgr = UIManagerPtr]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get())
						{
							M->OnDialogueContinued.Broadcast();
						}
						return FReply::Handled();
					})
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("继续 [Space]")))
						.ColorAndOpacity(FSlateColor(FLinearColor(0.05f, 0.05f, 0.07f)))
					]
				];

			Console->AddSlot()
			.AutoHeight()
			.Padding(FMargin(14.f, 10.f, 14.f, 12.f))
			[
				AssistRow
			];

			DialogueContainer->AddSlot()
			.AutoHeight()
			[
				SNew(SBox)
				.WidthOverride(960.f)
				[
					MakePanel(Console, Palette::GoldBorder, FMargin(0.f))
				]
			];
		}
	}

	// ---- 7. 右下角战况日志 ----
	if (EventLogContainer.IsValid())
	{
		EventLogContainer->ClearChildren();

		// 对话激活时让出屏幕底部
		if (!bDialogueActive)
		{
			const TArray<FString>& Logs = Manager->GetRecentEventLogs();
			const bool bCollapsed = Manager->IsCombatLogCollapsed();

			TSharedRef<SVerticalBox> LogBox = SNew(SVerticalBox);
			LogBox->AddSlot()
			.AutoHeight()
			[
				MakeHeaderBar(TEXT("录"), TEXT("战况"), bCollapsed ? TEXT("已收起") : TEXT("最近 6 条"),
					SNew(SButton)
					.ButtonColorAndOpacity(Palette::PanelCard)
					.ContentPadding(FMargin(8.f, 3.f))
					.OnClicked_Lambda([WeakMgr = UIManagerPtr]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get())
						{
							M->ToggleCombatLog();
						}
						return FReply::Handled();
					})
					[
						SNew(STextBlock)
						.Text(FText::FromString(bCollapsed ? TEXT("展开") : TEXT("收起")))
						.ColorAndOpacity(FSlateColor(Palette::TextMuted))
					])
			];

			if (!bCollapsed)
			{
				const int32 StartIdx = FMath::Max(0, Logs.Num() - 6);
				for (int32 Idx = StartIdx; Idx < Logs.Num(); ++Idx)
				{
					LogBox->AddSlot()
					.AutoHeight()
					.Padding(FMargin(0.f, 3.f, 0.f, 0.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(Logs[Idx]))
						.ColorAndOpacity(FSlateColor(Palette::TextMuted))
						.AutoWrapText(true)
					];
				}
			}

			EventLogContainer->AddSlot()
			.AutoHeight()
			[
				SNew(SBox)
				.WidthOverride(330.f)
				[
					MakePanel(LogBox, FLinearColor(0.32f, 0.36f, 0.44f, 0.85f), FMargin(0.f))
				]
			];
		}
	}
}
