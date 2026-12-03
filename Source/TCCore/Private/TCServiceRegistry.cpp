// Copyright TheChiBaCity. All Rights Reserved.

#include "TCServiceRegistry.h"
#include "TCLog.h"
#include "TCInterfaces.h"
#include "Engine/World.h"

bool UTCServiceRegistry::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}

	const UWorld* World = Cast<UWorld>(Outer);
	return World != nullptr
		&& (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UTCServiceRegistry::RegisterService(FName ServiceKey, UObject* Service)
{
	if (!IsValid(Service) || ServiceKey.IsNone())
	{
		return;
	}

	if (UObject* Existing = FindService(ServiceKey))
	{
		if (Existing != Service)
		{
			UE_LOG(LogTCCore, Warning, TEXT("[ServiceRegistry] 服务键 %s 被重复注册：%s -> %s"),
				*ServiceKey.ToString(), *Existing->GetName(), *Service->GetName());
		}
	}

	Services.Add(ServiceKey, Service);
}

void UTCServiceRegistry::UnregisterService(FName ServiceKey, UObject* Service)
{
	if (UObject* Existing = FindService(ServiceKey))
	{
		if (Existing == Service)
		{
			Services.Remove(ServiceKey);
		}
	}
}

UObject* UTCServiceRegistry::FindService(FName ServiceKey) const
{
	const TObjectPtr<UObject>* Found = Services.Find(ServiceKey);
	return Found ? Found->Get() : nullptr;
}

UTCServiceRegistry* UTCServiceRegistry::Get(const UObject* WorldContextObject)
{
	if (!WorldContextObject)
	{
		return nullptr;
	}

	UWorld* World = WorldContextObject->GetWorld();
	return World ? World->GetSubsystem<UTCServiceRegistry>() : nullptr;
}

UObject* UTCServiceRegistry::FindServiceStatic(const UObject* WorldContextObject, FName ServiceKey)
{
	UTCServiceRegistry* Registry = Get(WorldContextObject);
	return Registry ? Registry->FindService(ServiceKey) : nullptr;
}

ITCGridQueryService* TCGetGridQueryService(const UObject* WorldContextObject)
{
	return Cast<ITCGridQueryService>(UTCServiceRegistry::FindServiceStatic(WorldContextObject, TCServiceKeys::GridQuery));
}

ITCRuleQueryService* TCGetRuleQueryService(const UObject* WorldContextObject)
{
	return Cast<ITCRuleQueryService>(UTCServiceRegistry::FindServiceStatic(WorldContextObject, TCServiceKeys::RuleQuery));
}

ITCWorldLedgerService* TCGetWorldLedgerService(const UObject* WorldContextObject)
{
	return Cast<ITCWorldLedgerService>(UTCServiceRegistry::FindServiceStatic(WorldContextObject, TCServiceKeys::WorldLedger));
}

ITCCombatTriggerService* TCGetCombatTriggerService(const UObject* WorldContextObject)
{
	return Cast<ITCCombatTriggerService>(UTCServiceRegistry::FindServiceStatic(WorldContextObject, TCServiceKeys::CombatTrigger));
}

ITCCombatFeedbackSink* TCGetCombatFeedbackSink(const UObject* WorldContextObject)
{
	return Cast<ITCCombatFeedbackSink>(UTCServiceRegistry::FindServiceStatic(WorldContextObject, TCServiceKeys::CombatFeedback));
}
