// Copyright TheChiBaCity. All Rights Reserved.
// 战斗跳字：伤害 / 暴击 / 未命中 / 治疗，世界空间短期存在，自动上浮淡出后销毁。
// 纯客户端表现；-nullrhi / 探针 / 专用服务端下不生成。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TCFloatingCombatText.generated.h"

class UWidgetComponent;

UCLASS()
class TCCOMBAT_API ATCFloatingCombatText : public AActor
{
	GENERATED_BODY()

public:
	ATCFloatingCombatText();

	virtual void Tick(float DeltaSeconds) override;

	/**
	 * 生成一条跳字。
	 * @param Text      显示文本（如 "-12" / "★ -23" / "未命中"）
	 * @param Color     主色
	 * @param FontSize  字号（px）
	 * @param LifeTime  存活时长（秒）
	 */
	static ATCFloatingCombatText* Spawn(const UObject* WorldContext, const FVector& WorldLocation,
		const FText& Text, const FLinearColor& Color, int32 FontSize = 30, float LifeTime = 0.9f);

private:
	void InitVisual(const FText& Text, const FLinearColor& Color, int32 FontSize, float LifeTime);

	UPROPERTY(VisibleAnywhere, Category = "TC|FX")
	TObjectPtr<UWidgetComponent> TextWidget;

	FLinearColor BaseColor = FLinearColor::White;

	float Elapsed = 0.f;

	float Duration = 0.9f;

	/** 上浮速度（cm/s） */
	float RiseSpeedCmPerSec = 95.f;
};
