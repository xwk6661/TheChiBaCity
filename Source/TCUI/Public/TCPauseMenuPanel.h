// Copyright TheChiBaCity. All Rights Reserved.
// 系统暂停与存读档菜单（[Esc]）：快速存档、快速读档、操作快捷键说明、退出。

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class UTCUIManagerSubsystem;

class TCUI_API STCPauseMenuPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STCPauseMenuPanel) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UTCUIManagerSubsystem>, UIManager)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
};
