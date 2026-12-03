// Copyright TheChiBaCity. All Rights Reserved.

#include "TCCombatEffectActor.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/StaticMesh.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Net/UnrealNetwork.h"

namespace
{
	constexpr float BaseSphereRadiusCm = 50.f;
	constexpr float BurstLightIntensity = 4200.f;
	constexpr float SparkLightIntensity = 1200.f;

	UMaterialInterface* GetEffectBaseMaterial()
	{
		return LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}

	UWorld* ResolveWorld(const UObject* WorldContext)
	{
		return GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	}
}

ATCCombatEffectActor::ATCCombatEffectActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickGroup = TG_PostPhysics;

	bReplicates = true;
	SetCanBeDamaged(false);

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BodyMesh"));
	BodyMesh->SetupAttachment(SceneRoot);
	BodyMesh->SetMobility(EComponentMobility::Movable);
	BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BodyMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	BodyMesh->SetGenerateOverlapEvents(false);
	BodyMesh->SetCastShadow(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMesh.Succeeded())
	{
		BodyMesh->SetStaticMesh(SphereMesh.Object);
	}

	GlowLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("GlowLight"));
	GlowLight->SetupAttachment(SceneRoot);
	GlowLight->SetMobility(EComponentMobility::Movable);
	GlowLight->SetCastShadows(false);
	GlowLight->SetAttenuationRadius(700.f);
	GlowLight->SetIntensity(0.f);
}

void ATCCombatEffectActor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATCCombatEffectActor, Params);
}

void ATCCombatEffectActor::StartProjectile(const FVector& From, const FVector& To, float DurationSeconds,
	const FLinearColor& Color, float ExplosionRadiusCm)
{
	Params.Mode = ETCCombatEffectMode::Projectile;
	Params.StartLocation = From;
	Params.EndLocation = To;
	Params.Color = Color;
	Params.RadiusCm = ExplosionRadiusCm;
	Params.DurationSeconds = FMath::Max(0.15f, DurationSeconds);
	Params.bUseLight = true;
	ApplyParams();
}

void ATCCombatEffectActor::StartBurst(const FVector& Location, float RadiusCm, const FLinearColor& Color, float DurationSeconds, bool bUseLight)
{
	Params.Mode = ETCCombatEffectMode::Burst;
	Params.StartLocation = Location;
	Params.EndLocation = Location;
	Params.Color = Color;
	Params.RadiusCm = FMath::Max(30.f, RadiusCm);
	Params.DurationSeconds = FMath::Max(0.15f, DurationSeconds);
	Params.bUseLight = bUseLight;
	ApplyParams();
}

void ATCCombatEffectActor::StartSpark(const FVector& Location, const FLinearColor& Color)
{
	Params.Mode = ETCCombatEffectMode::Spark;
	Params.StartLocation = Location;
	Params.EndLocation = Location;
	Params.Color = Color;
	Params.RadiusCm = 85.f;
	Params.DurationSeconds = 0.28f;
	Params.bUseLight = true;
	ApplyParams();
}

void ATCCombatEffectActor::OnRep_Params()
{
	ApplyParams();
}

void ATCCombatEffectActor::ApplyParams()
{
	ElapsedSeconds = 0.f;

	if (Params.Mode == ETCCombatEffectMode::None)
	{
		SetActorTickEnabled(false);
		return;
	}

	// 抛掷弧高按水平距离自适应，短投也有可见弧度
	ArcHeightCm = FMath::Clamp(FVector::Dist2D(Params.StartLocation, Params.EndLocation) * 0.28f, 130.f, 420.f);

	SetActorLocation(Params.Mode == ETCCombatEffectMode::Projectile ? Params.StartLocation : Params.EndLocation);

	if (BodyMesh)
	{
		if (!BodyMaterial)
		{
			if (UMaterialInterface* BaseMaterial = GetEffectBaseMaterial())
			{
				BodyMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, this);
				BodyMesh->SetMaterial(0, BodyMaterial);
			}
		}

		if (BodyMaterial)
		{
			// BasicShapeMaterial 的颜色参数名为 Color；同时写 BaseColor 以兼容后续替换的占位材质
			BodyMaterial->SetVectorParameterValue(TEXT("Color"), Params.Color);
			BodyMaterial->SetVectorParameterValue(TEXT("BaseColor"), Params.Color);
		}

		const float StartScale = (Params.Mode == ETCCombatEffectMode::Projectile)
			? 0.22f
			: (Params.Mode == ETCCombatEffectMode::Spark ? 0.10f : 0.18f);
		BodyMesh->SetWorldScale3D(FVector(StartScale));
		BodyMesh->SetVisibility(true);
	}

	if (GlowLight)
	{
		GlowLight->SetLightColor(Params.Color);
		GlowLight->SetAttenuationRadius(FMath::Max(300.f, Params.RadiusCm * 6.f));
		GlowLight->SetIntensity(Params.bUseLight
			? (Params.Mode == ETCCombatEffectMode::Spark ? SparkLightIntensity : BurstLightIntensity)
			: 0.f);
	}

	SetActorTickEnabled(true);
	SetLifeSpan(Params.DurationSeconds + 3.f);
}

void ATCCombatEffectActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (Params.Mode == ETCCombatEffectMode::None)
	{
		SetActorTickEnabled(false);
		return;
	}

	const float Duration = FMath::Max(0.05f, Params.DurationSeconds);
	ElapsedSeconds += DeltaSeconds;
	const float Alpha = FMath::Clamp(ElapsedSeconds / Duration, 0.f, 1.f);

	if (Params.Mode == ETCCombatEffectMode::Projectile)
	{
		const FVector LinearPos = FMath::Lerp(Params.StartLocation, Params.EndLocation, Alpha);
		const float ArcOffset = FMath::Sin(Alpha * PI) * ArcHeightCm;
		SetActorLocation(LinearPos + FVector(0.f, 0.f, ArcOffset));
		AddActorLocalRotation(FRotator(0.f, 720.f * DeltaSeconds, 0.f));

		if (BodyMesh)
		{
			const float SpinScale = 0.20f + 0.05f * Alpha;
			BodyMesh->SetWorldScale3D(FVector(SpinScale));
		}

		if (Alpha >= 1.f)
		{
			// 落地：切换为爆炸（服务端会复制该参数变更，客户端在本地重放同一段动画）
			const FVector ImpactPoint = Params.EndLocation;
			const FLinearColor ImpactColor = Params.Color;
			const float ImpactRadius = Params.RadiusCm;
			StartBurst(ImpactPoint, ImpactRadius, ImpactColor, 0.55f);
		}
		return;
	}

	const float EaseOut = 1.f - FMath::Pow(1.f - Alpha, 2.f);
	const float TargetScale = FMath::Max(0.2f, Params.RadiusCm / BaseSphereRadiusCm);

	if (Params.Mode == ETCCombatEffectMode::Spark)
	{
		// 火花：快速放大 + 收缩，读作"命中闪光"
		const float Scale = FMath::Lerp(0.10f, TargetScale, EaseOut) * (1.f - 0.45f * Alpha);
		if (BodyMesh)
		{
			BodyMesh->SetWorldScale3D(FVector(Scale));
			BodyMesh->SetWorldRotation(FRotator(Alpha * 90.f, Alpha * 180.f, 0.f));
		}
	}
	else
	{
		// 爆炸：先胀到略大于半径，再快速消散
		const float Grow = FMath::Lerp(0.18f, TargetScale * 1.08f, EaseOut);
		const float Fade = 1.f - FMath::Pow(Alpha, 3.f) * 0.92f;
		if (BodyMesh)
		{
			BodyMesh->SetWorldScale3D(FVector(Grow * Fade));
		}
	}

	if (GlowLight && Params.bUseLight)
	{
		const float BaseIntensity = (Params.Mode == ETCCombatEffectMode::Spark) ? SparkLightIntensity : BurstLightIntensity;
		GlowLight->SetIntensity(BaseIntensity * FMath::Pow(1.f - Alpha, 1.6f));
	}

	if (Alpha >= 1.f)
	{
		SetActorTickEnabled(false);
		Destroy();
	}
}

void ATCCombatEffectActor::FinishAndDestroy()
{
	SetActorTickEnabled(false);
	Destroy();
}

namespace TCCombatVFX
{
	bool IsEnabled(const UObject* WorldContext)
	{
		const UWorld* World = ResolveWorld(WorldContext);
		if (!World || World->GetNetMode() == NM_DedicatedServer)
		{
			return false;
		}

		// 无头（-nullrhi）没有渲染设备；视觉探针走 SceneCapture，不掺入战斗特效
		if (!FApp::CanEverRender() || FParse::Param(FCommandLine::Get(), TEXT("nullrhi")))
		{
			return false;
		}

		if (FParse::Param(FCommandLine::Get(), TEXT("TCVisualProbes")))
		{
			return false;
		}

		return true;
	}

	static ATCCombatEffectActor* SpawnEffect(const UObject* WorldContext, const FVector& Location)
	{
		if (!IsEnabled(WorldContext))
		{
			return nullptr;
		}

		UWorld* World = ResolveWorld(WorldContext);
		if (!World)
		{
			return nullptr;
		}

		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		return World->SpawnActor<ATCCombatEffectActor>(
			ATCCombatEffectActor::StaticClass(), Location, FRotator::ZeroRotator, SpawnParams);
	}

	void PlayProjectile(const UObject* WorldContext, const FVector& From, const FVector& To,
		float DurationSeconds, const FLinearColor& Color, float ExplosionRadiusCm)
	{
		if (ATCCombatEffectActor* Effect = SpawnEffect(WorldContext, From))
		{
			Effect->StartProjectile(From, To, DurationSeconds, Color, ExplosionRadiusCm);
			Effect->SetLifeSpan(DurationSeconds + 3.f);
		}
	}

	void PlayBurst(const UObject* WorldContext, const FVector& Location,
		float RadiusCm, const FLinearColor& Color, float DurationSeconds)
	{
		if (ATCCombatEffectActor* Shell = SpawnEffect(WorldContext, Location))
		{
			Shell->StartBurst(Location, RadiusCm, Color, DurationSeconds, true);
		}

		// 热核：同点叠一枚更小更亮、无光的球，避免大球自上而下看像一张"橙色圆盘"
		const FLinearColor CoreColor(
			FMath::Min(1.f, Color.R + 0.25f),
			FMath::Min(1.f, Color.G + 0.25f),
			FMath::Min(1.f, Color.B + 0.20f),
			1.f);
		if (ATCCombatEffectActor* Core = SpawnEffect(WorldContext, Location))
		{
			Core->StartBurst(Location, RadiusCm * 0.45f, CoreColor, DurationSeconds * 0.62f, false);
		}
	}

	void PlaySpark(const UObject* WorldContext, const FVector& Location, const FLinearColor& Color)
	{
		if (ATCCombatEffectActor* Effect = SpawnEffect(WorldContext, Location))
		{
			Effect->StartSpark(Location, Color);
		}
	}

	void PlayFireBombThrow(const UObject* WorldContext, const FVector& From, const FVector& To)
	{
		PlayProjectile(WorldContext, From + FVector(0.f, 0.f, 70.f), To + FVector(0.f, 0.f, 18.f),
			0.35f, FLinearColor(1.f, 0.55f, 0.14f, 1.f), 235.f);
	}
}
