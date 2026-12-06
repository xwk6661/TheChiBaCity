// Copyright TheChiBaCity. All Rights Reserved.

#include "TCPauseMenuPanel.h"
#include "TCUIManagerSubsystem.h"
#include "TCUIStyle.h"
#include "Styling/AppStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	/** 存档位行：名称 | 时间 · 地图 | 操作按钮（确认态下按钮换成"确认覆盖/删除 + 取消"） */
	TSharedRef<SWidget> MakeSlotRow(TWeakObjectPtr<UTCUIManagerSubsystem> WeakMgr, const FTCSaveSlotVM& Slot)
	{
		using namespace TCUIStyle;

		const bool bConfirming = Slot.bConfirmSave || Slot.bConfirmDelete;
		const FLinearColor LabelColor = bConfirming ? Palette::Warning : Palette::GoldTitle;
		const FLinearColor InfoColor = bConfirming ? Palette::Warning : (Slot.bExists ? Palette::TextBody : Palette::TextDim);
		const FText InfoText = bConfirming
			? FText::FromString(Slot.bConfirmSave ? TEXT("再次点击确认覆盖") : TEXT("再次点击确认删除"))
			: Slot.InfoText;

		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)

			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(12.f, 8.f, 8.f, 8.f))
			[
				SNew(SBox).WidthOverride(92.f)
				[
					SNew(STextBlock)
					.Text(Slot.Label)
					.ColorAndOpacity(FSlateColor(LabelColor))
				]
			]

			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(FMargin(0.f, 8.f))
			[
				SNew(STextBlock)
				.Text(InfoText)
				.ColorAndOpacity(FSlateColor(InfoColor))
			];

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

		auto AddButton = [&Row, &WeakMgr](const FString& Label, bool bEnabled, const FLinearColor& Bg, TFunction<FReply()> OnClick)
		{
			Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 6.f, 8.f, 6.f))
			[
				MakeButton(Label, Bg, Palette::TextBody, MoveTemp(OnClick), bEnabled, FMargin(10.f, 4.f))
			];
		};

		if (Slot.bIsAuto)
		{
			// 自动位的文件序号从 1 起（Auto_01 ~ Auto_03）
			AddButton(TEXT("读档"), Slot.bExists, Palette::PanelCard, MakeClick([](UTCUIManagerSubsystem& M, int32 Index)
			{
				M.RequestLoadAutoSlot(Index + 1);
				M.CloseModal(ETCModalType::Pause);
			}));
		}
		else if (Slot.bConfirmSave)
		{
			AddButton(TEXT("确认覆盖"), true, FLinearColor(0.62f, 0.42f, 0.08f, 1.f), MakeClick([](UTCUIManagerSubsystem& M, int32 Index)
			{
				M.RequestSaveToSlot(Index);
			}));
			AddButton(TEXT("取消"), true, Palette::PanelCard, MakeClick([](UTCUIManagerSubsystem& M, int32)
			{
				M.CancelSaveSlotConfirm();
				M.NotifyHUDStateChanged();
			}));
		}
		else if (Slot.bConfirmDelete)
		{
			AddButton(TEXT("确认删除"), true, FLinearColor(0.38f, 0.12f, 0.12f, 1.f), MakeClick([](UTCUIManagerSubsystem& M, int32 Index)
			{
				M.RequestDeleteSlot(Index);
			}));
			AddButton(TEXT("取消"), true, Palette::PanelCard, MakeClick([](UTCUIManagerSubsystem& M, int32)
			{
				M.CancelSaveSlotConfirm();
				M.NotifyHUDStateChanged();
			}));
		}
		else
		{
			AddButton(TEXT("存档"), true, Palette::PanelCard, MakeClick([](UTCUIManagerSubsystem& M, int32 Index)
			{
				M.RequestSaveToSlot(Index);
			}));
			AddButton(TEXT("读档"), Slot.bExists, Palette::PanelCard, MakeClick([](UTCUIManagerSubsystem& M, int32 Index)
			{
				M.RequestLoadSlot(Index);
				M.CloseModal(ETCModalType::Pause);
			}));
			AddButton(TEXT("删除"), Slot.bExists, Palette::PanelCard, MakeClick([](UTCUIManagerSubsystem& M, int32 Index)
			{
				M.RequestDeleteSlot(Index);
			}));
		}

		return SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
			.BorderBackgroundColor(Palette::PanelInset)
			.Padding(FMargin(0.f))
			[
				Row
			];
	}

	TSharedRef<SWidget> MakeSectionLabel(const FString& Text)
	{
		return SNew(STextBlock)
			.Text(FText::FromString(Text))
			.ColorAndOpacity(FSlateColor(TCUIStyle::Palette::TextMuted));
	}
}

void STCPauseMenuPanel::Construct(const FArguments& InArgs)
{
	using namespace TCUIStyle;

	TWeakObjectPtr<UTCUIManagerSubsystem> WeakMgr = InArgs._UIManager;

	TSharedRef<SVerticalBox> Content = SNew(SVerticalBox);

	Content->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
	[
		MakeButton(TEXT("继续冒险 [Esc]"),
			FLinearColor(0.85f, 0.65f, 0.22f, 1.f), FLinearColor(0.05f, 0.05f, 0.07f),
			[WeakMgr]() -> FReply
			{
				if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->CloseModal(ETCModalType::Pause);
				return FReply::Handled();
			})
	];

	// 存档位：3 个手动位（存 / 读 / 删）+ 3 个自动存档位（只读）
	if (UTCUIManagerSubsystem* M = WeakMgr.Get())
	{
		const TArray<FTCSaveSlotVM> Slots = M->BuildSaveSlotViews();
		if (Slots.Num() > 0)
		{
			Content->AddSlot().AutoHeight().Padding(FMargin(2.f, 2.f, 0.f, 4.f))
			[
				MakeSectionLabel(TEXT("手动存档（已有存档的位需点两次确认覆盖 / 删除）"))
			];
			for (const FTCSaveSlotVM& Slot : Slots)
			{
				if (!Slot.bIsAuto)
				{
					Content->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 4.f))
					[
						MakeSlotRow(WeakMgr, Slot)
					];
				}
			}

			Content->AddSlot().AutoHeight().Padding(FMargin(2.f, 6.f, 0.f, 4.f))
			[
				MakeSectionLabel(TEXT("自动存档（通关结算时滚动写入，只读）"))
			];
			for (const FTCSaveSlotVM& Slot : Slots)
			{
				if (Slot.bIsAuto)
				{
					Content->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 4.f))
					[
						MakeSlotRow(WeakMgr, Slot)
					];
				}
			}
		}
	}

	Content->AddSlot().AutoHeight().Padding(FMargin(0.f, 6.f, 0.f, 10.f))
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
		.BorderBackgroundColor(Palette::PanelInset)
		.Padding(FMargin(10.f, 8.f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT(
				"操作速查：\n"
				"· 左键地面：寻路 / 战中沿格移动\n"
				"· 左键敌人：接近并攻击（近战）   右键敌人：观察单位\n"
				"· [1-9]：选用战斗技能后左键目标施放（远程 / 法术不会自动靠近）\n"
				"· [Space]：结束回合 / 继续对话   [E]：交互（需在 1 格内）   [C]：小队潜行\n"
				"· [Tab] 切人   [F] 回中   [WASD/Q/R/中键] 相机\n"
				"· [I] 背包与装备   [K] 角色属性与 18 技能   [J] 任务日志\n"
				"· 战斗中无法存档；读档会先结束当前战斗")))
		.ColorAndOpacity(FSlateColor(Palette::TextMuted))
		.AutoWrapText(true)
		]
	];

	Content->AddSlot().AutoHeight()
	[
		MakeButton(TEXT("退出游戏"),
			FLinearColor(0.38f, 0.12f, 0.12f, 1.f), FLinearColor(1.f, 0.82f, 0.82f),
			[WeakMgr]() -> FReply
			{
				if (UTCUIManagerSubsystem* M = WeakMgr.Get()) M->OnQuitGameRequested.Broadcast();
				return FReply::Handled();
			})
	];

	TSharedRef<SVerticalBox> RootPanel = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeHeaderBar(TEXT("系"), TEXT("系统菜单"), TEXT("赤巴城 · 垂直切片"))
		]
	+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(16.f, 14.f))
	[
		Content
	];

	ChildSlot
	[
		SNew(SBox)
		.WidthOverride(660.f)
		[
			MakePanel(RootPanel, Palette::GoldBorder, FMargin(0.f))
		]
	];
}
