// Copyright TheChiBaCity. All Rights Reserved.

#include "Modules/ModuleManager.h"
#include "TCLog.h"

class FTheChiBaCityModule : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override
	{
		UE_LOG(LogTCCore, Log, TEXT("[TheChiBaCity] 主壳模块启动（GameInstance / AssetManager / GameMode）"));
	}
};

IMPLEMENT_PRIMARY_GAME_MODULE(FTheChiBaCityModule, TheChiBaCity, "TheChiBaCity");
