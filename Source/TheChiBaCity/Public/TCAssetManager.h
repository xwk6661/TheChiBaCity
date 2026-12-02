// Copyright TheChiBaCity. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/AssetManager.h"
#include "TCAssetManager.generated.h"

UCLASS()
class THECHIBACITY_API UTCAssetManager : public UAssetManager
{
	GENERATED_BODY()

public:
	virtual void StartInitialLoading() override;

	static UTCAssetManager& Get();
};
