// Copyright TheChiBaCity. All Rights Reserved.
// 客户端侧对话事件：Server 下发的视图由 PlayerController 广播，UI 层自行订阅。
// 放在 TCDialogue 而非 TCCore，是因为 FTCDialogueClientView 属于对话层契约；
// TCInteraction 与 TCUI 均已依赖 TCDialogue，DAG 保持单向。

#pragma once

#include "CoreMinimal.h"
#include "TCDialogueTypes.h"

struct TCDIALOGUE_API FTCDialogueClientEvents
{
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnDialogueViewReceived, const FTCDialogueClientView&);

	/** 客户端收到对话视图（发起者与观战者共用） */
	static FOnDialogueViewReceived OnDialogueViewReceived;
};
