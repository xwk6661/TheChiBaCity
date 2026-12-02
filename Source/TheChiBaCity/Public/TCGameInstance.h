// Copyright TheChiBaCity. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "TCGameInstance.generated.h"

UCLASS()
class THECHIBACITY_API UTCGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	virtual void Init() override;
};
