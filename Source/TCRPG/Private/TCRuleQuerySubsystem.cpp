// Copyright TheChiBaCity. All Rights Reserved.

#include "TCRuleQuerySubsystem.h"
#include "TCAbilitySystemComponent.h"
#include "TCAttributeSet.h"
#include "TCCharacterRegistrySubsystem.h"
#include "TCRuleResolver.h"
#include "TCDnDRuleLibrary.h"
#include "TCServiceRegistry.h"
#include "TCGameplayTags.h"
#include "TCSaveSubsystem.h"
#include "TCDeterministicRandom.h"
#include "TCLog.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

bool UTCRuleQuerySubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}

	const UWorld* World = Cast<UWorld>(Outer);
	return World != nullptr
		&& (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UTCRuleQuerySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	if (UTCServiceRegistry* Registry = GetWorld() ? GetWorld()->GetSubsystem<UTCServiceRegistry>() : nullptr)
	{
		Registry->RegisterService(TCServiceKeys::RuleQuery, this);
	}

	UE_LOG(LogTCRPG, Log, TEXT("[RuleQuery] 初始化完成"));
}

void UTCRuleQuerySubsystem::Deinitialize()
{
	if (UTCServiceRegistry* Registry = GetWorld() ? GetWorld()->GetSubsystem<UTCServiceRegistry>() : nullptr)
	{
		Registry->UnregisterService(TCServiceKeys::RuleQuery, this);
	}

	Super::Deinitialize();
}

UTCAbilitySystemComponent* UTCRuleQuerySubsystem::ResolveASC(const FTCEntityId& EntityId) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	if (UTCCharacterRegistrySubsystem* Registry = World->GetSubsystem<UTCCharacterRegistrySubsystem>())
	{
		return Registry->FindAbilitySystem(EntityId);
	}

	return nullptr;
}

int64 UTCRuleQuerySubsystem::GetSaveSeed() const
{
	if (const UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr)
	{
		if (const UTCSaveSubsystem* SaveSubsystem = GameInstance->GetSubsystem<UTCSaveSubsystem>())
		{
			return SaveSubsystem->GetSaveSeed();
		}
	}

	return 0;
}

int32 UTCRuleQuerySubsystem::GetAbilityModifier(const FTCEntityId& EntityId, FGameplayTag AbilityTag) const
{
	return UTCRuleResolver::GetAbilityModifierFromASC(ResolveASC(EntityId), AbilityTag);
}

int32 UTCRuleQuerySubsystem::GetSkillModifier(const FTCEntityId& EntityId, FGameplayTag SkillTag, TArray<FTCModifierBreakdown>& OutBreakdown) const
{
	return UTCRuleResolver::GetSkillModifierFromASC(ResolveASC(EntityId), SkillTag, &OutBreakdown);
}

int32 UTCRuleQuerySubsystem::GetPassiveSkillScore(const FTCEntityId& EntityId, FGameplayTag SkillTag) const
{
	const UTCAbilitySystemComponent* ASC = ResolveASC(EntityId);
	const int32 SkillMod = UTCRuleResolver::GetSkillModifierFromASC(ASC, SkillTag, nullptr);

	bool bAdvantage = false;
	bool bDisadvantage = false;
	if (ASC)
	{
		bDisadvantage = ASC->HasMatchingGameplayTag(TCTags::State::Blinded) || ASC->HasMatchingGameplayTag(TCTags::State::Prone);
	}

	return UTCDnDRuleLibrary::GetPassiveScore(SkillMod, bAdvantage, bDisadvantage);
}

int32 UTCRuleQuerySubsystem::GetEffectiveArmorClass(const FTCEntityId& EntityId, ETCCoverLevel Cover, TArray<FTCModifierBreakdown>& OutBreakdown) const
{
	const UTCAbilitySystemComponent* ASC = ResolveASC(EntityId);
	if (!ASC)
	{
		return 10 + UTCDnDRuleLibrary::GetCoverACBonus(Cover);
	}

	const int32 BaseAC = FMath::RoundToInt(ASC->GetNumericAttribute(UTCAttributeSet::GetArmorClassAttribute()));
	const int32 CoverBonus = UTCDnDRuleLibrary::GetCoverACBonus(Cover);

	OutBreakdown.Add(FTCModifierBreakdown(NSLOCTEXT("TC", "BaseAC", "基础护甲"), BaseAC));
	if (CoverBonus != 0)
	{
		OutBreakdown.Add(FTCModifierBreakdown(NSLOCTEXT("TC", "CoverAC", "掩体加值"), CoverBonus));
	}

	return BaseAC + CoverBonus;
}

bool UTCRuleQuerySubsystem::HasGameplayTag(const FTCEntityId& EntityId, FGameplayTag Tag) const
{
	const UTCAbilitySystemComponent* ASC = ResolveASC(EntityId);
	return ASC && ASC->HasMatchingGameplayTag(Tag);
}

FTCRollResult UTCRuleQuerySubsystem::ExecuteDeterministicRoll(const FTCRollRequest& Request)
{
	if (UWorld* World = GetWorld())
	{
		if (World->GetNetMode() == NM_Client)
		{
			UE_LOG(LogTCRPG, Error, TEXT("[RuleQuery] 客户端禁止执行权威掷骰（%s）"), *Request.CheckOrSkillTag.ToString());
			return FTCRollResult();
		}
	}

	TArray<FTCModifierBreakdown> Breakdown;
	int32 TotalBonus = 0;
	ETCAdvantageMode AdvMode = Request.BaseAdvMode;

	const UTCAbilitySystemComponent* ASC = ResolveASC(Request.RollerId);
	UTCRuleResolver::ComputeCheckModifiers(ASC, Request.CheckOrSkillTag, Breakdown, TotalBonus, AdvMode);

	// 显式请求的优势模式优先（例如 Help/Guidance 只加骰不加优势时仍保持 Normal）
	FTCRollRequest EffectiveRequest = Request;
	EffectiveRequest.BaseAdvMode = AdvMode;

	const int64 BaseSeed = FTCDeterministicRandom::MakeSeed(GetSaveSeed(), Request.RollerId.DeterministicGuid, Request.ContextSeedKey);
	const int64 Seed = FTCDeterministicRandom::DeriveSubSeed(BaseSeed, Request.RollerId.Id);

	FTCRollResult Result = UTCDnDRuleLibrary::RollCheck(EffectiveRequest, TotalBonus, Seed, Breakdown);

	UE_LOG(LogTCRPG, Log, TEXT("[RuleQuery] 检定 %s DC=%d 骰=%d 总=%d 成功=%d"),
		*Request.CheckOrSkillTag.ToString(), Result.DC, Result.ChosenDie, Result.FinalTotal, Result.bSuccess ? 1 : 0);

	return Result;
}
