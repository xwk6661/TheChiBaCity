// Copyright TheChiBaCity. All Rights Reserved.
// 开场车卡面板：三职业（战士 / 游荡者 / 牧师）+ 姓名 → 生成玩家角色卡。
//
// 只开放动作集能支撑的三个职业（法师缺法术位与法术列表，硬做是空壳）。
// 六维由职业模板给定，玩家当前只能改姓名（点购留到后续批次），
// 但数据通道已就绪：以后要加点购，只需在这里加 +/- 并对 AbilityScores 生效。

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class UTCUIManagerSubsystem;

class TCUI_API STCCharacterCreationPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STCCharacterCreationPanel) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UTCUIManagerSubsystem>, UIManager)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	TSharedRef<SWidget> MakeClassCard(int32 ClassIndex);
	void Confirm();
	void Skip();

	TWeakObjectPtr<UTCUIManagerSubsystem> UIManager;
	int32 SelectedIndex = 0;
	FString PlayerName = TEXT("调查员");
};
