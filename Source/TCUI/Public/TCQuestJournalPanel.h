// Copyright TheChiBaCity. All Rights Reserved.
// 任务日志与线索档案面板（[J]）：主支线任务阶段、已发现物证、NPC 警戒态度。

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class UTCUIManagerSubsystem;

class TCUI_API STCQuestJournalPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STCQuestJournalPanel) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UTCUIManagerSubsystem>, UIManager)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
};
