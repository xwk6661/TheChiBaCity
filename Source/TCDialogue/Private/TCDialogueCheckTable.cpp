// Copyright TheChiBaCity. All Rights Reserved.

#include "TCDialogueCheckTable.h"

const FTCDialogueCheckDef* UTCDialogueCheckTable::FindCheck(FName CheckId) const
{
	return Checks.Find(CheckId);
}
