// Copyright TheChiBaCity. All Rights Reserved.

#include "TCQuestDataAsset.h"

const FTCQuestStage* UTCQuestDataAsset::FindStage(FName StageId) const
{
	return Stages.FindByPredicate([StageId](const FTCQuestStage& Stage)
	{
		return Stage.StageId == StageId;
	});
}

FName UTCQuestDataAsset::GetFirstStageId() const
{
	return Stages.Num() > 0 ? Stages[0].StageId : NAME_None;
}

const FTCQuestStage* UTCQuestDataAsset::GetFinalStage() const
{
	return Stages.Num() > 0 ? &Stages.Last() : nullptr;
}
