// Copyright TheChiBaCity. All Rights Reserved.
// 战斗表现层占位特效：抛射物 / 落点爆炸 / 命中火花（无美术资产时用基础球体 + 点光源表达）。
// 纯客户端表现，不参与任何结算；-nullrhi / -TCVisualProbes / 无头回归下全部跳过。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TCCombatEffectActor.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class UMaterialInstanceDynamic;

/** 特效形态 */
UENUM()
enum class ETCCombatEffectMode : uint8
{
	None,
	/** 抛物线抛掷：到达终点后自动转 Burst 爆炸 */
	Projectile,
	/** 就地膨胀并衰减的球体（爆炸 / 治疗光团） */
	Burst,
	/** 命中火花：小尺寸、短促 */
	Spark
};

/** 复制到客户端的特效参数（客户端据此在本地重放同一段动画） */
USTRUCT()
struct FTCCombatEffectParams
{
	GENERATED_BODY()

	UPROPERTY() ETCCombatEffectMode Mode = ETCCombatEffectMode::None;
	UPROPERTY() FVector StartLocation = FVector::ZeroVector;
	UPROPERTY() FVector EndLocation = FVector::ZeroVector;
	UPROPERTY() FLinearColor Color = FLinearColor(1.f, 0.55f, 0.15f, 1.f);
	UPROPERTY() float RadiusCm = 100.f;
	UPROPERTY() float DurationSeconds = 0.45f;
	UPROPERTY() bool bUseLight = true;
};

UCLASS()
class TCCOMBAT_API ATCCombatEffectActor : public AActor
{
	GENERATED_BODY()

public:
	ATCCombatEffectActor();

	virtual void Tick(float DeltaSeconds) override;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 抛掷：从 From 沿抛物线飞向 To，落地后自动爆炸（半径 ExplosionRadiusCm） */
	void StartProjectile(const FVector& From, const FVector& To, float DurationSeconds,
		const FLinearColor& Color, float ExplosionRadiusCm);

	/** 就地爆发：球体由小放大并淡出（bUseLight=false 时只出几何体，用于叠加"热核"避免重复打光） */
	void StartBurst(const FVector& Location, float RadiusCm, const FLinearColor& Color, float DurationSeconds, bool bUseLight = true);

	/** 命中火花：短促小尺寸爆发 */
	void StartSpark(const FVector& Location, const FLinearColor& Color);

private:
	UFUNCTION()
	void OnRep_Params();

	/** 依据 Params 重置动画状态（服务端初始化与客户端 OnRep 共用） */
	void ApplyParams();

	void FinishAndDestroy();

	UPROPERTY(VisibleAnywhere, Category = "TC|FX")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, Category = "TC|FX")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY(VisibleAnywhere, Category = "TC|FX")
	TObjectPtr<UPointLightComponent> GlowLight;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> BodyMaterial;

	UPROPERTY(ReplicatedUsing = OnRep_Params)
	FTCCombatEffectParams Params;

	float ElapsedSeconds = 0.f;

	/** 抛掷弧线的最大抬升（cm），按水平距离自适应 */
	float ArcHeightCm = 160.f;
};

/** 表现层统一入口：内部做无头/探针/服务端专用守卫，调用方无需重复判断 */
namespace TCCombatVFX
{
	TCCOMBAT_API bool IsEnabled(const UObject* WorldContext);

	TCCOMBAT_API void PlayProjectile(const UObject* WorldContext, const FVector& From, const FVector& To,
		float DurationSeconds, const FLinearColor& Color, float ExplosionRadiusCm);

	TCCOMBAT_API void PlayBurst(const UObject* WorldContext, const FVector& Location,
		float RadiusCm, const FLinearColor& Color, float DurationSeconds);

	TCCOMBAT_API void PlaySpark(const UObject* WorldContext, const FVector& Location, const FLinearColor& Color);

	/** 炼金烈火瓶：统一口径的抛掷（0.35s 抛物线 + 235cm 落点爆炸），战斗与演示探针共用 */
	TCCOMBAT_API void PlayFireBombThrow(const UObject* WorldContext, const FVector& From, const FVector& To);
}
