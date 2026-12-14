// 轻量 Slate 入场容器：模态/提示共用淡入 + 轻微缩放，重建 HUD 时由外部开始时间避免重复起播。

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class TCUI_API STCRevealBox : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STCRevealBox)
		: _StartTimeSeconds(0.0)
		, _FadeInSeconds(0.16f)
		, _FadeOutSeconds(0.f)
		, _LifeSeconds(0.f)
		, _StartScale(1.f)
	{
	}
		SLATE_ARGUMENT(double, StartTimeSeconds)
		SLATE_ARGUMENT(float, FadeInSeconds)
		SLATE_ARGUMENT(float, FadeOutSeconds)
		SLATE_ARGUMENT(float, LifeSeconds)
		SLATE_ARGUMENT(float, StartScale)
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	double StartTimeSeconds = 0.0;
	float FadeInSeconds = 0.16f;
	float FadeOutSeconds = 0.f;
	float LifeSeconds = 0.f;
	float StartScale = 1.f;
	bool bFinished = false;
};
