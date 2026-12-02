// Copyright TheChiBaCity. All Rights Reserved.

#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCLog.h"
#include "TCGameplayAbility_Attack.h"

UTCAbilitySystemComponent::UTCAbilitySystemComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UTCAbilitySystemComponent::ConfigureForPartyMember()
{
	SetReplicationMode(EGameplayEffectReplicationMode::Mixed);
	UE_LOG(LogTCRPG, Verbose, TEXT("[ASC] %s 配置为 Mixed"), *GetNameSafe(GetOwner()));
}

void UTCAbilitySystemComponent::ConfigureForAI()
{
	SetReplicationMode(EGameplayEffectReplicationMode::Minimal);
	UE_LOG(LogTCRPG, Verbose, TEXT("[ASC] %s 配置为 Minimal"), *GetNameSafe(GetOwner()));
}

void UTCAbilitySystemComponent::RegisterTurnEffect(const FTCTurnEffectSpec& Spec, const FActiveGameplayEffectHandle& Handle)
{
	if (!Handle.IsValid())
	{
		UE_LOG(LogTCRPG, Warning, TEXT("[ASC] 登记回合状态 %s 失败：GE Handle 无效"), *Spec.StatusId.ToString());
		return;
	}

	FTCRegisteredTurnEffect Entry;
	Entry.Spec = Spec;
	Entry.Handle = Handle;
	TurnEffects.Add(Entry);

	UE_LOG(LogTCRPG, Verbose, TEXT("[ASC] 登记回合状态 %s -> %s（剩余 %d 轮，相位 %d）"),
		*Spec.StatusId.ToString(), *Spec.TargetId.ToString(), Spec.RemainingRounds, static_cast<int32>(Spec.TickPhase));
}

int32 UTCAbilitySystemComponent::TickTurnEffects(ETCTurnTickPhase Phase, const FTCEntityId& ActiveEntityId)
{
	int32 RemovedCount = 0;

	for (int32 Index = TurnEffects.Num() - 1; Index >= 0; --Index)
	{
		FTCRegisteredTurnEffect& Entry = TurnEffects[Index];

		if (Entry.Spec.TickPhase != Phase)
		{
			continue;
		}

		const bool bRelevantEntity = (Entry.Spec.TargetId == ActiveEntityId) || (Entry.Spec.SourceId == ActiveEntityId);
		if (!bRelevantEntity)
		{
			continue;
		}

		Entry.Spec.RemainingRounds -= 1;
		if (Entry.Spec.RemainingRounds > 0)
		{
			continue;
		}

		if (Entry.Handle.IsValid())
		{
			RemoveActiveGameplayEffect(Entry.Handle);
		}

		UE_LOG(LogTCRPG, Verbose, TEXT("[ASC] 回合状态 %s 到期移除"), *Entry.Spec.StatusId.ToString());
		TurnEffects.RemoveAt(Index);
		++RemovedCount;
	}

	return RemovedCount;
}

int32 UTCAbilitySystemComponent::RemoveAllConcentrationEffects()
{
	int32 RemovedCount = 0;

	for (int32 Index = TurnEffects.Num() - 1; Index >= 0; --Index)
	{
		const FTCRegisteredTurnEffect& Entry = TurnEffects[Index];
		if (!Entry.Spec.bIsConcentration)
		{
			continue;
		}

		if (Entry.Handle.IsValid())
		{
			RemoveActiveGameplayEffect(Entry.Handle);
		}
		TurnEffects.RemoveAt(Index);
		++RemovedCount;
	}

	if (RemovedCount > 0)
	{
		UE_LOG(LogTCRPG, Log, TEXT("[ASC] 专注被打断，移除 %d 个关联状态"), RemovedCount);
	}

	return RemovedCount;
}

void UTCAbilitySystemComponent::RefreshTurnResources(bool bIsSurprised)
{
	if (const UTCAttributeSet* Set = GetSet<UTCAttributeSet>())
	{
		const_cast<UTCAttributeSet*>(Set)->ResetTurnResources(bIsSurprised);
	}
}

void UTCAbilitySystemComponent::SetSkillRank(FGameplayTag SkillTag, int32 Rank)
{
	if (!SkillTag.IsValid())
	{
		return;
	}

	SkillRanks.Add(SkillTag, FMath::Max(0, Rank));
}

int32 UTCAbilitySystemComponent::GetSkillRank(FGameplayTag SkillTag) const
{
	const int32* Found = SkillRanks.Find(SkillTag);
	return Found ? *Found : 0;
}

bool UTCAbilitySystemComponent::IsProficient(FGameplayTag SkillTag) const
{
	return SkillProficiencies.Contains(SkillTag);
}

void UTCAbilitySystemComponent::GrantDefaultCombatAbilities()
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}

	if (!FindAbilitySpecFromClass(UTCGameplayAbility_Attack::StaticClass()))
	{
		FGameplayAbilitySpec Spec(UTCGameplayAbility_Attack::StaticClass(), 1, INDEX_NONE, GetOwner());
		GiveAbility(Spec);
		UE_LOG(LogTCRPG, Log, TEXT("[ASC] %s 授予默认攻击能力"), *GetNameSafe(GetOwner()));
	}
}

void UTCAbilitySystemComponent::SetPendingCombatTarget(const FTCEntityId& TargetId)
{
	PendingCombatTarget = TargetId;
}
