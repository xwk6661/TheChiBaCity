// Copyright TheChiBaCity. All Rights Reserved.

#include "TCCoreTypes.h"
#include "Hash/CityHash.h"

FGuid FTCEntityId::MakeDeterministicGuid(const FString& IdString)
{
	const FTCHARToUTF8 Utf8(*IdString);
	const uint64 Hash = CityHash64(reinterpret_cast<const char*>(Utf8.Get()), static_cast<uint32>(Utf8.Length()));

	// 拆成 4 段 32 位，保证同一 ID 永远得到同一 Guid
	const uint32 A = static_cast<uint32>(Hash & 0xFFFFFFFFull);
	const uint32 B = static_cast<uint32>((Hash >> 32) & 0xFFFFFFFFull);
	const uint32 C = static_cast<uint32>(CityHash64WithSeed(reinterpret_cast<const char*>(Utf8.Get()), static_cast<uint32>(Utf8.Length()), 0x9E3779B97F4A7C15ull) & 0xFFFFFFFFull);
	const uint32 D = static_cast<uint32>((CityHash64WithSeed(reinterpret_cast<const char*>(Utf8.Get()), static_cast<uint32>(Utf8.Length()), 0xBF58476D1CE4E5B9ull) >> 32) & 0xFFFFFFFFull);

	return FGuid(A, B, C, D);
}

FTCEntityId FTCEntityId::FromString(const FString& IdString)
{
	FTCEntityId Result;
	if (IdString.IsEmpty())
	{
		return Result;
	}

	Result.Id = FName(*IdString);
	Result.DeterministicGuid = MakeDeterministicGuid(IdString);
	return Result;
}
