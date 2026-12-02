// Copyright TheChiBaCity. All Rights Reserved.

#include "TCPassiveDirector.h"
#include "TCDialogueManagerSubsystem.h"
#include "TCServiceRegistry.h"
#include "TCInterfaces.h"
#include "TCLog.h"

void UTCPassiveDirector::Initialize(UTCDialogueManagerSubsystem* InManager)
{
	Manager = InManager;
}

bool UTCPassiveDirector::EvaluatePassiveCheck(const FTCEntityId& EntityId, FGameplayTag SkillTag, int32 DC, int32& OutPassiveScore) const
{
	ITCRuleQueryService* Rules = TCGetRuleQueryService(this);
	if (!Rules)
	{
		OutPassiveScore = 0;
		return false;
	}

	OutPassiveScore = Rules->GetPassiveSkillScore(EntityId, SkillTag);
	return OutPassiveScore >= DC;
}

FText UTCPassiveDirector::ComposeInnerVoice(const FTCEntityId& EntityId, FGameplayTag SkillTag, int32 DC, const FText& SuccessLine, const FText& FailureLine) const
{
	int32 Score = 0;
	const bool bPassed = EvaluatePassiveCheck(EntityId, SkillTag, DC, Score);

	UE_LOG(LogTCDialogue, Verbose, TEXT("[Passive] %s %s 被动 %d vs DC %d -> %s"),
		*EntityId.ToString(), *SkillTag.ToString(), Score, DC, bPassed ? TEXT("PASS") : TEXT("FAIL"));

	return bPassed ? SuccessLine : FailureLine;
}
