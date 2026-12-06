// Copyright TheChiBaCity. All Rights Reserved.
// 关卡出口触发区：小队成员进入且前置事实成立时判定垂直切片"通关"（docs/04 场景规范的收口点）。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/BoxComponent.h"
#include "TCCoreTypes.h"
#include "TCExitZone.generated.h"

/**
 * 出口触发区。服务端在小队成员进入、且 RequiredFact 成立（通常是对应门已打开）时：
 * 写入 CompletionFact、广播 WorldEvent.LevelCompleted（PayloadName = ExitId），只触发一次。
 * 没有它时"开门"只是对着一个孤立的门模型点一下，切片没有真正的终点。
 */
UCLASS()
class TCINTERACTION_API ATCExitZone : public AActor
{
	GENERATED_BODY()

public:
	ATCExitZone();

	virtual void BeginPlay() override;

	/** 编辑器/烘焙脚本入口：写入 EntityId 与确定性 Guid */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "TC|Identity")
	void SetEntityIdFromString(const FString& InId);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Identity")
	FTCEntityId EntityId;

	/** 出口显示名（结算界面用） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Exit")
	FText DisplayName;

	/** 进入前必须成立的事实（通常是对应门的 UnlockFact） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Exit")
	FName RequiredFact;

	/** 通关后写入的事实；留空时自动取 <EntityId>_Cleared */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TC|Exit")
	FName CompletionFact;

	bool HasCompleted() const { return bCompleted; }

	/** 通关事实名（解析过默认值） */
	FName GetCompletionFactName() const;

	/**
	 * 服务端评估通关条件（进入触发区时自动调用）。
	 * 公开以便读档 / 脚本 / 回归在没有物理重叠帧的情况下主动结算。
	 */
	void EvaluateCompletion(const FTCEntityId& EntrantId);

protected:
	UFUNCTION()
	void HandleOverlapBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TC|Exit")
	TObjectPtr<UBoxComponent> TriggerBox;

private:
	bool bCompleted = false;
};
