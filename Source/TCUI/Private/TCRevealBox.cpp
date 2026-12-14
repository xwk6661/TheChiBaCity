#include "TCRevealBox.h"
#include "Rendering/SlateRenderTransform.h"

void STCRevealBox::Construct(const FArguments& InArgs)
{
	StartTimeSeconds = InArgs._StartTimeSeconds > 0.0 ? InArgs._StartTimeSeconds : FPlatformTime::Seconds();
	FadeInSeconds = FMath::Max(0.f, InArgs._FadeInSeconds);
	FadeOutSeconds = FMath::Max(0.f, InArgs._FadeOutSeconds);
	LifeSeconds = FMath::Max(0.f, InArgs._LifeSeconds);
	StartScale = FMath::Max(0.01f, InArgs._StartScale);

	if (StartScale != 1.f)
	{
		SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	}
	SetRenderOpacity(FadeInSeconds > 0.f ? 0.f : 1.f);
	SetCanTick(true);

	ChildSlot
	[
		InArgs._Content.Widget
	];
}

void STCRevealBox::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (bFinished)
	{
		return;
	}

	const double Now = FPlatformTime::Seconds();
	const float Elapsed = FMath::Max(0.f, static_cast<float>(Now - StartTimeSeconds));
	const float InAlpha = FadeInSeconds > KINDA_SMALL_NUMBER
		? FMath::Clamp(Elapsed / FadeInSeconds, 0.f, 1.f)
		: 1.f;
	const float OutAlpha = (LifeSeconds > 0.f && FadeOutSeconds > KINDA_SMALL_NUMBER)
		? FMath::Clamp((LifeSeconds - Elapsed) / FadeOutSeconds, 0.f, 1.f)
		: 1.f;
	const float Alpha = FMath::Min(InAlpha, OutAlpha);
	const float Eased = 1.f - FMath::Pow(1.f - Alpha, 3.f);

	SetRenderOpacity(Alpha);
	if (StartScale != 1.f)
	{
		const float Scale = FMath::Lerp(StartScale, 1.f, Eased);
		SetRenderTransform(FSlateRenderTransform(FScale2D(Scale)));
	}

	const bool bLifeEnded = LifeSeconds > 0.f && Elapsed >= LifeSeconds;
	const bool bRevealDone = LifeSeconds <= 0.f && Alpha >= 1.f;
	if (bLifeEnded || bRevealDone)
	{
		bFinished = true;
		SetCanTick(false);
	}
}
