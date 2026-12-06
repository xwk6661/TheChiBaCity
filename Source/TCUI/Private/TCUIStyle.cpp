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

	TSharedRef<SWidget> MakePanel(TSharedRef<SWidget> Content, const FLinearColor& BorderColor, FMargin InnerPadding, bool bWithShadow)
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

	TSharedRef<SWidget> MakeHeaderBar(const FString& BadgeChar, const FString& Title, const FString& Subtitle, TSharedRef<SWidget> RightContent)
	{
		return SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(Palette::PanelHeader)
			.Padding(FMargin(14.f, 7.f))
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

	TSharedRef<SWidget> MakeHeaderBar(const FString& BadgeChar, const FString& Title, const FString& Subtitle)
	{
		return MakeHeaderBar(BadgeChar, Title, Subtitle, SNew(SSpacer));
	}

	TSharedRef<SWidget> MakePill(const FString& Text, const FLinearColor& Fill, const FLinearColor& TextColor)
	{
		return SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(Fill)
			.Padding(FMargin(6.f, 2.f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(Text))
				.ColorAndOpacity(FSlateColor(TextColor))
			];
	}

	TSharedRef<SWidget> MakeHPBar(float Health, float MaxHealth, const FLinearColor& FillColor, float WidthPx, float HeightPx)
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

	TSharedRef<SWidget> MakeButton(
		const FString& Label,
		const FLinearColor& BgColor,
		const FLinearColor& TextColor,
		TFunction<FReply()> OnClick,
		bool bEnabled,
		FMargin Padding)
	{
		return SNew(SButton)
			.ButtonColorAndOpacity(bEnabled ? BgColor : FLinearColor(0.06f, 0.07f, 0.10f, 0.85f))
			.ContentPadding(Padding)
			.IsEnabled(bEnabled)
			.OnClicked_Lambda([OnClick]() -> FReply { return OnClick ? OnClick() : FReply::Handled(); })
			[
				SNew(STextBlock)
				.Text(FText::FromString(Label))
				.ColorAndOpacity(FSlateColor(bEnabled ? TextColor : Palette::TextDim))
			];
	}

	const FButtonStyle& GetRowButtonStyle()
	{
		static FButtonStyle Style;
		static bool bInitialized = false;
		if (!bInitialized)
		{
			bInitialized = true;

			const FSlateBrush* WhiteBrush = FAppStyle::GetBrush(TEXT("WhiteBrush"));
			auto MakeSolid = [WhiteBrush](const FLinearColor& Color)
			{
				FSlateBrush Brush = *WhiteBrush;
				Brush.TintColor = FSlateColor(Color);
				Brush.DrawAs = ESlateBrushDrawType::Box;
				return Brush;
			};

			Style.SetNormal(MakeSolid(Palette::PanelCard));
			Style.SetHovered(MakeSolid(FLinearColor(0.20f, 0.24f, 0.33f, 0.98f)));
			Style.SetPressed(MakeSolid(FLinearColor(0.26f, 0.31f, 0.42f, 1.f)));
			Style.SetDisabled(MakeSolid(FLinearColor(0.055f, 0.065f, 0.095f, 0.92f)));
			Style.SetNormalPadding(FMargin(0.f));
			Style.SetPressedPadding(FMargin(0.f));
		}
		return Style;
	}

	TSharedRef<SWidget> MakeDivider(const FLinearColor& Color, float Thickness)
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
			.Padding(FMargin(14.f, 2.f, 0.f, 2.f))
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(Text)
				.ColorAndOpacity(FSlateColor(TextColor))
				.Font(FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", FontSize))
				.AutoWrapText(true)
			];
	}
}
