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

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Interact")
	FName LootContainerId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Interact")
	int32 ObjectAC = 12;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Interact")
	int32 ObjectHP = 20;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TC|Interact")
	TObjectPtr<UStaticMeshComponent> MeshComponent;

protected:
	bool Unlock(const FTCEntityId& InteractorId, FName SourceVerb);

	bool TryCheck(const FTCEntityId& InteractorId, FGameplayTag SkillTag, int32 DC, FName ContextKey) const;

	void DetonateBarrel(const FTCEntityId& InstigatorId);
};
