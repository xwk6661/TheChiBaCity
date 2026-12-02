// Copyright TheChiBaCity. All Rights Reserved.

#include "TCDeterministicRandom.h"
#include "Hash/CityHash.h"

int64 FTCDeterministicRandom::MakeSeed(int64 SaveSeed, const FGuid& EntityGuid, FName ContextId)
{
	const FString ContextString = ContextId.ToString();
	const FTCHARToUTF8 ContextUtf8(*ContextString);

	const uint64 SeedA = static_cast<uint64>(SaveSeed);
	const uint64 SeedB = (static_cast<uint64>(EntityGuid.A) << 32) ^ static_cast<uint64>(EntityGuid.B)
		^ (static_cast<uint64>(EntityGuid.C) << 16) ^ static_cast<uint64>(EntityGuid.D);

	const uint64 Hash = CityHash64WithSeeds(
		reinterpret_cast<const char*>(ContextUtf8.Get()),
		static_cast<uint32>(ContextUtf8.Length()),
		SeedA,
		SeedB);

	return static_cast<int64>(Hash);
}

uint64 FTCDeterministicRandom::NextUInt64(uint64& State)
{
	State += 0x9E3779B97F4A7C15ull;
	uint64 Z = State;
	Z = (Z ^ (Z >> 30)) * 0xBF58476D1CE4E5B9ull;
	Z = (Z ^ (Z >> 27)) * 0x94D049BB133111EBull;
	return Z ^ (Z >> 31);
}

int32 FTCDeterministicRandom::RollDie(int32 Sides, int64 Seed)
{
	const int32 SafeSides = FMath::Max(1, Sides);
	uint64 State = static_cast<uint64>(Seed);
	const uint64 Value = NextUInt64(State);
	return static_cast<int32>(Value % static_cast<uint64>(SafeSides)) + 1;
}

int32 FTCDeterministicRandom::RollDice(int32 Count, int32 Sides, int64 Seed)
{
	int32 Total = 0;
	uint64 State = static_cast<uint64>(Seed);
	for (int32 Index = 0; Index < FMath::Max(0, Count); ++Index)
	{
		const uint64 Value = NextUInt64(State);
		Total += static_cast<int32>(Value % static_cast<uint64>(FMath::Max(1, Sides))) + 1;
	}
	return Total;
}

int64 FTCDeterministicRandom::DeriveSubSeed(int64 BaseSeed, FName SubKey)
{
	const FString KeyString = SubKey.ToString();
	const FTCHARToUTF8 KeyUtf8(*KeyString);
	const uint64 Hash = CityHash64WithSeed(
		reinterpret_cast<const char*>(KeyUtf8.Get()),
		static_cast<uint32>(KeyUtf8.Length()),
		static_cast<uint64>(BaseSeed));
	return static_cast<int64>(Hash);
}
