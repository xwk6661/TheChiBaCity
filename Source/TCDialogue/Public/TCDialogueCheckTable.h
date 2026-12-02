// Copyright TheChiBaCity. All Rights Reserved.
// 检定定义表：把 .sud 的 #% CheckId 元数据映射到 5e 检定参数（唯一权威在资产，不在脚本字符串里猜）。

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TCDialogueTypes.h"
#include "TCDialogueCheckTable.generated.h"

UCLASS(BlueprintType)
class TCDIALOGUE_API UTCDialogueCheckTable : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "TC|Dialogue")
	TMap<FName, FTCDialogueCheckDef> Checks;

	const FTCDialogueCheckDef* FindCheck(FName CheckId) const;
};
