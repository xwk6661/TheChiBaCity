// Copyright TheChiBaCity. All Rights Reserved.
// 战斗全灭结算卡：失败原因 + 本局统计 + 读档 / 重开入口。

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class UTCUIManagerSubsystem;

class TCUI_API STCDefeatPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STCDefeatPanel) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UTCUIManagerSubsystem>, UIManager)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
};
