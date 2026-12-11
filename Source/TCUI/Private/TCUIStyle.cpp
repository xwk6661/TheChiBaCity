// Copyright TheChiBaCity. All Rights Reserved.

#include "TCUIStyle.h"
#include "TCItemCatalog.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

namespace TCUIStyle
{
	FString FormatEntityDisplayName(const FTCEntityId& Id)
	{
		if (!Id.IsValid())
		{
			return TEXT("未知目标");
		}
		return UTCItemCatalog::GetCharacterProfile(Id).DisplayName;
	}

	FString GetEntityBadgeChar(const FTCEntityId& Id)
	{
		// 徽标字来自敌我共用的角色种子表，避免再按 EntityId 前缀猜身份
		return UTCItemCatalog::GetCharacterBadgeChar(Id);
	}

	FString GetDialogueSpeakerBadgeChar(const FText& SpeakerName, const FTCEntityId& DecisionOwner)
	{
		const FString Raw = SpeakerName.ToString();
		if (Raw == TEXT("Guard") || Raw.Contains(TEXT("守卫")))
		{
			return TEXT("卫");
		}
		if (Raw == TEXT("Player") || Raw == TEXT("调查员"))
		{
			return GetEntityBadgeChar(DecisionOwner);
		}

		const FString Formatted = FormatSpeakerName(SpeakerName);
		return Formatted.IsEmpty() ? GetEntityBadgeChar(DecisionOwner) : Formatted.Left(1);
	}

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

	FString FormatSkillName(const FString& SkillTagName)
	{
		static const TMap<FString, FString> SkillNames = {
			{ TEXT("Skill.Persuasion"), TEXT("游说") },
			{ TEXT("Skill.Intimidation"), TEXT("威吓") },
			{ TEXT("Skill.Deception"), TEXT("欺瞒") },
			{ TEXT("Skill.Insight"), TEXT("洞悉") },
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

	FString FormatCoverName(ETCCoverLevel Cover)
	{
		switch (Cover)
		{
		case ETCCoverLevel::Half: return TEXT("半身掩体(+2 AC)");
		case ETCCoverLevel::ThreeQuarters: return TEXT("3/4 掩体(+5 AC)");
		case ETCCoverLevel::Total: return TEXT("全掩体阻挡");
		default: return TEXT("无掩体");
		}
	}

	FString FormatItemCategoryName(ETCItemCategory Cat)
	{
		switch (Cat)
		{
		case ETCItemCategory::Weapon: return TEXT("武器");
		case ETCItemCategory::Armor: return TEXT("防具/饰品");
		case ETCItemCategory::Consumable: return TEXT("消耗品");
		case ETCItemCategory::Quest: return TEXT("任务与线索");
		case ETCItemCategory::Tool: return TEXT("工具");
		case ETCItemCategory::Currency: return TEXT("货币");
		default: return TEXT("杂项");
		}
	}

	FString FormatEquipSlotName(ETCEquipSlot Slot)
	{
		switch (Slot)
		{
		case ETCEquipSlot::MainHand: return TEXT("主手武器");
		case ETCEquipSlot::OffHand: return TEXT("副手 / 盾牌");
		case ETCEquipSlot::Armor: return TEXT("身体护甲");
		case ETCEquipSlot::Accessory: return TEXT("饰品");
		default: return TEXT("未装备");
		}
	}

	FSlateFontInfo Font(int32 Size, bool bBold, int32 LetterSpacing)
	{
		FSlateFontInfo Info = FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
		Info.LetterSpacing = LetterSpacing;
		return Info;
	}

	TSharedRef<SWidget> MakeRule(const FLinearColor& Color, float Thickness)
	{
		return SNew(SBox)
			.HeightOverride(Thickness)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(Color)
			];
	}

	TSharedRef<SWidget> MakeAccentQuote(
		const FText& Text,
		const FLinearColor& Accent,
		const FLinearColor& TextColor,
		int32 FontSize,
		bool bBold)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SBox)
				.WidthOverride(3.f)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(Accent)
				]
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.f)
			.Padding(FMargin(14.f, 1.f, 0.f, 1.f))
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(Text)
				.ColorAndOpacity(FSlateColor(TextColor))
				.Font(Font(FontSize, bBold))
				.AutoWrapText(true)
			];
	}

	TSharedRef<SWidget> MakeKeycap(const FString& Key, bool bHighlighted)
	{
		const FLinearColor Frame = bHighlighted ? Palette::Gold : Palette::Hairline;
		const FLinearColor Fill = bHighlighted ? FLinearColor(0.20f, 0.16f, 0.07f, 1.f) : Palette::PanelCard;
		const FLinearColor TextColor = bHighlighted ? Palette::GoldTitle : Palette::TextMuted;

		return SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(Frame)
			.Padding(FMargin(1.f))
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(Fill)
				.Padding(FMargin(6.f, 1.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(Key))
					.ColorAndOpacity(FSlateColor(TextColor))
					.Font(Font(10, true, 40))
				]
			];
	}

	TSharedRef<SWidget> MakeIconBadge(
		const FString& Glyph,
		const FLinearColor& Accent,
		float SizePx,
		bool bHighlighted)
	{
		const FLinearColor Frame = bHighlighted
			? Palette::Gold
			: FLinearColor(Accent.R, Accent.G, Accent.B, FMath::Clamp(Accent.A, 0.45f, 0.95f));
		const FLinearColor Fill = bHighlighted
			? FLinearColor(0.22f, 0.17f, 0.07f, 1.f)
			: FLinearColor(Accent.R * 0.16f, Accent.G * 0.16f, Accent.B * 0.16f, 0.98f);
		const FLinearColor TextColor = bHighlighted ? Palette::GoldTitle : Accent;
		const int32 FontSize = SizePx >= 26.f ? 13 : (SizePx >= 22.f ? 11 : 10);

		return SNew(SBox)
			.WidthOverride(SizePx)
			.HeightOverride(SizePx)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(Frame)
				.Padding(FMargin(1.f))
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(Fill)
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(Glyph.IsEmpty() ? TEXT("?") : Glyph))
						.ColorAndOpacity(FSlateColor(TextColor))
						.Font(Font(FontSize, true, 20))
					]
				]
			];
	}

	TSharedRef<SWidget> MakeSectionLabel(const FString& Label, const FString& Trailing)
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Label))
				.ColorAndOpacity(FSlateColor(Palette::TextMuted))
				.Font(Font(10, true, 120))
			];

		Row->AddSlot()
			.FillWidth(1.f)
			.VAlign(VAlign_Center)
			.Padding(FMargin(10.f, 0.f))
			[
				SNew(SBox).HeightOverride(1.f)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(Palette::HairlineSoft)
				]
			];

		if (!Trailing.IsEmpty())
		{
			Row->AddSlot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Trailing))
					.ColorAndOpacity(FSlateColor(Palette::TextDim))
					.Font(Font(10, false, 60))
				];
		}

		return Row;
	}

	namespace
	{
		/** 卡片四角的短角标：两条 1px 细线拼 L，只在卡片级控件上出现 */
		TSharedRef<SWidget> MakeCorner(const FLinearColor& Color, float Length, float Thickness)
		{
			return SNew(SBox)
				.WidthOverride(Length)
				.HeightOverride(Length)
				[
					SNew(SOverlay)
					+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top)
					[
						SNew(SBox).WidthOverride(Length).HeightOverride(Thickness)
						[
							SNew(SBorder).BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush"))).BorderBackgroundColor(Color)
						]
					]
					+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top)
					[
						SNew(SBox).WidthOverride(Thickness).HeightOverride(Length)
						[
							SNew(SBorder).BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush"))).BorderBackgroundColor(Color)
						]
					]
					+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top)
					[
						SNew(SBox).WidthOverride(Length).HeightOverride(Thickness)
						[
							SNew(SBorder).BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush"))).BorderBackgroundColor(Color)
						]
					]
					+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top)
					[
						SNew(SBox).WidthOverride(Thickness).HeightOverride(Length)
						[
							SNew(SBorder).BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush"))).BorderBackgroundColor(Color)
						]
					]
					+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom)
					[
						SNew(SBox).WidthOverride(Length).HeightOverride(Thickness)
						[
							SNew(SBorder).BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush"))).BorderBackgroundColor(Color)
						]
					]
					+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom)
					[
						SNew(SBox).WidthOverride(Thickness).HeightOverride(Length)
						[
							SNew(SBorder).BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush"))).BorderBackgroundColor(Color)
						]
					]
					+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom)
					[
						SNew(SBox).WidthOverride(Length).HeightOverride(Thickness)
						[
							SNew(SBorder).BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush"))).BorderBackgroundColor(Color)
						]
					]
					+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom)
					[
						SNew(SBox).WidthOverride(Thickness).HeightOverride(Length)
						[
							SNew(SBorder).BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush"))).BorderBackgroundColor(Color)
						]
					]
				];
		}

		FSlateBrush MakeSolidBrush(const FLinearColor& Color)
		{
			FSlateBrush Brush = *FAppStyle::GetBrush(TEXT("WhiteBrush"));
			Brush.TintColor = FSlateColor(Color);
			Brush.DrawAs = ESlateBrushDrawType::Box;
			return Brush;
		}
	}

	TSharedRef<SWidget> MakePanel(TSharedRef<SWidget> Content, const FLinearColor& BorderColor, FMargin InnerPadding, bool bWithShadow)
	{
		return MakePanel(Content, BorderColor, InnerPadding, bWithShadow, true);
	}

	TSharedRef<SWidget> MakePanel(
		TSharedRef<SWidget> Content,
		const FLinearColor& BorderColor,
		FMargin InnerPadding,
		bool bWithShadow,
		bool bWithCorners)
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

		if (bWithCorners)
		{
			Core = SNew(SOverlay)
				+ SOverlay::Slot()
				[
					Core
				]
				+ SOverlay::Slot()
				[
					MakeCorner(Palette::GoldBorder, 10.f, 1.f)
				];
		}

		if (!bWithShadow)
		{
			return Core;
		}

		// 无模糊贴图时用"偏移一格的实心暗块"模拟投影：读起来仍有厚度，不会糊边
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(FMargin(4.f, 4.f, 0.f, 0.f))
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(Palette::Shadow)
					[
						SNew(SSpacer)
					]
				]
				+ SOverlay::Slot()
				.Padding(FMargin(0.f, 0.f, 4.f, 4.f))
				[
					Core
				]
			];
	}

	TSharedRef<SWidget> MakeHeaderBar(const FString& BadgeChar, const FString& Title, const FString& Subtitle, TSharedRef<SWidget> RightContent)
	{
		TSharedRef<SWidget> Badge = SNew(SBox)
			.WidthOverride(30.f)
			.HeightOverride(30.f)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(Palette::Gold)
				.Padding(FMargin(1.f))
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(FLinearColor(0.10f, 0.085f, 0.045f, 1.f))
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(BadgeChar))
						.ColorAndOpacity(FSlateColor(Palette::GoldTitle))
						.Font(Font(13, true))
					]
				]
			];

		if (BadgeChar.IsEmpty())
		{
			Badge = SNew(SSpacer);
		}

		return SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(FMargin(0.f, 0.f, 0.f, 8.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(FMargin(0.f, 0.f, 10.f, 0.f))
				[
					Badge
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Title))
					.ColorAndOpacity(FSlateColor(Palette::TextBody))
					.Font(Font(15, true, 60))
				]
				+ SHorizontalBox::Slot()
				.FillWidth(1.f)
				.VAlign(VAlign_Center)
				.Padding(FMargin(12.f, 0.f, 0.f, 0.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(Subtitle))
					.ColorAndOpacity(FSlateColor(Palette::TextDim))
					.Font(Font(10, false, 60))
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					RightContent
				]
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				MakeRule(Palette::Hairline)
			];
	}

	TSharedRef<SWidget> MakeHeaderBar(const FString& BadgeChar, const FString& Title, const FString& Subtitle)
	{
		return MakeHeaderBar(BadgeChar, Title, Subtitle, SNew(SSpacer));
	}

	TSharedRef<SWidget> MakePill(const FString& Text, const FLinearColor& Fill, const FLinearColor& TextColor)
	{
		// 标签不再靠高饱和色块区分：底色压暗，只用 1px 描边带上语义色
		FLinearColor Backdrop = Fill;
		Backdrop.A = FMath::Clamp(Fill.A * 0.55f, 0.f, 1.f);
		Backdrop.R *= 0.55f;
		Backdrop.G *= 0.55f;
		Backdrop.B *= 0.55f;

		return SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(FLinearColor(Fill.R, Fill.G, Fill.B, FMath::Clamp(Fill.A, 0.35f, 1.f)))
			.Padding(FMargin(1.f))
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(Backdrop)
				.Padding(FMargin(6.f, 1.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(Text))
					.ColorAndOpacity(FSlateColor(TextColor))
					.Font(Font(10, false, 30))
				]
			];
	}

	TSharedRef<SWidget> MakeHPBar(float Health, float MaxHealth, const FLinearColor& FillColor, float WidthPx, float HeightPx)
	{
		const float Ratio = (MaxHealth > KINDA_SMALL_NUMBER) ? FMath::Clamp(Health / MaxHealth, 0.f, 1.f) : 0.f;
		return MakeHPBar(Ratio, FillColor, WidthPx, HeightPx);
	}

	TSharedRef<SWidget> MakeHPBar(float Ratio, const FLinearColor& FillColor, float WidthPx, float HeightPx)
	{
		const float Clamped = FMath::Clamp(Ratio, 0.f, 1.f);
		const float FillWidth = FMath::Max(0.f, WidthPx * Clamped);

		return SNew(SBox)
			.WidthOverride(WidthPx)
			.HeightOverride(HeightPx)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(Palette::HairlineSoft)
				.Padding(FMargin(1.f))
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(Palette::Void)
					.Padding(FMargin(0.f))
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
						+ SHorizontalBox::Slot()
						.FillWidth(1.f)
						[
							SNew(SSpacer)
						]
					]
				]
			];
	}

	TSharedRef<SWidget> MakeActionCard(
		const FString& IndexBadge,
		const FString& MainText,
		const TArray<TSharedRef<SWidget>>& Pills,
		const FString& TrailingText,
		const FLinearColor& Accent,
		bool bEnabled,
		TFunction<FReply()> OnClick,
		const FString& DisabledReason)
	{
		TSharedRef<SHorizontalBox> Body = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(FMargin(10.f, 0.f, 10.f, 0.f))
			[
				SNew(SBox)
				.WidthOverride(20.f)
				.HeightOverride(20.f)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(bEnabled ? Accent : Palette::HairlineSoft)
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(FText::FromString(IndexBadge))
						.ColorAndOpacity(FSlateColor(bEnabled ? Palette::Void : Palette::TextDim))
						.Font(Font(10, true))
					]
				]
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.f)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(FText::FromString(MainText))
				.ColorAndOpacity(FSlateColor(bEnabled ? Palette::TextBody : Palette::TextDim))
				.Font(Font(12, false, 20))
				.AutoWrapText(true)
			];

		for (const TSharedRef<SWidget>& Pill : Pills)
		{
			Body->AddSlot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(FMargin(5.f, 0.f, 0.f, 0.f))
				[
					Pill
				];
		}

		if (!TrailingText.IsEmpty())
		{
			Body->AddSlot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(FMargin(10.f, 0.f, 0.f, 0.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(TrailingText))
					.ColorAndOpacity(FSlateColor(bEnabled ? Accent : Palette::TextDim))
					.Font(Font(10, false, 30))
				];
		}

		TSharedRef<SWidget> Card = SNew(SButton)
			.ButtonStyle(&GetRowButtonStyle())
			.ContentPadding(FMargin(0.f, 8.f))
			.IsEnabled(bEnabled)
			.OnClicked_Lambda([OnClick]() -> FReply { return OnClick ? OnClick() : FReply::Handled(); })
			[
				Body
			];

		TSharedRef<SVerticalBox> Stack = SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SBox)
					.WidthOverride(3.f)
					[
						SNew(SBorder)
						.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
						.BorderBackgroundColor(bEnabled ? Accent : Palette::HairlineSoft)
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
				.Padding(FMargin(16.f, 3.f, 8.f, 3.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(DisabledReason))
					.ColorAndOpacity(FSlateColor(Palette::Danger))
					.Font(Font(10))
					.AutoWrapText(true)
				];
		}

		return Stack;
	}

	TSharedRef<SWidget> MakeButton(
		const FString& Label,
		const FLinearColor& BgColor,
		const FLinearColor& TextColor,
		TFunction<FReply()> OnClick,
		bool bEnabled,
		FMargin Padding)
	{
		return SNew(SButton)
			.ButtonStyle(&GetRowButtonStyle())
			.ButtonColorAndOpacity(bEnabled ? BgColor : FLinearColor(0.06f, 0.07f, 0.10f, 0.85f))
			.ContentPadding(Padding)
			.IsEnabled(bEnabled)
			.OnClicked_Lambda([OnClick]() -> FReply { return OnClick ? OnClick() : FReply::Handled(); })
			[
				SNew(STextBlock)
				.Text(FText::FromString(Label))
				.ColorAndOpacity(FSlateColor(bEnabled ? TextColor : Palette::TextDim))
				.Font(Font(11, false, 30))
			];
	}

	TSharedRef<SWidget> MakePrimaryButton(const FString& Label, TFunction<FReply()> OnClick, bool bEnabled, FMargin Padding)
	{
		return SNew(SButton)
			.ButtonStyle(&GetPrimaryButtonStyle())
			.ContentPadding(Padding)
			.IsEnabled(bEnabled)
			.OnClicked_Lambda([OnClick]() -> FReply { return OnClick ? OnClick() : FReply::Handled(); })
			[
				SNew(STextBlock)
				.Text(FText::FromString(Label))
				.ColorAndOpacity(FSlateColor(bEnabled ? FLinearColor(0.08f, 0.065f, 0.030f, 1.f) : Palette::TextDim))
				.Font(Font(12, true, 60))
			];
	}

	TSharedRef<SWidget> MakeGhostButton(const FString& Label, TFunction<FReply()> OnClick, bool bEnabled, FMargin Padding)
	{
		return SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(bEnabled ? Palette::Hairline : Palette::HairlineSoft)
			.Padding(FMargin(1.f))
			[
				SNew(SButton)
				.ButtonStyle(&GetGhostButtonStyle())
				.ContentPadding(Padding)
				.IsEnabled(bEnabled)
				.OnClicked_Lambda([OnClick]() -> FReply { return OnClick ? OnClick() : FReply::Handled(); })
				[
					SNew(STextBlock)
					.Text(FText::FromString(Label))
					.ColorAndOpacity(FSlateColor(bEnabled ? Palette::TextMuted : Palette::TextDim))
					.Font(Font(11, false, 30))
				]
			];
	}

	TSharedRef<SWidget> MakeScreenFrame(
		const FString& Eyebrow,
		const FString& Title,
		const FString& Subtitle,
		TSharedRef<SWidget> HeaderRight,
		TSharedRef<SWidget> Body,
		const FString& FooterHint,
		TSharedRef<SWidget> FooterRight,
		float WidthPx)
	{
		TSharedRef<SVerticalBox> Frame = SNew(SVerticalBox)

			// 页眉：小标号 → 大标题 → 右注/动作
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Bottom)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(Eyebrow))
						.ColorAndOpacity(FSlateColor(Palette::GoldBorder))
						.Font(Font(10, true, 160))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 6.f, 0.f, 0.f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(FText::FromString(Title))
							.ColorAndOpacity(FSlateColor(Palette::TextBody))
							.Font(Font(24, true, 40))
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Bottom).Padding(FMargin(14.f, 0.f, 0.f, 4.f))
						[
							SNew(STextBlock)
							.Text(FText::FromString(Subtitle))
							.ColorAndOpacity(FSlateColor(Palette::TextDim))
							.Font(Font(11, false, 40))
						]
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(FMargin(16.f, 0.f, 0.f, 0.f))
				[
					HeaderRight
				]
			]

			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 14.f, 0.f, 16.f))
			[
				MakeRule(Palette::Hairline)
			]

			// 内容区
			+ SVerticalBox::Slot().AutoHeight()
			[
				Body
			]

			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 18.f, 0.f, 0.f))
			[
				MakeRule(Palette::Hairline)
			]

			// 页脚：左提示 / 右动作
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 10.f, 0.f, 0.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(FooterHint))
					.ColorAndOpacity(FSlateColor(Palette::TextDim))
					.Font(Font(10, false, 40))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					FooterRight
				]
			];

		return SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(Palette::Scrim)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(SBox)
				.WidthOverride(WidthPx)
				[
					MakePanel(Frame, Palette::Hairline, FMargin(26.f, 22.f), true, false)
				]
			];
	}

	TSharedRef<SWidget> MakeColumn(const FString& Label, const FString& Trailing, TSharedRef<SWidget> Content, float WidthPx)
	{
		TSharedRef<SWidget> Column = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))
			[
				MakeSectionLabel(Label, Trailing)
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				Content
			];

		if (WidthPx > 0.f)
		{
			return SNew(SBox).WidthOverride(WidthPx)[ Column ];
		}
		return Column;
	}

	namespace
	{
		void BuildTableCells(
			TSharedRef<SHorizontalBox>& Row,
			const TArray<FString>& Cells,
			const TArray<FLinearColor>& CellColors,
			const TArray<float>& Weights,
			TFunction<FReply()>* OnClickRef)
		{
			const int32 Count = Cells.Num();
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const float Weight = Weights.IsValidIndex(Index) ? Weights[Index] : 1.f;
				const FLinearColor Color = CellColors.IsValidIndex(Index) ? CellColors[Index] : Palette::TextBody;

				Row->AddSlot()
					.FillWidth(Weight)
					.VAlign(VAlign_Center)
					.Padding(FMargin(Index == 0 ? 10.f : 6.f, 0.f, 6.f, 0.f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(Cells[Index]))
						.ColorAndOpacity(FSlateColor(Color))
						.Font(Font(11, Index == 0, Index == 0 ? 10 : 0))
						.AutoWrapText(Index == 0)
					];
			}
		}
	}

	TSharedRef<SWidget> MakeTableHeader(const TArray<FString>& Columns, const TArray<float>& Weights)
	{
		TSharedRef<SHorizontalBox> Header = SNew(SHorizontalBox);
		for (int32 Index = 0; Index < Columns.Num(); ++Index)
		{
			const float Weight = Weights.IsValidIndex(Index) ? Weights[Index] : 1.f;
			Header->AddSlot()
				.FillWidth(Weight)
				.VAlign(VAlign_Center)
				.Padding(FMargin(Index == 0 ? 10.f : 6.f, 4.f, 6.f, 4.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(Columns[Index]))
					.ColorAndOpacity(FSlateColor(Palette::TextDim))
					.Font(Font(9, true, 100))
				];
		}

		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				Header
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				MakeRule(Palette::Hairline)
			];
	}

	TSharedRef<SWidget> MakeTableRow(
		const TArray<FString>& Cells,
		const TArray<FLinearColor>& CellColors,
		const TArray<float>& Weights,
		bool bSelected,
		bool bAlternate,
		TFunction<FReply()> OnClick)
	{
		TFunction<FReply()> ClickCopy = OnClick;
		TFunction<FReply()>* ClickRef = ClickCopy ? &ClickCopy : nullptr;
		(void)ClickRef;

		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		BuildTableCells(Row, Cells, CellColors, Weights, ClickRef);

		// 选中：左侧金条 + 提亮；交替底色只在"读多行表"时帮助分条
		const FLinearColor Fill = bSelected ? Palette::PanelCardSelected
			: (bAlternate ? FLinearColor(0.055f, 0.065f, 0.085f, 0.85f) : FLinearColor(0.f, 0.f, 0.f, 0.f));

		TSharedRef<SWidget> Inner = SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(Fill)
			.Padding(FMargin(0.f))
			[
				Row
			];

		if (OnClick)
		{
			Inner = SNew(SButton)
				.ButtonStyle(&GetRowButtonStyle())
				.ButtonColorAndOpacity(bSelected ? Palette::PanelCardSelected : (bAlternate ? FLinearColor(0.055f, 0.065f, 0.085f, 0.85f) : FLinearColor(0.f, 0.f, 0.f, 0.0f)))
				.ContentPadding(FMargin(0.f, 7.f))
				.OnClicked_Lambda([OnClick]() -> FReply { return OnClick(); })
				[
					Row
				];
		}

		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(2.f)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(bSelected ? Palette::Gold : FLinearColor(0.f, 0.f, 0.f, 0.f))
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				Inner
			];
	}

	TSharedRef<SWidget> MakeStatTile(const FString& Label, const FString& Value, const FString& Sub)
	{
		TSharedRef<SVerticalBox> Stack = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock)
				.Text(FText::FromString(Label))
				.ColorAndOpacity(FSlateColor(Palette::TextDim))
				.Font(Font(9, false, 100))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 3.f, 0.f, 0.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Value))
					.ColorAndOpacity(FSlateColor(Palette::TextBody))
					.Font(Font(18, true))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(FMargin(6.f, 0.f, 0.f, 2.f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(Sub))
					.ColorAndOpacity(FSlateColor(Palette::TextDim))
					.Font(Font(9))
				]
			];

		return SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(Palette::HairlineSoft)
			.Padding(FMargin(1.f))
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(Palette::Void)
				.Padding(FMargin(10.f, 7.f))
				[
					Stack
				]
			];
	}

	const FButtonStyle& GetRowButtonStyle()
	{
		static FButtonStyle Style;
		static bool bInitialized = false;
		if (!bInitialized)
		{
			bInitialized = true;
			Style.SetNormal(MakeSolidBrush(Palette::PanelCard));
			Style.SetHovered(MakeSolidBrush(Palette::PanelHover));
			Style.SetPressed(MakeSolidBrush(Palette::PanelCardSelected));
			Style.SetDisabled(MakeSolidBrush(FLinearColor(0.055f, 0.062f, 0.085f, 0.92f)));
			Style.SetNormalPadding(FMargin(0.f));
			Style.SetPressedPadding(FMargin(0.f));
		}
		return Style;
	}

	const FButtonStyle& GetPrimaryButtonStyle()
	{
		static FButtonStyle Style;
		static bool bInitialized = false;
		if (!bInitialized)
		{
			bInitialized = true;
			Style.SetNormal(MakeSolidBrush(Palette::Gold));
			Style.SetHovered(MakeSolidBrush(FLinearColor(0.960f, 0.780f, 0.380f, 1.f)));
			Style.SetPressed(MakeSolidBrush(Palette::GoldBadge));
			Style.SetDisabled(MakeSolidBrush(FLinearColor(0.140f, 0.130f, 0.100f, 1.f)));
			Style.SetNormalPadding(FMargin(0.f));
			Style.SetPressedPadding(FMargin(0.f));
		}
		return Style;
	}

	const FButtonStyle& GetGhostButtonStyle()
	{
		static FButtonStyle Style;
		static bool bInitialized = false;
		if (!bInitialized)
		{
			bInitialized = true;
			Style.SetNormal(MakeSolidBrush(FLinearColor(0.062f, 0.072f, 0.095f, 0.95f)));
			Style.SetHovered(MakeSolidBrush(FLinearColor(0.135f, 0.155f, 0.200f, 1.f)));
			Style.SetPressed(MakeSolidBrush(FLinearColor(0.100f, 0.115f, 0.150f, 1.f)));
			Style.SetDisabled(MakeSolidBrush(FLinearColor(0.040f, 0.046f, 0.060f, 0.90f)));
			Style.SetNormalPadding(FMargin(0.f));
			Style.SetPressedPadding(FMargin(0.f));
		}
		return Style;
	}
}
