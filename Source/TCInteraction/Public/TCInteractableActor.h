// Copyright TheChiBaCity. All Rights Reserved.
// 场景多动词交互物：检视 / 开启 / 搜刮 / 撬锁 / 强攻 / 扒窃（docs/03 §2.2 第 3 条）。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TCCoreTypes.h"
#include "TCInterfaces.h"
#include "TCInteractableActor.generated.h"

class UStaticMeshComponent;

UCLASS()
class TCINTERACTION_API ATCInteractableActor : public AActor, public ITCInteractable
{
	GENERATED_BODY()

public:
	ATCInteractableActor();

	virtual void BeginPlay() override;

	// ---- ITCInteractable ----
	virtual TArray<FTCAffordanceOption> GetAffordanceOptions(const FTCEntityId& InteractorId) const override;
	virtual bool Server_ExecuteAffordance(const FTCEntityId& InteractorId, FName VerbId) override;
	virtual bool ApplyEnvironmentalEffect(FName VerbId, const FTCEntityId& InstigatorId) override;

	UFUNCTION(BlueprintImplementableEvent, Category = "TC|Interact")
	void OnAffordanceExecuted(FName VerbId, bool bSuccess);

	/** 编辑器/烘焙脚本入口：写入 EntityId 与确定性 Guid */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "TC|Identity")
	void SetEntityIdFromString(const FString& InId);

	/** 编辑器/烘焙脚本入口：按名字设置撬锁技能 Tag（如 Skill.SleightOfHand） */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "TC|Interact")
	void SetLockSkillByName(const FString& SkillTagName);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Identity")
	FTCEntityId EntityId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Interact")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Interact")
	bool bIsLocked = true;

	/** 主线防逃课门：显式禁止撬锁 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Interact")
	bool bAllowLockpick = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Interact")
	FName RequiredKeyId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Interact")
	FGameplayTag LockSkillTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Interact")
	int32 LockDC = 12;

	/** 解锁后写入的世界事实 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Interact")
	FName UnlockFact;

	/**
	 * 额外通行授权：任一事实为真时，即使没有钥匙也可以直接开启。
	 * 用于社交路线（守卫被说服 / 威吓后写入 DockGate_Passed）——否则对话成功只留下一句"进去吧"，门却打不开。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Interact")
	TArray<FName> AdditionalUnlockFacts;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Interact")
	FName LootContainerId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Interact")
	int32 ObjectAC = 12;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Interact")
	int32 ObjectHP = 20;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TC|Interact")
	TObjectPtr<UStaticMeshComponent> MeshComponent;

	/** 交互可达距离（厘米）：约 1 格，含对角邻格 */
	static constexpr float InteractReachCm = 260.f;

	/** 交互者是否在可达距离内（服务端校验，防客户端伪造远程交互 / 隔空搜刮） */
	bool IsInteractorInRange(const FTCEntityId& InteractorId) const;

	/** 交互者是否持有指定物品（共享背包 Player_Inventory 或交互者自己的容器） */
	bool InteractorHasItem(const FTCEntityId& InteractorId, FName ItemId) const;

	/** AdditionalUnlockFacts 中是否有任一事实成立（已获通行授权） */
	bool HasAnyAdditionalUnlockFact() const;

protected:
	bool Unlock(const FTCEntityId& InteractorId, FName SourceVerb);

	bool TryCheck(const FTCEntityId& InteractorId, FGameplayTag SkillTag, int32 DC, FName ContextKey) const;

	/**
	 * 战斗中执行"有攻击性"的交互（引爆油桶等）必须消耗交互者的主行动，且轮到它行动；战外不受限制。
	 * 返回 true 表示允许执行（战斗中已扣除主行动点）。
	 */
	bool TryConsumeCombatAction(const FTCEntityId& InteractorId, const FText& ActionLabel) const;

	void DetonateBarrel(const FTCEntityId& InstigatorId);
};
