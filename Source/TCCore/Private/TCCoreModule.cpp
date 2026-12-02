// Copyright TheChiBaCity. All Rights Reserved.

#include "Modules/ModuleManager.h"
#include "TCLog.h"

class FTCCoreModule : public FDefaultModuleImpl
{
public:
	virtual void StartupModule() override
	{
		UE_LOG(LogTCCore, Log, TEXT("[TCCore] 契约层模块启动（L0）"));
	}
};

IMPLEMENT_MODULE(FTCCoreModule, TCCore)
