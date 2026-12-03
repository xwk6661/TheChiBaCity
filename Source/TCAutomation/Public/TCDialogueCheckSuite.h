// Copyright TheChiBaCity. All Rights Reserved.
// M2 对话闭环验收：SUDS 导入资产加载、被动内心旁白、白色锁态/解锁、越权拦截与红色失败入战。

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TCRegressionSuite.h"
#include "TCDialogueCheckSuite.generated.h"

UCLASS()
class TCAUTOMATION_API UTCDialogueCheckSuite : public UObject, public ITCRegressionSuite
{
	GENERATED_BODY()

public:
	virtual FString GetSuiteName() const override { return TEXT("VS_DialogueWhiteLockAndUnlock"); }
	virtual bool RunSuite(UWorld* World, FString& OutDetails) override;
};
