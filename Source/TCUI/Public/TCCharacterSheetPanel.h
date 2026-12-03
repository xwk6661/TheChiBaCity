// Copyright TheChiBaCity. All Rights Reserved.
// 角色属性与典籍面板（[K]）：六维属性与调整值、AC 拆解、18 项 5e 技能（含 DE 内心声音名）、活跃状态与法术能力表。

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class UTCUIManagerSubsystem;

class TCUI_API STCCharacterSheetPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STCCharacterSheetPanel) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UTCUIManagerSubsystem>, UIManager)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
};
