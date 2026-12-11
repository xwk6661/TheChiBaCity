// Copyright TheChiBaCity. All Rights Reserved.
// 战斗表现层：抛射物（烈火瓶/弩矢）与短时光闪。
// 爆炸/命中/治疗一律走真实粒子（Steam 自带 Cascade 资产），不再用"球体缩放"表达。
// 纯客户端表现，不参与任何结算；-nullrhi / -TCVisualProbes / 无头回归下全部跳过。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TCCombatEffectActor.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class UMaterialInstanceDynamic;
class UParticleSystemComponent;

/** 特效形态 */
UENUM()
enum class ETCCombatEffectMode : uint8
{
	None,
	/** 抛物线抛掷：到达终点后交给爆炸粒子并自毁 */
	Projectile,
	/** 纯光闪：无几何体，只有一盏快速衰减的点光（命中/暴击的照明反馈） */
	Flash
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

	/** 抛掷：从 From 沿抛物线飞向 To，落地后爆炸（半径 ExplosionRadiusCm） */
	void StartProjectile(const FVector& From, const FVector& To, float DurationSeconds,
		const FLinearColor& Color, float ExplosionRadiusCm, bool bAttachTrail = true);

	/** 光闪：在 Location 打一盏 Duration 内线性衰减的点光（无网格体） */
	void StartFlash(const FVector& Location, const FLinearColor& Color, float Intensity, float DurationSeconds);

private:
	UFUNCTION()
	void OnRep_Params();

	/** 依据 Params 重置动画状态（服务端初始化与客户端 OnRep 共用） */
	void ApplyParams();

	/** 抛射物落地：切粒子爆炸，进入光衰减尾段 */
	void Detonate();

	UPROPERTY(VisibleAnywhere, Category = "TC|FX")
	TObjectPtr<USceneComponent> SceneRoot;

	/** 抛射物"瓶体"：很小的一颗球，只用来表达"有个东西在飞"，不再承担爆炸 */
	UPROPERTY(VisibleAnywhere, Category = "TC|FX")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	/** 飞行拖尾（P_Fire），仅烈火瓶挂载 */
	UPROPERTY(VisibleAnywhere, Category = "TC|FX")
	TObjectPtr<UParticleSystemComponent> TrailFX;

	UPROPERTY(VisibleAnywhere, Category = "TC|FX")
	TObjectPtr<UPointLightComponent> GlowLight;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> BodyMaterial;

	UPROPERTY(ReplicatedUsing = OnRep_Params)
	FTCCombatEffectParams Params;

	float ElapsedSeconds = 0.f;

	/** 抛掷弧线的最大抬升（cm），按水平距离自适应 */
	float ArcHeightCm = 160.f;

	/** 落地后剩余的光衰减时长 */
	float FlashRemaining = 0.f;

	float FlashDuration = 0.f;

	float FlashPeakIntensity = 0.f;

	bool bDetonated = false;
};

/** 表现层统一入口：内部做无头/探针/服务端专用守卫，调用方无需重复判断 */
namespace TCCombatVFX
{
	TCCOMBAT_API bool IsEnabled(const UObject* WorldContext);

	/** 近战/远程命中：金属火花 + 短光闪；暴击额外叠一发小型爆点 */
	TCCOMBAT_API void PlayMeleeImpact(const UObject* WorldContext, const FVector& HitPoint, bool bCritical);

	/** 未命中：地面扬尘（读作"擦过去了"），不产生任何光 */
	TCCOMBAT_API void PlayMiss(const UObject* WorldContext, const FVector& NearPoint);

	/** 治疗：蒸汽光团（绿光 + P_Steam_Lit） */
	TCCOMBAT_API void PlayHeal(const UObject* WorldContext, const FVector& Center);

	/** 光耀命中：暖金火花 + 圣光蒸汽，区别于金属近战火花 */
	TCCOMBAT_API void PlayRadiantImpact(const UObject* WorldContext, const FVector& Center);

	/** 光耀豁免成功：只留一小团金色余辉，不出现地面扬尘 */
	TCCOMBAT_API void PlayRadiantFizzle(const UObject* WorldContext, const FVector& Center);

	/** 祝福/增益：脚下升起柔和金色光雾，不产生伤害观感 */
	TCCOMBAT_API void PlayBuffAura(const UObject* WorldContext, const FVector& Center);

	/** 推撞/重击：扬尘 + 少量火花 + 短促白光 */
	TCCOMBAT_API void PlayShoveImpact(const UObject* WorldContext, const FVector& Center);

	/** 爆炸：按半径换算粒子缩放，叠火焰与烟 */
	TCCOMBAT_API void PlayExplosion(const UObject* WorldContext, const FVector& Center, float RadiusCm);

	/** 炼金烈火瓶：抛射球 + 火焰拖尾 + 落点爆炸（0.35s） */
	TCCOMBAT_API void PlayFireBombThrow(const UObject* WorldContext, const FVector& From, const FVector& To);

	/** 蛇涎毒瓶：与烈火瓶同一条抛掷管线，只换成毒绿拖尾，落点小范围爆点 */
	TCCOMBAT_API void PlayPoisonVialThrow(const UObject* WorldContext, const FVector& From, const FVector& To);

	/** 远程弩矢：短促直线飞行（0.12s）后命中火花 */
	TCCOMBAT_API void PlayRangedBolt(const UObject* WorldContext, const FVector& From, const FVector& To, bool bCritical);

	// ---- 兼容旧入口（内部已改为粒子上实现，语义不变） ----
	TCCOMBAT_API void PlayProjectile(const UObject* WorldContext, const FVector& From, const FVector& To,
		float DurationSeconds, const FLinearColor& Color, float ExplosionRadiusCm);

	TCCOMBAT_API void PlayBurst(const UObject* WorldContext, const FVector& Location,
		float RadiusCm, const FLinearColor& Color, float DurationSeconds);

	TCCOMBAT_API void PlaySpark(const UObject* WorldContext, const FVector& Location, const FLinearColor& Color);
}
