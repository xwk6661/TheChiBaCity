// Copyright TheChiBaCity. All Rights Reserved.
// 单位观察面板（右键敌人/自己）：只读快照，属性/装备/状态与小队角色卡同源。

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class UTCUIManagerSubsystem;

class TCUI_API STCUnitInspectPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STCUnitInspectPanel) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UTCUIManagerSubsystem>, UIManager)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
};
