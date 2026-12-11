// Copyright TheChiBaCity. All Rights Reserved.

#include "TCCombatEffectActor.h"
#include "TCLog.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Particles/ParticleSystem.h"
#include "Particles/ParticleSystemComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/StaticMesh.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Net/UnrealNetwork.h"

namespace
{
	/** 抛射物瓶体缩放：小到只表达"有个东西在飞"，不再冒充爆炸 */
	constexpr float ProjectileBodyScale = 0.16f;

	constexpr float ImpactLightIntensity = 900.f;
	constexpr float CritLightIntensity = 2200.f;
	constexpr float HealLightIntensity = 650.f;
	constexpr float ExplosionLightIntensity = 4200.f;

	UMaterialInterface* GetEffectBaseMaterial()
	{
		return LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}

	UWorld* ResolveWorld(const UObject* WorldContext)
	{
		return GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	}

	/** 资产缓存：TWeakObjectPtr 不持有强引用，既避免每次 LoadObject 的哈希查找，也不会阻碍 GC */
	UParticleSystem* LoadFX(const TCHAR* Path)
	{
		static TMap<FString, TWeakObjectPtr<UParticleSystem>> Cache;
		const FString Key(Path);
		if (const TWeakObjectPtr<UParticleSystem>* Found = Cache.Find(Key))
		{
			if (Found->IsValid())
			{
				return Found->Get();
			}
		}
		UParticleSystem* Loaded = LoadObject<UParticleSystem>(nullptr, Path);
		Cache.Add(Key, Loaded);
		return Loaded;
	}

	USoundBase* LoadCue(const TCHAR* Path)
	{
		static TMap<FString, TWeakObjectPtr<USoundBase>> Cache;
		const FString Key(Path);
		if (const TWeakObjectPtr<USoundBase>* Found = Cache.Find(Key))
		{
			if (Found->IsValid())
			{
				return Found->Get();
			}
		}
		USoundBase* Loaded = LoadObject<USoundBase>(nullptr, Path);
		Cache.Add(Key, Loaded);
		return Loaded;
	}

	/**
	 * 生成一次性粒子。
	 * 注意：StarterContent 里 P_Fire / P_Smoke / P_Ambient_Dust / P_Steam_Lit 是**循环发射**，
	 * 单靠 SpawnEmitterAtLocation 的 bAutoDestroy 永远不会回收（表现为"受击火花一直挂在场上"）。
	 * 因此这里强制给宿主 Actor 设 LifeSpan，无论粒子是否循环都会在指定时间后整体销毁。
	 */
	void SpawnFX(UWorld* World, const TCHAR* Path, const FVector& Location, float Scale,
		float LifeSeconds, const FRotator& Rotation = FRotator::ZeroRotator)
	{
		if (!World)
		{
			return;
		}

		UParticleSystem* FX = LoadFX(Path);
		if (!FX)
		{
			return;
		}

		// bAutoDestroy 必须保持 true：置 false 时组件不会被正确激活，粒子压根不渲染
		UParticleSystemComponent* Comp = UGameplayStatics::SpawnEmitterAtLocation(
			World, FX, Location, Rotation, FVector(FMath::Max(0.05f, Scale)), true);
		if (!Comp)
		{
			return;
		}

		// 双保险回收：
		// 1) 宿主存在时直接给宿主设 LifeSpan；
		// 2) 无论宿主是否有效，到点都强制 Deactivate + 销毁组件。
		//    （StarterContent 多个粒子是循环发射，靠 auto-destroy 永远等不到结束；
		//      而"只给宿主设 LifeSpan"在宿主归属不确定时会静默失效，电火花就会一直挂在场上。）
		Comp->bAutoDestroy = true;
		if (AActor* FxOwner = Comp->GetOwner())
		{
			FxOwner->SetLifeSpan(FMath::Max(0.2f, LifeSeconds));
		}

		TWeakObjectPtr<UParticleSystemComponent> WeakComp(Comp);
		const float CleanupDelay = FMath::Max(0.2f, LifeSeconds);
		FTimerHandle CleanupHandle;
		World->GetTimerManager().SetTimer(CleanupHandle, [WeakComp]()
		{
			UParticleSystemComponent* PSC = WeakComp.Get();
			if (!PSC)
			{
				return;
			}

			PSC->DeactivateSystem();
			PSC->KillParticlesForced();

			if (AActor* Owner = PSC->GetOwner())
			{
				Owner->SetLifeSpan(0.05f);
			}
			else
			{
				PSC->DestroyComponent();
			}
		}, CleanupDelay, false);
	}

	void PlayCueAt(UWorld* World, const TCHAR* Path, const FVector& Location, float Volume)
	{
		if (!World)
		{
			return;
		}
		if (USoundBase* Cue = LoadCue(Path))
		{
			UGameplayStatics::PlaySoundAtLocation(World, Cue, Location, Volume);
		}
	}

	// 工程内现成资产（StarterContent）：不新增任何外部资源依赖
	const TCHAR* FX_Sparks = TEXT("/Game/StarterContent/Particles/P_Sparks.P_Sparks");
	const TCHAR* FX_Explosion = TEXT("/Game/StarterContent/Particles/P_Explosion.P_Explosion");
	const TCHAR* FX_Fire = TEXT("/Game/StarterContent/Particles/P_Fire.P_Fire");
	const TCHAR* FX_Smoke = TEXT("/Game/StarterContent/Particles/P_Smoke.P_Smoke");
	const TCHAR* FX_Steam = TEXT("/Game/StarterContent/Particles/P_Steam_Lit.P_Steam_Lit");
	const TCHAR* FX_Dust = TEXT("/Game/StarterContent/Particles/P_Ambient_Dust.P_Ambient_Dust");

	const TCHAR* CUE_IMPACT = TEXT("/Game/StarterContent/Audio/Fire_Sparks01_Cue.Fire_Sparks01_Cue");
	const TCHAR* CUE_CRIT = TEXT("/Game/StarterContent/Audio/Explosion_Cue.Explosion_Cue");
	const TCHAR* CUE_HEAL = TEXT("/Game/StarterContent/Audio/Steam01_Cue.Steam01_Cue");
	const TCHAR* CUE_BLAST = TEXT("/Game/StarterContent/Audio/Explosion_Cue.Explosion_Cue");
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

	TrailFX = CreateDefaultSubobject<UParticleSystemComponent>(TEXT("TrailFX"));
	TrailFX->SetupAttachment(SceneRoot);
	TrailFX->bAutoActivate = false;
	TrailFX->SetCollisionEnabled(ECollisionEnabled::NoCollision);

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
	const FLinearColor& Color, float ExplosionRadiusCm, bool bAttachTrail)
{
	Params.Mode = ETCCombatEffectMode::Projectile;
	Params.StartLocation = From;
	Params.EndLocation = To;
	Params.Color = Color;
	Params.RadiusCm = ExplosionRadiusCm;
	Params.DurationSeconds = FMath::Max(0.12f, DurationSeconds);
	Params.bUseLight = bAttachTrail;
	ApplyParams();
}

void ATCCombatEffectActor::StartFlash(const FVector& Location, const FLinearColor& Color, float Intensity, float DurationSeconds)
{
	Params.Mode = ETCCombatEffectMode::Flash;
	Params.StartLocation = Location;
	Params.EndLocation = Location;
	Params.Color = Color;
	Params.RadiusCm = 100.f;
	Params.DurationSeconds = FMath::Max(0.05f, DurationSeconds);
	Params.bUseLight = true;
	ApplyParams();

	FlashPeakIntensity = FMath::Max(0.f, Intensity);
	FlashDuration = Params.DurationSeconds;
	FlashRemaining = FlashDuration;
	if (GlowLight)
	{
		GlowLight->SetLightColor(Color);
		GlowLight->SetIntensity(FlashPeakIntensity);
	}
}

void ATCCombatEffectActor::OnRep_Params()
{
	ApplyParams();
}

void ATCCombatEffectActor::ApplyParams()
{
	ElapsedSeconds = 0.f;
	bDetonated = false;
	FlashRemaining = 0.f;

	if (Params.Mode == ETCCombatEffectMode::None)
	{
		SetActorTickEnabled(false);
		return;
	}

	// 抛掷弧高按水平距离自适应，短投也有可见弧度
	ArcHeightCm = FMath::Clamp(FVector::Dist2D(Params.StartLocation, Params.EndLocation) * 0.26f, 90.f, 320.f);

	SetActorLocation(Params.StartLocation);

	const bool bIsProjectile = (Params.Mode == ETCCombatEffectMode::Projectile);

	if (BodyMesh)
	{
		BodyMesh->SetVisibility(bIsProjectile);

		if (bIsProjectile)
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

			BodyMesh->SetWorldScale3D(FVector(ProjectileBodyScale));
		}
	}

	if (TrailFX)
	{
		if (bIsProjectile && Params.bUseLight)
		{
			if (UParticleSystem* Trail = LoadFX(FX_Fire))
			{
				TrailFX->SetTemplate(Trail);
				TrailFX->SetRelativeScale3D(FVector(0.45f));
				TrailFX->Activate(true);
			}
		}
		else
		{
			TrailFX->Deactivate();
		}
	}

	if (GlowLight)
	{
		if (bIsProjectile)
		{
			// 飞行中的瓶体只带一点点光，落点的强光交给 Detonate
			GlowLight->SetLightColor(Params.Color);
			GlowLight->SetAttenuationRadius(380.f);
			GlowLight->SetIntensity(Params.bUseLight ? 420.f : 0.f);
		}
		else
		{
			GlowLight->SetAttenuationRadius(FMath::Max(300.f, Params.RadiusCm * 6.f));
			GlowLight->SetIntensity(0.f);
		}
	}

	SetActorTickEnabled(true);
	SetLifeSpan(Params.DurationSeconds + 2.f);
}

void ATCCombatEffectActor::Detonate()
{
	bDetonated = true;

	if (BodyMesh)
	{
		BodyMesh->SetVisibility(false);
	}
	if (TrailFX)
	{
		TrailFX->Deactivate();
	}

	// 弩矢（RadiusCm<=0）本质是"命中火花"，绝不能炸出火焰+烟——那才是火焰瓶的表现。
	// 旧实现无条件 PlayExplosion，导致每次远程射击都在目标身上堆一团火，连续开火看起来"永不熄灭"。
	if (Params.RadiusCm <= 0.f)
	{
		TCCombatVFX::PlayMeleeImpact(this, Params.EndLocation, false);
	}
	else
	{
		TCCombatVFX::PlayExplosion(this, Params.EndLocation, Params.RadiusCm);
	}

	FlashPeakIntensity = ExplosionLightIntensity;
	FlashDuration = 0.30f;
	FlashRemaining = FlashDuration;

	SetActorLocation(Params.EndLocation);
	SetLifeSpan(FlashDuration + 0.5f);
}

void ATCCombatEffectActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (Params.Mode == ETCCombatEffectMode::None)
	{
		SetActorTickEnabled(false);
		return;
	}

	// ---- 光闪尾段（爆炸落地 / 纯 Flash 模式共用） ----
	if (Params.Mode == ETCCombatEffectMode::Flash || bDetonated)
	{
		FlashRemaining -= DeltaSeconds;
		if (GlowLight)
		{
			const float Alpha = FMath::Clamp(FlashRemaining / FMath::Max(FlashDuration, KINDA_SMALL_NUMBER), 0.f, 1.f);
			GlowLight->SetIntensity(FlashPeakIntensity * FMath::Pow(Alpha, 1.7f));
		}
		if (FlashRemaining <= 0.f)
		{
			SetActorTickEnabled(false);
			Destroy();
		}
		return;
	}

	// ---- 抛射飞行 ----
	const float Duration = FMath::Max(0.05f, Params.DurationSeconds);
	ElapsedSeconds += DeltaSeconds;
	const float Alpha = FMath::Clamp(ElapsedSeconds / Duration, 0.f, 1.f);

	const FVector LinearPos = FMath::Lerp(Params.StartLocation, Params.EndLocation, Alpha);
	const float ArcOffset = FMath::Sin(Alpha * PI) * ArcHeightCm;
	SetActorLocation(LinearPos + FVector(0.f, 0.f, ArcOffset));
	AddActorLocalRotation(FRotator(0.f, 900.f * DeltaSeconds, 0.f));

	if (Alpha >= 1.f)
	{
		Detonate();
	}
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

	void PlayMeleeImpact(const UObject* WorldContext, const FVector& HitPoint, bool bCritical)
	{
		if (!IsEnabled(WorldContext))
		{
			return;
		}
		UWorld* World = ResolveWorld(WorldContext);

		SpawnFX(World, FX_Sparks, HitPoint, bCritical ? 2.1f : 1.35f, 0.5f);
		if (bCritical)
		{
			// 暴击：额外一发小爆点，读作"这一下更重"
			SpawnFX(World, FX_Explosion, HitPoint, 0.45f, 0.7f);
			SpawnFX(World, FX_Smoke, HitPoint, 0.22f, 0.8f);
		}

		if (ATCCombatEffectActor* Flash = SpawnEffect(WorldContext, HitPoint))
		{
			Flash->StartFlash(HitPoint,
				bCritical ? FLinearColor(1.f, 0.62f, 0.22f) : FLinearColor(1.f, 0.80f, 0.42f),
				bCritical ? CritLightIntensity : ImpactLightIntensity,
				bCritical ? 0.22f : 0.14f);
		}

		PlayCueAt(World, bCritical ? CUE_CRIT : CUE_IMPACT, HitPoint, bCritical ? 0.55f : 0.65f);
	}

	void PlayMiss(const UObject* WorldContext, const FVector& NearPoint)
	{
		if (!IsEnabled(WorldContext))
		{
			return;
		}
		UWorld* World = ResolveWorld(WorldContext);

		// 打空 = 脚下扬尘，不给光，避免和命中混淆
		SpawnFX(World, FX_Dust, NearPoint - FVector(0.f, 0.f, 60.f), 0.75f, 0.7f);
	}

	void PlayHeal(const UObject* WorldContext, const FVector& Center)
	{
		if (!IsEnabled(WorldContext))
		{
			return;
		}
		UWorld* World = ResolveWorld(WorldContext);

		SpawnFX(World, FX_Steam, Center, 1.0f, 0.8f);
		if (ATCCombatEffectActor* Flash = SpawnEffect(WorldContext, Center))
		{
			Flash->StartFlash(Center, FLinearColor(0.36f, 1.f, 0.62f), HealLightIntensity, 0.35f);
		}
		PlayCueAt(World, CUE_HEAL, Center, 0.45f);
	}

	void PlayRadiantImpact(const UObject* WorldContext, const FVector& Center)
	{
		if (!IsEnabled(WorldContext))
		{
			return;
		}
		UWorld* World = ResolveWorld(WorldContext);

		// 圣火以暖金爆点 + 火苗 + 光雾为主，避免 StarterContent 电火花的冷蓝色抢占观感
		SpawnFX(World, FX_Explosion, Center, 0.30f, 0.55f);
		SpawnFX(World, FX_Fire, Center, 0.60f, 0.55f);
		SpawnFX(World, FX_Steam, Center, 0.45f, 0.6f);
		if (ATCCombatEffectActor* Flash = SpawnEffect(WorldContext, Center))
		{
			Flash->StartFlash(Center, FLinearColor(1.f, 0.86f, 0.42f), 2400.f, 0.30f);
		}
		PlayCueAt(World, CUE_HEAL, Center, 0.32f);
	}

	void PlayRadiantFizzle(const UObject* WorldContext, const FVector& Center)
	{
		if (!IsEnabled(WorldContext))
		{
			return;
		}
		UWorld* World = ResolveWorld(WorldContext);

		SpawnFX(World, FX_Explosion, Center, 0.10f, 0.30f);
		SpawnFX(World, FX_Steam, Center, 0.55f, 0.5f);
		if (ATCCombatEffectActor* Flash = SpawnEffect(WorldContext, Center))
		{
			Flash->StartFlash(Center, FLinearColor(1.f, 0.86f, 0.42f), 520.f, 0.18f);
		}
	}

	void PlayBuffAura(const UObject* WorldContext, const FVector& Center)
	{
		if (!IsEnabled(WorldContext))
		{
			return;
		}
		UWorld* World = ResolveWorld(WorldContext);

		SpawnFX(World, FX_Explosion, Center - FVector(0.f, 0.f, 35.f), 0.14f, 0.45f);
		SpawnFX(World, FX_Fire, Center - FVector(0.f, 0.f, 45.f), 0.32f, 0.6f);
		SpawnFX(World, FX_Steam, Center - FVector(0.f, 0.f, 50.f), 0.9f, 0.8f);
		if (ATCCombatEffectActor* Flash = SpawnEffect(WorldContext, Center))
		{
			Flash->StartFlash(Center, FLinearColor(0.96f, 0.82f, 0.40f), 1000.f, 0.45f);
		}
		PlayCueAt(World, CUE_HEAL, Center, 0.28f);
	}

	void PlayShoveImpact(const UObject* WorldContext, const FVector& Center)
	{
		if (!IsEnabled(WorldContext))
		{
			return;
		}
		UWorld* World = ResolveWorld(WorldContext);

		SpawnFX(World, FX_Dust, Center - FVector(0.f, 0.f, 55.f), 1.35f, 0.95f);
		SpawnFX(World, FX_Sparks, Center, 1.15f, 0.55f);
		SpawnFX(World, FX_Smoke, Center - FVector(0.f, 0.f, 20.f), 0.4f, 0.7f);
		if (ATCCombatEffectActor* Flash = SpawnEffect(WorldContext, Center))
		{
			Flash->StartFlash(Center, FLinearColor(0.92f, 0.88f, 0.74f), 1100.f, 0.32f);
		}
		PlayCueAt(World, CUE_IMPACT, Center, 0.38f);
	}

	void PlayExplosion(const UObject* WorldContext, const FVector& Center, float RadiusCm)
	{
		if (!IsEnabled(WorldContext))
		{
			return;
		}
		UWorld* World = ResolveWorld(WorldContext);

		const float Scale = FMath::Clamp(RadiusCm / 180.f, 0.6f, 2.6f);
		SpawnFX(World, FX_Explosion, Center, Scale, 1.1f);
		SpawnFX(World, FX_Fire, Center, Scale * 1.1f, 0.95f);
		SpawnFX(World, FX_Smoke, Center, Scale * 1.1f, 1.2f);
		PlayCueAt(World, CUE_BLAST, Center, 0.85f);
	}

	void PlayFireBombThrow(const UObject* WorldContext, const FVector& From, const FVector& To)
	{
		PlayProjectile(WorldContext, From + FVector(0.f, 0.f, 70.f), To + FVector(0.f, 0.f, 18.f),
			0.35f, FLinearColor(1.f, 0.55f, 0.14f, 1.f), 235.f);
	}

	void PlayPoisonVialThrow(const UObject* WorldContext, const FVector& From, const FVector& To)
	{
		// 毒瓶更小更轻：飞行略短、爆点半径收一档，视觉上与烈火瓶区分开（不吃火焰色）
		PlayProjectile(WorldContext, From + FVector(0.f, 0.f, 70.f), To + FVector(0.f, 0.f, 18.f),
			0.3f, FLinearColor(0.35f, 0.95f, 0.45f, 1.f), 170.f);
	}

	void PlayRangedBolt(const UObject* WorldContext, const FVector& From, const FVector& To, bool bCritical)
	{
		(void)bCritical;
		if (!IsEnabled(WorldContext))
		{
			return;
		}
		if (ATCCombatEffectActor* Bolt = SpawnEffect(WorldContext, From))
		{
			// 弩矢不挂火焰拖尾，只留一颗快速移动的小体，命中火花由 MeleeImpact 负责
			Bolt->StartProjectile(From, To, 0.12f, FLinearColor(0.85f, 0.90f, 1.f), 0.f, false);
		}
	}

	void PlayProjectile(const UObject* WorldContext, const FVector& From, const FVector& To,
		float DurationSeconds, const FLinearColor& Color, float ExplosionRadiusCm)
	{
		if (ATCCombatEffectActor* Effect = SpawnEffect(WorldContext, From))
		{
			Effect->StartProjectile(From, To, DurationSeconds, Color, ExplosionRadiusCm, true);
			Effect->SetLifeSpan(DurationSeconds + 1.2f);
		}
	}

	void PlayBurst(const UObject* WorldContext, const FVector& Location,
		float RadiusCm, const FLinearColor& Color, float DurationSeconds)
	{
		// 旧签名语义 = "就地一团光"：改为辉光 + 粒子，不再缩放球体
		(void)DurationSeconds;
		if (!IsEnabled(WorldContext))
		{
			return;
		}
		UWorld* World = ResolveWorld(WorldContext);
		SpawnFX(World, FX_Fire, Location, FMath::Clamp(RadiusCm / 240.f, 0.2f, 1.6f), 0.8f);
		if (ATCCombatEffectActor* Flash = SpawnEffect(WorldContext, Location))
		{
			Flash->StartFlash(Location, Color, 1400.f, 0.25f);
		}
	}

	void PlaySpark(const UObject* WorldContext, const FVector& Location, const FLinearColor& Color)
	{
		(void)Color;
		PlayMeleeImpact(WorldContext, Location, false);
	}
}
