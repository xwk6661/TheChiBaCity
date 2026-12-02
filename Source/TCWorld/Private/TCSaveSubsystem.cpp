// Copyright TheChiBaCity. All Rights Reserved.

#include "TCSaveSubsystem.h"
#include "TCInterfaces.h"
#include "TCLog.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Policies/PrettyJsonPrintPolicy.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/DateTime.h"
#include "HAL/FileManager.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Subsystems/WorldSubsystem.h"

namespace TCSaveJson
{
	static const FString KeyHeader(TEXT("Header"));
	static const FString KeyParticipants(TEXT("Participants"));
	static const FString KeyVersion(TEXT("SaveVersion"));
	static const FString KeyChecksum(TEXT("Checksum"));
	static const FString KeySeed(TEXT("SaveSeed"));
	static const FString KeyTimestamp(TEXT("Timestamp"));
	static const FString KeyMapName(TEXT("MapName"));
}

namespace
{
	void WriteCanonicalValue(const TSharedPtr<FJsonValue>& Value, FString& Out)
	{
		if (!Value.IsValid())
		{
			Out += TEXT("null");
			return;
		}

		switch (Value->Type)
		{
		case EJson::Object:
		{
			const TSharedPtr<FJsonObject>& Object = Value->AsObject();
			if (!Object.IsValid())
			{
				Out += TEXT("{}");
				break;
			}

			TArray<FString> Keys;
			Object->Values.GetKeys(Keys);
			Keys.Sort();

			Out += TEXT("{");
			bool bFirst = true;
			for (const FString& Key : Keys)
			{
				if (!bFirst)
				{
					Out += TEXT(",");
				}
				bFirst = false;
				Out += FString::Printf(TEXT("\"%s\":"), *Key);
				WriteCanonicalValue(Object->Values[Key], Out);
			}
			Out += TEXT("}");
			break;
		}
		case EJson::Array:
		{
			Out += TEXT("[");
			bool bFirst = true;
			for (const TSharedPtr<FJsonValue>& Item : Value->AsArray())
			{
				if (!bFirst)
				{
					Out += TEXT(",");
				}
				bFirst = false;
				WriteCanonicalValue(Item, Out);
			}
			Out += TEXT("]");
			break;
		}
		case EJson::String:
			Out += FString::Printf(TEXT("\"%s\""), *Value->AsString());
			break;
		case EJson::Boolean:
			Out += Value->AsBool() ? TEXT("true") : TEXT("false");
			break;
		case EJson::Number:
			Out += FString::Printf(TEXT("%.17g"), Value->AsNumber());
			break;
		default:
			Out += TEXT("null");
			break;
		}
	}
}

void UTCSaveSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	ResetSeedFromClock();
	UE_LOG(LogTCWorld, Log, TEXT("[Save] 初始化完成，SaveSeed=%lld"), SaveSeed);
}

void UTCSaveSubsystem::ResetSeedFromClock()
{
	// 种子用 int64，读写一律字符串，禁止经过 double（会丢精度）
	SaveSeed = static_cast<int64>(FDateTime::Now().GetTicks());
}

FString UTCSaveSubsystem::MakeSlotPath(int32 SlotIndex)
{
	const FString Dir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("TheChiBaCity"), TEXT("SaveGames"));
	return FPaths::Combine(Dir, FString::Printf(TEXT("TC_Slot_%02d.sav"), SlotIndex));
}

FString UTCSaveSubsystem::MakeAutoSlotPath(int32 SlotIndex)
{
	const FString Dir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("TheChiBaCity"), TEXT("SaveGames"));
	return FPaths::Combine(Dir, FString::Printf(TEXT("TC_Auto_%02d.sav"), SlotIndex));
}

TArray<UObject*> UTCSaveSubsystem::CollectParticipants() const
{
	TArray<UObject*> Result;

	const UGameInstance* GameInstance = GetGameInstance();
	UWorld* World = GameInstance ? GameInstance->GetWorld() : nullptr;
	if (!World)
	{
		return Result;
	}

	const TArray<UWorldSubsystem*> Subsystems = World->GetSubsystemArrayCopy<UWorldSubsystem>();
	for (UWorldSubsystem* Subsystem : Subsystems)
	{
		if (Subsystem && Subsystem->Implements<UTCSaveParticipant>())
		{
			Result.Add(Subsystem);
		}
	}

	Result.Sort([](const UObject& A, const UObject& B)
	{
		return A.GetName() < B.GetName();
	});

	return Result;
}

FString UTCSaveSubsystem::SerializeParticipants(const TSharedPtr<FJsonObject>& Participants)
{
	FString Out;
	WriteCanonicalValue(MakeShared<FJsonValueObject>(Participants), Out);
	return Out;
}

FString UTCSaveSubsystem::ComputeChecksum(const TSharedPtr<FJsonObject>& Participants)
{
	const FString Canonical = SerializeParticipants(Participants);
	return FString::Printf(TEXT("%08X"), FCrc::StrCrc32(*Canonical));
}

bool UTCSaveSubsystem::SaveToSlot(int32 SlotIndex, FString& OutError)
{
	UWorld* World = GetWorld();
	if (World && World->GetNetMode() == NM_Client)
	{
		OutError = TEXT("仅 Host/Server 可存档");
		return false;
	}

	return SaveToPath(MakeSlotPath(SlotIndex), OutError);
}

bool UTCSaveSubsystem::SaveToPath(const FString& PrimaryPath, FString& OutError)
{
	UWorld* World = GetWorld();

	TSharedPtr<FJsonObject> Participants = MakeShared<FJsonObject>();
	const TArray<UObject*> ParticipantObjects = CollectParticipants();
	for (UObject* Object : ParticipantObjects)
	{
		ITCSaveParticipant* Participant = Cast<ITCSaveParticipant>(Object);
		if (!Participant)
		{
			continue;
		}

		TSharedPtr<FJsonObject> Section;
		if (!Participant->ExportSaveSection(Section) || !Section.IsValid())
		{
			UE_LOG(LogTCWorld, Warning, TEXT("[Save] 分片 %s 导出失败，已跳过"), *Participant->GetSaveParticipantId().ToString());
			continue;
		}

		Participants->SetObjectField(Participant->GetSaveParticipantId().ToString(), Section);
	}

	FTCSaveHeader Header;
	Header.SaveVersion = CurrentSaveVersion;
	Header.Checksum = ComputeChecksum(Participants);
	Header.SaveSeed = FString::Printf(TEXT("%lld"), SaveSeed);
	Header.Timestamp = FDateTime::Now().ToIso8601();
	Header.MapName = World ? World->GetMapName() : FString();

	TSharedPtr<FJsonObject> HeaderJson = MakeShared<FJsonObject>();
	HeaderJson->SetNumberField(TCSaveJson::KeyVersion, Header.SaveVersion);
	HeaderJson->SetStringField(TCSaveJson::KeyChecksum, Header.Checksum);
	HeaderJson->SetStringField(TCSaveJson::KeySeed, Header.SaveSeed);
	HeaderJson->SetStringField(TCSaveJson::KeyTimestamp, Header.Timestamp);
	HeaderJson->SetStringField(TCSaveJson::KeyMapName, Header.MapName);

	TSharedPtr<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetObjectField(TCSaveJson::KeyHeader, HeaderJson);
	Root->SetObjectField(TCSaveJson::KeyParticipants, Participants);

	FString Payload;
	const TSharedRef<TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&Payload);
	if (!FJsonSerializer::Serialize(Root.ToSharedRef(), Writer))
	{
		OutError = TEXT("存档 JSON 序列化失败");
		return false;
	}

	const FString TmpPath = PrimaryPath + TEXT(".tmp");
	const FString BakPath = PrimaryPath + TEXT(".bak");

	IFileManager::Get().MakeDirectory(*FPaths::GetPath(PrimaryPath), true);

	if (!FFileHelper::SaveStringToFile(Payload, *TmpPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		OutError = FString::Printf(TEXT("写入临时文件失败：%s"), *TmpPath);
		return false;
	}

	FString VerifyPayload;
	if (!FFileHelper::LoadFileToString(VerifyPayload, *TmpPath) || VerifyPayload.IsEmpty() || VerifyPayload.Len() != Payload.Len())
	{
		OutError = TEXT("临时文件回读校验失败（空文件或长度不符）");
		IFileManager::Get().Delete(*TmpPath, false, true, true);
		return false;
	}

	if (IFileManager::Get().FileExists(*PrimaryPath))
	{
		IFileManager::Get().Delete(*BakPath, false, true, true);
		if (!IFileManager::Get().Move(*BakPath, *PrimaryPath, true, true))
		{
			UE_LOG(LogTCWorld, Warning, TEXT("[Save] 旧档备份失败：%s"), *BakPath);
		}
	}

	if (!IFileManager::Get().Move(*PrimaryPath, *TmpPath, true, true))
	{
		OutError = FString::Printf(TEXT("原子替换失败：%s -> %s"), *TmpPath, *PrimaryPath);
		return false;
	}

	UE_LOG(LogTCWorld, Log, TEXT("[Save] 存档成功 %s Checksum=%s Seed=%s 分片=%d"),
		*PrimaryPath, *Header.Checksum, *Header.SaveSeed, ParticipantObjects.Num());
	return true;
}

bool UTCSaveSubsystem::LoadFromSlot(int32 SlotIndex, FString& OutError)
{
	const FString PrimaryPath = MakeSlotPath(SlotIndex);
	const FString BakPath = PrimaryPath + TEXT(".bak");

	FString Payload;
	if (!FFileHelper::LoadFileToString(Payload, *PrimaryPath) || Payload.IsEmpty())
	{
		if (!FFileHelper::LoadFileToString(Payload, *BakPath) || Payload.IsEmpty())
		{
			OutError = FString::Printf(TEXT("存档不存在或不可读：%s"), *PrimaryPath);
			return false;
		}
		UE_LOG(LogTCWorld, Warning, TEXT("[Save] 主档不可读，已回退 .bak"));
	}

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Payload);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutError = TEXT("存档 JSON 解析失败");
		return false;
	}

	const TSharedPtr<FJsonObject>* HeaderJson = nullptr;
	if (!Root->TryGetObjectField(TCSaveJson::KeyHeader, HeaderJson) || !HeaderJson || !HeaderJson->IsValid())
	{
		OutError = TEXT("存档缺少 Header");
		return false;
	}

	int32 Version = 0;
	(*HeaderJson)->TryGetNumberField(TCSaveJson::KeyVersion, Version);
	if (Version != CurrentSaveVersion)
	{
		OutError = FString::Printf(TEXT("存档版本不匹配：%d（当前 %d）"), Version, CurrentSaveVersion);
		return false;
	}

	const TSharedPtr<FJsonObject>* Participants = nullptr;
	if (!Root->TryGetObjectField(TCSaveJson::KeyParticipants, Participants) || !Participants || !Participants->IsValid())
	{
		OutError = TEXT("存档缺少 Participants");
		return false;
	}

	FString ExpectedChecksum;
	(*HeaderJson)->TryGetStringField(TCSaveJson::KeyChecksum, ExpectedChecksum);
	const FString ActualChecksum = ComputeChecksum(*Participants);
	if (!ExpectedChecksum.IsEmpty() && !ExpectedChecksum.Equals(ActualChecksum, ESearchCase::IgnoreCase))
	{
		OutError = FString::Printf(TEXT("Checksum 校验失败：期望 %s 实际 %s（存档被篡改或损坏）"),
			*ExpectedChecksum, *ActualChecksum);
		return false;
	}

	FString SeedString;
	if ((*HeaderJson)->TryGetStringField(TCSaveJson::KeySeed, SeedString))
	{
		SaveSeed = FCString::Atoi64(*SeedString);
	}

	const TArray<UObject*> ParticipantObjects = CollectParticipants();
	for (UObject* Object : ParticipantObjects)
	{
		ITCSaveParticipant* Participant = Cast<ITCSaveParticipant>(Object);
		if (!Participant)
		{
			continue;
		}

		const TSharedPtr<FJsonObject>* Section = nullptr;
		if (!(*Participants)->TryGetObjectField(Participant->GetSaveParticipantId().ToString(), Section) || !Section)
		{
			UE_LOG(LogTCWorld, Warning, TEXT("[Save] 存档缺少分片 %s，走默认值"), *Participant->GetSaveParticipantId().ToString());
			continue;
		}

		if (!Participant->ImportSaveSection(*Section))
		{
			OutError = FString::Printf(TEXT("分片 %s 导入失败"), *Participant->GetSaveParticipantId().ToString());
			return false;
		}
	}

	LastLoadedSlot = SlotIndex;
	UE_LOG(LogTCWorld, Log, TEXT("[Save] 读档成功 Slot=%d Seed=%lld"), SlotIndex, SaveSeed);
	return true;
}

bool UTCSaveSubsystem::AutoSave(FString& OutError)
{
	AutoSaveCursor = (AutoSaveCursor % 3) + 1;

	const FString PrimaryPath = MakeAutoSlotPath(AutoSaveCursor);
	if (!SaveToPath(PrimaryPath, OutError))
	{
		return false;
	}

	UE_LOG(LogTCWorld, Log, TEXT("[Save] 自动存档写入槽 %d"), AutoSaveCursor);
	return true;
}

bool UTCSaveSubsystem::VerifyPayloadChecksum(const FString& Payload, const FString& ExpectedChecksum, FString& OutError)
{
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Payload);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutError = TEXT("JSON 解析失败");
		return false;
	}

	const TSharedPtr<FJsonObject>* Participants = nullptr;
	if (!Root->TryGetObjectField(TCSaveJson::KeyParticipants, Participants) || !Participants)
	{
		OutError = TEXT("缺少 Participants");
		return false;
	}

	const FString Actual = ComputeChecksum(*Participants);
	if (!Actual.Equals(ExpectedChecksum, ESearchCase::IgnoreCase))
	{
		OutError = FString::Printf(TEXT("Checksum 不一致：期望 %s 实际 %s"), *ExpectedChecksum, *Actual);
		return false;
	}

	return true;
}
