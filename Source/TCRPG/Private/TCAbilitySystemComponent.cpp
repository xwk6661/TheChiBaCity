// Copyright TheChiBaCity. All Rights Reserved.

#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCLog.h"
#include "TCGameplayAbility_Attack.h"
#include "TCGameplayTags.h"
#include "TCWorldLedgerSubsystem.h"
#include "Engine/World.h"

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

		// 双保险：句柄可能已失效（GE 实例与当前 ASC 不一致、或跨端复制导致句柄失配），
		// 只删句柄会留下"标签还在、角色永远倒地"的僵尸状态。这里再按授予标签清一次。
		if (Entry.Spec.ConditionTag.IsValid())
		{
			FGameplayTagContainer GrantedTags;
			GrantedTags.AddTag(Entry.Spec.ConditionTag);
			RemoveActiveEffectsWithGrantedTags(GrantedTags);
		}

		// 双保险：句柄可能已失效（GE 实例与当前 ASC 不一致、或跨端复制导致句柄失配），
		// 只删句柄会留下"标签还在、角色永远倒地"的僵尸状态。这里再按授予标签清一次。
		if (Entry.Spec.ConditionTag.IsValid())
		{
			FGameplayTagContainer GrantedTags;
			GrantedTags.AddTag(Entry.Spec.ConditionTag);
			RemoveActiveEffectsWithGrantedTags(GrantedTags);
		}

		// 让 UI/战况看得到"状态到期"（倒地解除后角色会自己起身，日志里也要闭环）
		if (UWorld* World = GetWorld())
		{
			if (UTCWorldLedgerSubsystem* Ledger = World->GetSubsystem<UTCWorldLedgerSubsystem>())
			{
				FTCWorldEvent Ev;
				Ev.EventTag = TCTags::WorldEvent::StatusChanged;
				Ev.InstigatorId = Entry.Spec.SourceId;
				Ev.TargetId = Entry.Spec.TargetId;
				Ev.PayloadName = Entry.Spec.StatusId;
				Ev.PayloadInt = 0;
				Ledger->EmitWorldEvent(Ev);
			}
		}

		UE_LOG(LogTCRPG, Log, TEXT("[ASC] 回合状态 %s 到期移除（目标 %s，剩余标签=%d）"),
			*Entry.Spec.StatusId.ToString(), *Entry.Spec.TargetId.ToString(),
			HasMatchingGameplayTag(Entry.Spec.ConditionTag) ? 1 : 0);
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
