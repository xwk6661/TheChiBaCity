// Copyright TheChiBaCity. All Rights Reserved.

#include "TCInputGate.h"
#include "Engine/Engine.h"
#include "Engine/World.h"

bool UTCInputGateSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}

	const UWorld* World = Cast<UWorld>(Outer);
	return World != nullptr
		&& (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

UTCInputGateSubsystem* UTCInputGateSubsystem::Get(const UObject* WorldContextObject)
{
	if (!WorldContextObject || !GEngine)
	{
		return nullptr;
	}

	UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull);
	return World ? World->GetSubsystem<UTCInputGateSubsystem>() : nullptr;
}

void UTCInputGateSubsystem::SetBlocker(FName Reason, bool bBlocked)
{
	if (Reason.IsNone())
	{
		return;
	}

	const int32 Removed = Blockers.Remove(Reason);
	if (bBlocked && Removed == 0)
	{
		Blockers.Add(Reason);
	}
}

FString UTCInputGateSubsystem::DescribeBlockers() const
{
	TArray<FString> Names;
	for (const FName& Name : Blockers)
	{
		Names.Add(Name.ToString());
	}
	return FString::Join(Names, TEXT(","));
}
