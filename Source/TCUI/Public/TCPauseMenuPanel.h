// Copyright TheChiBaCity. All Rights Reserved.
// 系统暂停与存读档菜单（[Esc]）：继续、3 个手动存档位（存 / 读 / 删，覆盖与删除需二次确认）、
// 3 个自动存档位（只读）、操作快捷键说明、退出。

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
