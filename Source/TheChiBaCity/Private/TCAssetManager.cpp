// Copyright TheChiBaCity. All Rights Reserved.

#include "TCAssetManager.h"
#include "AbilitySystemGlobals.h"
#include "TCLog.h"

void UTCAssetManager::StartInitialLoading()
{
	Super::StartInitialLoading();

	UAbilitySystemGlobals::Get().InitGlobalData();
	UE_LOG(LogTCCore, Log, TEXT("[AssetManager] StartInitialLoading -> InitGlobalData"));
}

UTCAssetManager& UTCAssetManager::Get()
{
	UTCAssetManager* Manager = Cast<UTCAssetManager>(UAssetManager::GetIfInitialized());
	check(Manager);
	return *Manager;
}
