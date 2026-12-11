// Copyright TheChiBaCity. All Rights Reserved.
// 共享 CRPG Slate 视觉组件与本地化格式化辅助。
//
// 视觉语言（2026-12-06 统一重构）："深水档案盒"——近黑的蓝底、极细的发丝边、
// 只在结构线（标题下、选中项左、分区之间）用暖金；信息靠字号与明度分层，
// 不再靠高饱和色块堆叠。
// 约定：
//   · 结构线 1px（发丝）/ 强调线 2–3px；一律直角（无贴图时硬用矩形最干净）
//   · 字号阶：24 展示 / 18 标题 / 14 正文强调 / 12 正文 / 10 说明（字距 +80）
//   · 面板 = 阴影 → 发丝外框 → 深底 → 内边距；四角短角标只用在卡片级控件

#pragma once

#include "CoreMinimal.h"
#include "TCCoreTypes.h"
#include "Styling/SlateColor.h"
#include "Fonts/SlateFontInfo.h"
#include "Layout/Margin.h"

class SWidget;

namespace TCUIStyle
{
	namespace Palette
	{
		/** 底色：比纯黑偏蓝，暗处也保留一点色相，屏幕不会读成"没画面" */
		inline const FLinearColor Void(0.030f, 0.038f, 0.055f, 1.f);
		inline const FLinearColor Scrim(0.010f, 0.014f, 0.022f, 0.78f);
		inline const FLinearColor Shadow(0.f, 0.f, 0.f, 0.62f);

		inline const FLinearColor PanelDeep(0.048f, 0.058f, 0.080f, 0.97f);
		inline const FLinearColor PanelHeader(0.072f, 0.086f, 0.115f, 0.98f);
		inline const FLinearColor PanelInset(0.030f, 0.038f, 0.054f, 0.95f);
		inline const FLinearColor PanelCard(0.084f, 0.100f, 0.135f, 0.96f);
		inline const FLinearColor PanelCardSelected(0.130f, 0.150f, 0.195f, 1.f);
		inline const FLinearColor PanelHover(0.155f, 0.180f, 0.235f, 1.f);

		/** 发丝边：只做结构分隔，几乎不抢注意力 */
		inline const FLinearColor Hairline(0.170f, 0.195f, 0.250f, 0.85f);
		inline const FLinearColor HairlineSoft(0.140f, 0.160f, 0.205f, 0.65f);

		inline const FLinearColor Gold(0.870f, 0.690f, 0.290f, 1.f);
		inline const FLinearColor GoldTitle(0.960f, 0.840f, 0.520f, 1.f);
		inline const FLinearColor GoldBadge(0.720f, 0.545f, 0.190f, 1.f);
		inline const FLinearColor GoldBorder(0.870f, 0.690f, 0.290f, 0.92f);

		inline const FLinearColor MutedBorder(0.230f, 0.260f, 0.330f, 0.90f);

		inline const FLinearColor TextBody(0.930f, 0.945f, 0.970f, 1.f);
		inline const FLinearColor TextMuted(0.690f, 0.735f, 0.800f, 1.f);
		inline const FLinearColor TextDim(0.470f, 0.510f, 0.580f, 1.f);

		inline const FLinearColor Success(0.360f, 0.760f, 0.520f, 1.f);
		inline const FLinearColor Danger(0.880f, 0.360f, 0.360f, 1.f);
		inline const FLinearColor Warning(0.930f, 0.760f, 0.330f, 1.f);
		inline const FLinearColor Stealth(0.480f, 0.700f, 0.960f, 1.f);
		inline const FLinearColor Arcane(0.660f, 0.540f, 0.940f, 1.f);
		inline const FLinearColor BonusTeal(0.300f, 0.760f, 0.740f, 1.f);
	}

	/** 统一字体入口：字号 + 粗细 + 字距（说明性小字加字距，读起来更像"刻上去的"） */
	FSlateFontInfo Font(int32 Size, bool bBold = false, int32 LetterSpacing = 0);

	FString FormatEntityDisplayName(const FTCEntityId& Id);
	FString GetEntityBadgeChar(const FTCEntityId& Id);
	/** 对话说话人徽标：NPC 用自身身份字，玩家台词回落到决策者职业徽标。 */
	FString GetDialogueSpeakerBadgeChar(const FText& SpeakerName, const FTCEntityId& DecisionOwner);
	FString FormatSpeakerName(const FText& SpeakerName);
	FString FormatSkillName(const FString& SkillTagName);
	FString FormatCoverName(ETCCoverLevel Cover);
	FString FormatItemCategoryName(ETCItemCategory Cat);
	FString FormatEquipSlotName(ETCEquipSlot Slot);

	/** 结构发丝线 */
	TSharedRef<SWidget> MakeRule(const FLinearColor& Color, float Thickness = 1.f);

	/** 文本条：左侧 3px 强调竖条 + 内容（对话台词、关键说明） */
	TSharedRef<SWidget> MakeAccentQuote(
		const FText& Text,
		const FLinearColor& Accent,
		const FLinearColor& TextColor,
		int32 FontSize = 17,
		bool bBold = false);

	/** 按键提示小方块（[1]、[Space] 这种），比纯文字更容易扫到 */
	TSharedRef<SWidget> MakeKeycap(const FString& Key, bool bHighlighted = false);

	/** 动作/物品徽标：单字方牌，边框与字色取动作强调色；高亮时切暖金 */
	TSharedRef<SWidget> MakeIconBadge(
		const FString& Glyph,
		const FLinearColor& Accent,
		float SizePx = 24.f,
		bool bHighlighted = false);

	/** 分区标题：小号大写感 + 右侧发丝线延伸 + 可选尾注 */
	TSharedRef<SWidget> MakeSectionLabel(const FString& Label, const FString& Trailing = FString());

	/** 面板外框：阴影 + 发丝外框 + 深底 + 四角短角标 */
	TSharedRef<SWidget> MakePanel(
		TSharedRef<SWidget> Content,
		const FLinearColor& BorderColor,
		FMargin InnerPadding = FMargin(12.f, 10.f),
		bool bWithShadow = true);

	/** 面板外框（角标可关，适合满屏面板） */
	TSharedRef<SWidget> MakePanel(
		TSharedRef<SWidget> Content,
		const FLinearColor& BorderColor,
		FMargin InnerPadding,
		bool bWithShadow,
		bool bWithCorners);

	/** 标题条：徽标方牌 + 标题 + 副标题 + 右侧内容 + 底部发丝线 */
	TSharedRef<SWidget> MakeHeaderBar(
		const FString& BadgeChar,
		const FString& Title,
		const FString& Subtitle,
		TSharedRef<SWidget> RightContent);

	TSharedRef<SWidget> MakeHeaderBar(
		const FString& BadgeChar,
		const FString& Title,
		const FString& Subtitle);

	/** 小标签（检定 / DC / 成功率…）：深底 + 发丝边，不用高饱和填充 */
	TSharedRef<SWidget> MakePill(
		const FString& Text,
		const FLinearColor& Fill,
		const FLinearColor& TextColor);

	/** 血量条（带底色与 1px 内描边） */
	TSharedRef<SWidget> MakeHPBar(
		float Health,
		float MaxHealth,
		const FLinearColor& FillColor,
		float WidthPx = 140.f,
		float HeightPx = 6.f);

	TSharedRef<SWidget> MakeHPBar(
		float Ratio,
		const FLinearColor& FillColor,
		float WidthPx,
		float HeightPx);

	/** 列表/选项行：左强调条 + 序号方牌 + 文本 + 尾部标签，悬停有明确反馈 */
	TSharedRef<SWidget> MakeActionCard(
		const FString& IndexBadge,
		const FString& MainText,
		const TArray<TSharedRef<SWidget>>& Pills,
		const FString& TrailingText,
		const FLinearColor& Accent,
		bool bEnabled,
		TFunction<FReply()> OnClick,
		const FString& DisabledReason = FString());

	/** 通用按钮（保留旧签名，内部已换成带悬停的样式） */
	TSharedRef<SWidget> MakeButton(
		const FString& Label,
		const FLinearColor& BgColor,
		const FLinearColor& TextColor,
		TFunction<FReply()> OnClick,
		bool bEnabled = true,
		FMargin Padding = FMargin(12.f, 6.f));

	/** 主行动按钮（暖金实底 + 深色字，一屏只该有一个） */
	TSharedRef<SWidget> MakePrimaryButton(
		const FString& Label,
		TFunction<FReply()> OnClick,
		bool bEnabled = true,
		FMargin Padding = FMargin(20.f, 9.f));

	/** 次要按钮（透明底 + 发丝边 + 悬停亮起） */
	TSharedRef<SWidget> MakeGhostButton(
		const FString& Label,
		TFunction<FReply()> OnClick,
		bool bEnabled = true,
		FMargin Padding = FMargin(14.f, 7.f));

	/** 列表行/卡片共用按钮样式：常态 / 悬停 / 按下 / 禁用 四支实心刷子 */
	const FButtonStyle& GetRowButtonStyle();

	// ── 结构件：所有全屏面板共用同一套骨架（页眉 / 分栏 / 表格 / 数值格 / 页脚） ──

	/** 满屏面板骨架：Eyebrow + 标题 + 右注 → 发丝线 → 内容区 → 页脚条 */
	TSharedRef<SWidget> MakeScreenFrame(
		const FString& Eyebrow,
		const FString& Title,
		const FString& Subtitle,
		TSharedRef<SWidget> HeaderRight,
		TSharedRef<SWidget> Body,
		const FString& FooterHint,
		TSharedRef<SWidget> FooterRight,
		float WidthPx = 1200.f);

	/** 分栏容器：分区标题 + 内嵌深底（左/中/右栏统一用这个，别各写一套） */
	TSharedRef<SWidget> MakeColumn(
		const FString& Label,
		const FString& Trailing,
		TSharedRef<SWidget> Content,
		float WidthPx = 0.f);

	/** 表头：列名（10pt 加字距）+ 底部发丝线；Weights 与列数等长 */
	TSharedRef<SWidget> MakeTableHeader(const TArray<FString>& Columns, const TArray<float>& Weights);

	/** 表格行：等权列 + 交替底色 + 悬停 + 选中金条（OnClick 为空则不可点） */
	TSharedRef<SWidget> MakeTableRow(
		const TArray<FString>& Cells,
		const TArray<FLinearColor>& CellColors,
		const TArray<float>& Weights,
		bool bSelected,
		bool bAlternate,
		TFunction<FReply()> OnClick);

	/** 数值格：小标签 + 大数字 + 可选副注（六维 / AC 拆解 / 概览都用它） */
	TSharedRef<SWidget> MakeStatTile(
		const FString& Label,
		const FString& Value,
		const FString& Sub = FString());

	/** 主按钮样式（金底） */
	const FButtonStyle& GetPrimaryButtonStyle();

	/** 幽灵按钮样式（透明底 + 发丝边） */
	const FButtonStyle& GetGhostButtonStyle();
}
