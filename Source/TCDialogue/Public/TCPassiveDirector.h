// Copyright TheChiBaCity. All Rights Reserved.
// 被动内心旁白导演：按 5e 被动分数公式产出 DE 式直觉台词（对话内插话 + 探索靠近气泡）。

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TCCoreTypes.h"
#include "TCPassiveDirector.generated.h"

class UTCDialogueManagerSubsystem;

UCLASS()
class TCDIALOGUE_API UTCPassiveDirector : public UObject
{
	GENERATED_BODY()

public:
	void Initialize(UTCDialogueManagerSubsystem* InManager);

	/** 判定被动检定是否通过：10 + SkillMod ± 5 >= DC */
	bool EvaluatePassiveCheck(const FTCEntityId& EntityId, FGameplayTag SkillTag, int32 DC, int32& OutPassiveScore) const;

	/** 生成一条内心旁白（无 SUDS 资产时也可用于探索气泡） */
	FText ComposeInnerVoice(const FTCEntityId& EntityId, FGameplayTag SkillTag, int32 DC, const FText& SuccessLine, const FText& FailureLine) const;

private:
	TWeakObjectPtr<UTCDialogueManagerSubsystem> Manager;
};
