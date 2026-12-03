// Copyright TheChiBaCity. All Rights Reserved.
// 容器/尸体搜刮窗口（ETCModalType::Loot）：查看战利品详情、逐件拿取或全部拿取。

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class UTCUIManagerSubsystem;

class TCUI_API STCLootPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STCLootPanel) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UTCUIManagerSubsystem>, UIManager)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
};
