// Copyright TheChiBaCity. All Rights Reserved.
// 确定性随机：种子 = CityHash64(SaveSeed ^ EntityGUID ^ ContextId)（见 docs/03 §5）。
// 玩家现场开关辅助筹码只改 DC/加值，不参与种子，避免现场 S/L。

#pragma once

#include "CoreMinimal.h"

struct TCCORE_API FTCDeterministicRandom
{
	/** 组合存档种子 + 实体 GUID + 上下文键，得到稳定 64 位种子 */
	static int64 MakeSeed(int64 SaveSeed, const FGuid& EntityGuid, FName ContextId);

	/** splitmix64 推进 */
	static uint64 NextUInt64(uint64& State);

	/** [1, Sides] 均匀骰面 */
	static int32 RollDie(int32 Sides, int64 Seed);

	/** 多骰求和（用于 2d6 之类），同种子必得同结果 */
	static int32 RollDice(int32 Count, int32 Sides, int64 Seed);

	/** 由种子派生一个独立的确定性子种子（如 Guidance 的 1d4 辅助骰） */
	static int64 DeriveSubSeed(int64 BaseSeed, FName SubKey);
};
