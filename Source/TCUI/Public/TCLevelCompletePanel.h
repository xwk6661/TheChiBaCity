// Copyright TheChiBaCity. All Rights Reserved.
// 通关结算卡：路线归纳 + 本局统计；Esc / 按钮继续探索。

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class UTCUIManagerSubsystem;

class TCUI_API STCLevelCompletePanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STCLevelCompletePanel) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UTCUIManagerSubsystem>, UIManager)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
};
