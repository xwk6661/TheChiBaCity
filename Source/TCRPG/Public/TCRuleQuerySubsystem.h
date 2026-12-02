// Copyright TheChiBaCity. All Rights Reserved.
// ITCRuleQueryService 实现：只读直连角色 ASC，客户端调用也不会改状态。

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TCCoreTypes.h"
#include "TCInterfaces.h"
#include "TCRuleQuerySubsystem.generated.h"

class UTCAbilitySystemComponent;

UCLASS()
class TCRPG_API UTCRuleQuerySubsystem : public UWorldSubsystem, public ITCRuleQueryService
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	virtual void Deinitialize() override;

	virtual int32 GetAbilityModifier(const FTCEntityId& EntityId, FGameplayTag AbilityTag) const override;
	virtual int32 GetSkillModifier(const FTCEntityId& EntityId, FGameplayTag SkillTag, TArray<FTCModifierBreakdown>& OutBreakdown) const override;
	virtual int32 GetPassiveSkillScore(const FTCEntityId& EntityId, FGameplayTag SkillTag) const override;
	virtual int32 GetEffectiveArmorClass(const FTCEntityId& EntityId, ETCCoverLevel Cover, TArray<FTCModifierBreakdown>& OutBreakdown) const override;
	virtual bool HasGameplayTag(const FTCEntityId& EntityId, FGameplayTag Tag) const override;
	virtual FTCRollResult ExecuteDeterministicRoll(const FTCRollRequest& Request) override;

private:
	UTCAbilitySystemComponent* ResolveASC(const FTCEntityId& EntityId) const;

	int64 GetSaveSeed() const;
};
