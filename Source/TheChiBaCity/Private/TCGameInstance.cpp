// Copyright TheChiBaCity. All Rights Reserved.

#include "TCGameInstance.h"
#include "AbilitySystemGlobals.h"
#include "TCLog.h"

void UTCGameInstance::Init()
{
	Super::Init();

	// GAS 全局数据必须早于任何 TargetData / GameplayCue 使用，否则打包端崩溃（docs/05 症状表首条）
	UAbilitySystemGlobals::Get().InitGlobalData();

	UE_LOG(LogTCCore, Log, TEXT("[GameInstance] InitGlobalData 完成（GAS 就绪）"));
}
