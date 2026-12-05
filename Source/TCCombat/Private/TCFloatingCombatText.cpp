// Copyright TheChiBaCity. All Rights Reserved.

#include "TCFloatingCombatText.h"
#include "TCCombatEffectActor.h"
#include "Components/SceneComponent.h"
#include "Components/WidgetComponent.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Engine/World.h"
#include "Engine/Engine.h"

ATCFloatingCombatText::ATCFloatingCombatText()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	bReplicates = false;
	SetCanBeDamaged(false);

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	TextWidget = CreateDefaultSubobject<UWidgetComponent>(TEXT("TextWidget"));
	TextWidget->SetupAttachment(Root);
	TextWidget->SetWidgetSpace(EWidgetSpace::Screen);
	TextWidget->SetDrawSize(FVector2D(260.f, 54.f));
	TextWidget->SetPivot(FVector2D(0.5f, 0.5f));
	TextWidget->SetDrawAtDesiredSize(false);
	TextWidget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TextWidget->SetTwoSided(true);
	TextWidget->SetBlendMode(EWidgetBlendMode::Transparent);
	TextWidget->SetTranslucentSortPriority(100);
}

ATCFloatingCombatText* ATCFloatingCombatText::Spawn(const UObject* WorldContext, const FVector& WorldLocation,
	const FText& Text, const FLinearColor& Color, int32 FontSize, float LifeTime)
{
	if (!TCCombatVFX::IsEnabled(WorldContext))
	{
		return nullptr;
	}

	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (!World)
	{
		return nullptr;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ATCFloatingCombatText* Number = World->SpawnActor<ATCFloatingCombatText>(
		ATCFloatingCombatText::StaticClass(), WorldLocation, FRotator::ZeroRotator, SpawnParams);
	if (Number)
	{
		Number->InitVisual(Text, Color, FontSize, LifeTime);
	}
	return Number;
}

void ATCFloatingCombatText::InitVisual(const FText& Text, const FLinearColor& Color, int32 FontSize, float LifeTime)
{
	BaseColor = Color;
	Duration = FMath::Max(0.2f, LifeTime);
	Elapsed = 0.f;

	if (!TextWidget)
	{
		return;
	}

	// CoreStyle 的默认字体在任何配置（含 Shipping）都可用，不依赖编辑器样式集
	const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", FMath::Clamp(FontSize, 10, 96));

	TextWidget->SetSlateWidget(
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush(TEXT("WhiteBrush")))
		.BorderBackgroundColor(FLinearColor(0.02f, 0.03f, 0.05f, 0.55f))
		.Padding(FMargin(8.f, 2.f))
		[
			SNew(STextBlock)
			.Text(Text)
			.Font(Font)
			.ColorAndOpacity(FSlateColor(Color))
			.Justification(ETextJustify::Center)
		]);

	TextWidget->SetTintColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 1.f));
	TextWidget->SetVisibility(true);
	SetLifeSpan(Duration + 0.2f);
}

void ATCFloatingCombatText::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	Elapsed += DeltaSeconds;
	const float Alpha = FMath::Clamp(Elapsed / Duration, 0.f, 1.f);

	// 上浮：先快后慢，读作"数值被打出来"
	const float RiseAlpha = 1.f - FMath::Pow(1.f - Alpha, 2.f);
	AddActorWorldOffset(FVector(0.f, 0.f, RiseSpeedCmPerSec * (1.f - RiseAlpha * 0.65f) * DeltaSeconds));

	// 后 40% 淡出
	const float Opacity = Alpha < 0.6f ? 1.f : FMath::Clamp(1.f - (Alpha - 0.6f) / 0.4f, 0.f, 1.f);
	if (TextWidget)
	{
		TextWidget->SetTintColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, Opacity));
		// 轻微放大再回落，强化"跳出来"的观感
		const float Pop = 1.f + 0.35f * FMath::Sin(FMath::Min(Alpha / 0.35f, 1.f) * HALF_PI);
		TextWidget->SetRelativeScale3D(FVector(Pop * (1.f - 0.08f * Alpha)));
	}

	if (Alpha >= 1.f)
	{
		Destroy();
	}
}
