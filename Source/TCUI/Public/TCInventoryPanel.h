// Copyright TheChiBaCity. All Rights Reserved.
// 背包与装备界面（[I]）：小队成员切换、四格装备槽、分类筛选、物品详情与使用/穿卸交互。

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class UTCUIManagerSubsystem;

class TCUI_API STCInventoryPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STCInventoryPanel) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UTCUIManagerSubsystem>, UIManager)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
};
