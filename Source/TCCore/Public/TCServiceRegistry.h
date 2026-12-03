// Copyright TheChiBaCity. All Rights Reserved.
// 跨模块服务注册表：让 L2/L3 模块只依赖 TCCore 的接口即可取到 L1 服务，避免模块间反向 include。

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TCServiceRegistry.generated.h"

class ITCGridQueryService;
class ITCRuleQueryService;
class ITCWorldLedgerService;
class ITCCombatTriggerService;
class ITCCombatFeedbackSink;

namespace TCServiceKeys
{
	static const FName GridQuery(TEXT("TC.GridQuery"));
	static const FName RuleQuery(TEXT("TC.RuleQuery"));
	static const FName WorldLedger(TEXT("TC.WorldLedger"));
	static const FName CombatTrigger(TEXT("TC.CombatTrigger"));
	static const FName DialogueManager(TEXT("TC.DialogueManager"));
	static const FName CombatFeedback(TEXT("TC.CombatFeedback"));
}

UCLASS()
class TCCORE_API UTCServiceRegistry : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	void RegisterService(FName ServiceKey, UObject* Service);

	void UnregisterService(FName ServiceKey, UObject* Service);

	UObject* FindService(FName ServiceKey) const;

	static UTCServiceRegistry* Get(const UObject* WorldContextObject);

	static UObject* FindServiceStatic(const UObject* WorldContextObject, FName ServiceKey);

private:
	UPROPERTY()
	TMap<FName, TObjectPtr<UObject>> Services;
};

/** 便捷取用（客户端只读场景下同样可用；写操作仍由实现侧做 HasAuthority 守卫） */
TCCORE_API ITCGridQueryService* TCGetGridQueryService(const UObject* WorldContextObject);
TCCORE_API ITCRuleQueryService* TCGetRuleQueryService(const UObject* WorldContextObject);
TCCORE_API ITCWorldLedgerService* TCGetWorldLedgerService(const UObject* WorldContextObject);
TCCORE_API ITCCombatTriggerService* TCGetCombatTriggerService(const UObject* WorldContextObject);
TCCORE_API ITCCombatFeedbackSink* TCGetCombatFeedbackSink(const UObject* WorldContextObject);
