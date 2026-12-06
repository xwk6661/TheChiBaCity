// Copyright TheChiBaCity. All Rights Reserved.
//
// 开场车卡面板（数据驱动）：
//   · 职业卡整表来自 `GetAllClasses()`（内置 < DT_Classes.csv < DA_ClassRoster），
//     面板按表里的条数铺卡，不再写死"三职业"——策划往表里加一条就多一张卡。
//   · 六维在职业模板上做自由加点（预算 4 点），结果写进角色卡的
//     `bOverrideAbilityScores / AbilityScores`，与 CSV/资产同一条通道。
//   · 右侧实时预览"这套配置会得到什么动作快捷栏"，让「换职业→换动作」可见，
//     而不是等进游戏才发现技能栏没变。

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "TCCharacterRoster.h"

class UTCUIManagerSubsystem;
class SVerticalBox;

class TCUI_API STCCharacterCreationPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STCCharacterCreationPanel) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UTCUIManagerSubsystem>, UIManager)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	void Rebuild();
	/** 延到下一帧重建：按钮自己的点击回调里把按钮删掉会踩到 Slate 生命周期 */
	void RequestRebuild();
	TSharedRef<SWidget> MakeClassCard(int32 ClassIndex);
	TSharedRef<SWidget> MakeScoreBlock();
	TSharedRef<SWidget> MakeHotbarPreview();
	void SelectClass(int32 ClassIndex);
	void AdjustScore(int32 AttributeIndex, int32 Delta);
	int32 RemainingPoints() const;
	void Confirm();
	void Skip();

	TWeakObjectPtr<UTCUIManagerSubsystem> UIManager;

	/** 每次加点/换职业只重建本面板自身，避免整块 HUD 刷新把面板状态重置掉 */
	TSharedPtr<SVerticalBox> RootBox;

	int32 SelectedIndex = 0;
	FString PlayerName = TEXT("调查员");
	FString BadgeChar = TEXT("查");

	/** 分点后的六维（职业模板为基准） */
	FTCAbilityScores DraftScores;
	/** 当前职业模板的原始六维，用来算"用掉了几点" */
	FTCAbilityScores TemplateScores;

	static constexpr int32 FreePointBudget = 4;
};
