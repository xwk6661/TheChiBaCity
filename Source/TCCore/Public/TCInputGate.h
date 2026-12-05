// Copyright TheChiBaCity. All Rights Reserved.
// UI 输入闸门：L0 最小状态容器，让 L3 的 UI 关闭世界输入、L2 的 PlayerController 只读查询，
// 避免 TCInteraction（L2）反向依赖 TCUI（L3）。纯"是否阻塞"的标志位，不承载任何游戏状态。

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TCInputGate.generated.h"

UCLASS()
class TCCORE_API UTCInputGateSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	static UTCInputGateSubsystem* Get(const UObject* WorldContextObject);

	/**
	 * 登记/撤销一个阻塞来源（计数式：多个 UI 可同时阻塞，任一存在即阻塞）。
	 * 例：UI 模态 = "TC.UI.Modal"，动词菜单 = "TC.UI.VerbMenu"，对话 = "TC.UI.Dialogue"。
	 */
	void SetBlocker(FName Reason, bool bBlocked);

	bool IsBlocked() const { return Blockers.Num() > 0; }

	void ClearBlockers() { Blockers.Reset(); }

	/** 仅用于日志/回归断言：当前阻塞来源 */
	FString DescribeBlockers() const;

private:
	TSet<FName> Blockers;
};
