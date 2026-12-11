// Copyright TheChiBaCity. All Rights Reserved.
// 系统菜单 / 暂停面板（[Esc]）——结构改为"左存档卡片 / 右操作与速查"两栏（2026-12-06）。
//
// 存档从"一行四按钮"变成卡片：标题行（位名 + 时间/地点摘要）+ 动作行（存/读/删），
// 二次确认时整卡转为警示色并把按钮换成"确认覆盖 / 确认删除 + 取消"。
// 右栏放继续冒险（金色主按钮）、操作速查、退出游戏（危险色，独立分隔）。

#include "TCPauseMenuPanel.h"
#include "TCUIManagerSubsystem.h"
#include "TCUIStyle.h"

#include "Styling/AppStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Text/STextBlock.h"

using namespace TCUIStyle;

#define LOCTEXT_NAMESPACE "TCPauseMenu"

void STCPauseMenuPanel::Construct(const FArguments& InArgs)
{
	TWeakObjectPtr<UTCUIManagerSubsystem> WeakMgr = InArgs._UIManager;
	UTCUIManagerSubsystem* Manager = WeakMgr.Get();
	if (!Manager)
	{
		return;
	}

	const TArray<FTCSaveSlotVM> Slots = Manager->BuildSaveSlotViews();

	// ── 存档卡片 ────────────────────────────────────────────
	auto MakeSlotCard = [WeakMgr](const FTCSaveSlotVM& Slot)
	{
		const bool bConfirming = Slot.bConfirmSave || Slot.bConfirmDelete;
		const FLinearColor Frame = bConfirming
			? (Slot.bConfirmDelete ? Palette::Danger : Palette::Warning)
			: (Slot.bExists ? Palette::Hairline : Palette::HairlineSoft);

		const FText InfoText = bConfirming
			? FText::FromString(Slot.bConfirmSave ? TEXT("再次点击确认覆盖此存档") : TEXT("再次点击确认删除此存档"))
			: Slot.InfoText;

		const int32 SlotIndex = Slot.SlotIndex;
		auto MakeClick = [WeakMgr, SlotIndex](TFunction<void(UTCUIManagerSubsystem&, int32)> Handler) -> TFunction<FReply()>
		{
			return [WeakMgr, SlotIndex, Handler]() -> FReply
			{
				if (UTCUIManagerSubsystem* M = WeakMgr.Get())
				{
					Handler(*M, SlotIndex);
				}
				return FReply::Handled();
			};
		};

		TSharedRef<SHorizontalBox> Actions = SNew(SHorizontalBox);
		auto AddAction = [&Actions](const FString& Label, bool bEnabled, bool bPrimary, TFunction<FReply()> OnClick)
		{
			Actions->AddSlot().AutoWidth().Padding(FMargin(0.f, 0.f, 6.f, 0.f))
			[
				bPrimary
					? MakePrimaryButton(Label, OnClick, bEnabled, FMargin(14.f, 5.f))
					: MakeGhostButton(Label, OnClick, bEnabled, FMargin(12.f, 5.f))
			];
		};

		if (Slot.bIsAuto)
		{
			AddAction(LOCTEXT("Load", "读取").ToString(), Slot.bExists, false,
				MakeClick([](UTCUIManagerSubsystem& M, int32 Index)
				{
					M.RequestLoadAutoSlot(Index + 1);
					M.CloseModal(ETCModalType::Pause);
				}));
		}
		else if (Slot.bConfirmSave)
		{
			AddAction(LOCTEXT("Overwrite", "确认覆盖").ToString(), true, true,
				MakeClick([](UTCUIManagerSubsystem& M, int32 Index) { M.RequestSaveToSlot(Index); }));
			AddAction(LOCTEXT("Cancel", "取消").ToString(), true, false,
				MakeClick([](UTCUIManagerSubsystem& M, int32)
				{
					M.CancelSaveSlotConfirm();
					M.NotifyHUDStateChanged();
				}));
		}
		else if (Slot.bConfirmDelete)
		{
			AddAction(LOCTEXT("ConfirmDelete", "确认删除").ToString(), true, true,
				MakeClick([](UTCUIManagerSubsystem& M, int32 Index) { M.RequestDeleteSlot(Index); }));
			AddAction(LOCTEXT("Cancel", "取消").ToString(), true, false,
				MakeClick([](UTCUIManagerSubsystem& M, int32)
				{
					M.CancelSaveSlotConfirm();
					M.NotifyHUDStateChanged();
				}));
		}
		else
		{
			AddAction(LOCTEXT("Save", "存档").ToString(), true, false,
				MakeClick([](UTCUIManagerSubsystem& M, int32 Index) { M.RequestSaveToSlot(Index); }));
			AddAction(LOCTEXT("Load", "读取").ToString(), Slot.bExists, false,
				MakeClick([](UTCUIManagerSubsystem& M, int32 Index)
				{
					M.RequestLoadSlot(Index);
					M.CloseModal(ETCModalType::Pause);
				}));
			AddAction(LOCTEXT("Delete", "删除").ToString(), Slot.bExists, false,
				MakeClick([](UTCUIManagerSubsystem& M, int32 Index) { M.RequestDeleteSlot(Index); }));
		}

		return SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(Frame)
			.Padding(FMargin(1.f))
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
				.BorderBackgroundColor(bConfirming
					? FLinearColor(0.090f, 0.062f, 0.055f, 1.f)
					: Palette::PanelInset)
				.Padding(FMargin(12.f, 9.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 10.f, 0.f))
						[
							MakeKeycap(FString::FromInt(Slot.SlotIndex + 1), bConfirming)
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(STextBlock)
								.Text(Slot.Label)
								.ColorAndOpacity(FSlateColor(bConfirming ? Palette::Warning : Palette::TextBody))
								.Font(Font(11, true, 30))
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 2.f, 0.f, 0.f))
							[
								SNew(STextBlock)
								.Text(InfoText)
								.ColorAndOpacity(FSlateColor(bConfirming ? Palette::Warning
									: (Slot.bExists ? Palette::TextMuted : Palette::TextDim)))
								.Font(Font(10))
								.AutoWrapText(true)
							]
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 8.f, 0.f, 0.f))
					[
						Actions
					]
				]
			];
	};

	TSharedRef<SVerticalBox> ManualSlots = SNew(SVerticalBox);
	TSharedRef<SVerticalBox> AutoSlots = SNew(SVerticalBox);
	for (const FTCSaveSlotVM& Slot : Slots)
	{
		TSharedRef<SVerticalBox>& Target = Slot.bIsAuto ? AutoSlots : ManualSlots;
		Target->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))
		[
			MakeSlotCard(Slot)
		];
	}

	TSharedRef<SWidget> LeftColumn = MakeColumn(LOCTEXT("SaveLabel", "存 档").ToString(),
		FString::Printf(TEXT("%d 个位"), Slots.Num()),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(LOCTEXT("ManualHint", "手动存档：已有内容的位需点两次确认覆盖 / 删除").ToString()))
			.ColorAndOpacity(FSlateColor(Palette::TextDim))
			.Font(Font(9, false, 20))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 12.f))
		[
			ManualSlots
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
		[
			MakeSectionLabel(LOCTEXT("AutoLabel", "自 动 存 档").ToString(),
				LOCTEXT("AutoHint", "通关结算时滚动写入 · 只读").ToString())
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			AutoSlots
		]);

	// ── 右栏：继续 + 速查 + 退出 ─────────────────────────────
	TSharedRef<SVerticalBox> HelpLines = SNew(SVerticalBox);
	const TCHAR* Help[8] = {
		TEXT("左键地面：寻路 / 战中沿格移动"),
		TEXT("左键敌人：接近并攻击    右键敌人：观察单位"),
		TEXT("1–0：选择战斗技能后左键目标施放"),
		TEXT("Space：结束回合 / 继续对话    E：交互（1 格内）    C：潜行"),
		TEXT("Tab 切人    F 回中    WASD / Q / R / 中键：相机"),
		TEXT("I 背包    K 角色档案    J 任务日志"),
		TEXT("G 短休    H 长休（探索态，休整回满资源）"),
		TEXT("战斗中无法存档；读档会先结束当前战斗")
	};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Help); ++Index)
	{
		HelpLines->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 5.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 8.f, 0.f))
			[
				SNew(SBox).WidthOverride(3.f).HeightOverride(3.f)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
					.BorderBackgroundColor(Palette::Hairline)
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Help[Index]))
				.ColorAndOpacity(FSlateColor(Palette::TextMuted))
				.Font(Font(10))
				.AutoWrapText(true)
			]
		];
	}

	TSharedRef<SWidget> RightColumn = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 14.f))
		[
			MakePrimaryButton(LOCTEXT("Resume", "继 续 冒 险").ToString(),
				[WeakMgr]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->CloseModal(ETCModalType::Pause);
					return FReply::Handled();
				},
				true, FMargin(24.f, 11.f))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 14.f))
		[
			MakeColumn(LOCTEXT("HelpLabel", "操 作 速 查").ToString(), FString(), HelpLines)
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)[ SNew(SSpacer) ]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				// 退出是不可逆动作：给它稳定的红底，别做成和"读取/取消"一样的幽灵按钮
				MakeButton(LOCTEXT("Quit", "退出游戏").ToString(),
					FLinearColor(0.26f, 0.085f, 0.085f, 1.f), FLinearColor(1.f, 0.84f, 0.84f),
					[WeakMgr]() -> FReply
					{
						if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->OnQuitGameRequested.Broadcast();
						return FReply::Handled();
					},
					true, FMargin(14.f, 6.f))
			]
		];

	TSharedRef<SHorizontalBox> Body = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Top)
		[
			LeftColumn
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(FMargin(28.f, 0.f, 0.f, 0.f))
		[
			SNew(SBox).WidthOverride(360.f)
			[
				RightColumn
			]
		];

	ChildSlot
	[
		MakeScreenFrame(
			LOCTEXT("Eyebrow", "系 统 菜 单").ToString(),
			LOCTEXT("Title", "暂停").ToString(),
			LOCTEXT("Subtitle", "赤巴城 · 垂直切片 · 存档 3 手动 + 3 自动").ToString(),
			MakeGhostButton(LOCTEXT("Close", "关闭  Esc").ToString(),
				[WeakMgr]() -> FReply
				{
					if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->CloseModal(ETCModalType::Pause);
					return FReply::Handled();
				},
				true, FMargin(12.f, 5.f)),
			Body,
			LOCTEXT("FooterHint", "继续冒险前可先存档；读档会先结束当前战斗再恢复世界状态").ToString(),
			SNew(SBox).WidthOverride(0.f),
			960.f)
	];
}

#undef LOCTEXT_NAMESPACE
