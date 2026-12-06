// Copyright TheChiBaCity. All Rights Reserved.
// 共享 CRPG Slate 视觉组件与本地化格式化辅助（暗色典籍黑曜石底 + 暖金描边 + 投影）。

#pragma once

#include "CoreMinimal.h"
#include "TCCoreTypes.h"
#include "Styling/SlateColor.h"
#include "Layout/Margin.h"

class SWidget;

namespace TCUIStyle
{
	namespace Palette
	{
		inline const FLinearColor Scrim(0.01f, 0.015f, 0.025f, 0.72f);
		inline const FLinearColor Shadow(0.f, 0.f, 0.f, 0.78f);
		inline const FLinearColor PanelDeep(0.025f, 0.032f, 0.048f, 0.96f);
		inline const FLinearColor PanelHeader(0.045f, 0.062f, 0.095f, 0.98f);
		inline const FLinearColor PanelInset(0.015f, 0.020f, 0.032f, 0.94f);
		inline const FLinearColor PanelCard(0.095f, 0.125f, 0.185f, 0.95f);
		inline const FLinearColor PanelCardSelected(0.18f, 0.22f, 0.30f, 0.98f);
		inline const FLinearColor GoldBorder(0.85f, 0.68f, 0.28f, 0.94f);
		inline const FLinearColor GoldTitle(1.0f, 0.88f, 0.42f, 1.f);
		inline const FLinearColor GoldBadge(0.65f, 0.48f, 0.16f, 0.95f);
		inline const FLinearColor MutedBorder(0.32f, 0.38f, 0.48f, 0.88f);
		inline const FLinearColor TextBody(0.95f, 0.96f, 0.98f, 1.f);
		inline const FLinearColor TextMuted(0.72f, 0.78f, 0.86f, 0.95f);
		inline const FLinearColor TextDim(0.52f, 0.56f, 0.64f, 1.f);
		inline const FLinearColor Success(0.35f, 0.92f, 0.52f, 1.f);
		inline const FLinearColor Danger(0.95f, 0.32f, 0.32f, 1.f);
		inline const FLinearColor Warning(1.0f, 0.82f, 0.25f, 1.f);
		inline const FLinearColor Stealth(0.52f, 0.74f, 1.0f, 1.f);
		inline const FLinearColor Arcane(0.68f, 0.54f, 0.98f, 1.f);
		inline const FLinearColor BonusTeal(0.24f, 0.78f, 0.72f, 1.f);
	}

	FString FormatEntityDisplayName(const FTCEntityId& Id);
	FString GetEntityBadgeChar(const FTCEntityId& Id);
	FString FormatSpeakerName(const FText& SpeakerName);
	FString FormatSkillName(const FString& SkillTagName);
	FString FormatCoverName(ETCCoverLevel Cover);
	FString FormatItemCategoryName(ETCItemCategory Cat);
	FString FormatEquipSlotName(ETCEquipSlot Slot);

	TSharedRef<SWidget> MakePanel(
		TSharedRef<SWidget> Content,
		const FLinearColor& BorderColor,
		FMargin InnerPadding = FMargin(12.f, 10.f),
		bool bWithShadow = true);

	TSharedRef<SWidget> MakeHeaderBar(
		const FString& BadgeChar,
		const FString& Title,
		const FString& Subtitle,
		TSharedRef<SWidget> RightContent);

	TSharedRef<SWidget> MakeHeaderBar(
		const FString& BadgeChar,
		const FString& Title,
		const FString& Subtitle);

	TSharedRef<SWidget> MakePill(
		const FString& Text,
		const FLinearColor& Fill,
		const FLinearColor& TextColor);

	TSharedRef<SWidget> MakeHPBar(
		float Health,
		float MaxHealth,
		const FLinearColor& FillColor,
		float WidthPx = 140.f,
		float HeightPx = 6.f);

	TSharedRef<SWidget> MakeActionCard(
		const FString& IndexBadge,
		const FString& MainText,
		const TArray<TSharedRef<SWidget>>& Pills,
		const FString& TrailingText,
		const FLinearColor& Accent,
		bool bEnabled,
		TFunction<FReply()> OnClick,
		const FString& DisabledReason = FString());

	TSharedRef<SWidget> MakeButton(
		const FString& Label,
		const FLinearColor& BgColor,
		const FLinearColor& TextColor,
		TFunction<FReply()> OnClick,
		bool bEnabled = true,
		FMargin Padding = FMargin(12.f, 6.f));

	/**
	 * 列表行专用按钮样式：默认 SButton 的悬停是引擎灰蓝，和黑曜石/暗金底不搭。
	 * 这里给「常态 / 悬停 / 按下 / 禁用」四支实心刷子，让对话选项、动词菜单这类
	 * 可点行有明确的悬停反馈（鼠标压上去就亮一格），并保留禁用态的暗色。
	 */
	const FButtonStyle& GetRowButtonStyle();

	/** 通栏窄分割线 */
	TSharedRef<SWidget> MakeDivider(const FLinearColor& Color, float Thickness = 1.f);

	/** 一句话条：左侧竖条强调色的文本块（对话当前台词用） */
	TSharedRef<SWidget> MakeAccentQuote(
		const FText& Text,
		const FLinearColor& Accent,
		const FLinearColor& TextColor,
		int32 FontSize = 17,
		bool bBold = false);
}
