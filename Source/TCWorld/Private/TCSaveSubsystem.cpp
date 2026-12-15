// Copyright TheChiBaCity. All Rights Reserved.

#include "TCSaveSubsystem.h"
#include "TCWorldLedgerSubsystem.h"
#include "TCGameplayTags.h"
#include "TCInterfaces.h"
#include "TCLog.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Policies/PrettyJsonPrintPolicy.h"
#include "Misc/Crc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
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

			// UE 5.9：FJsonObject::Values 的键类型为 UE::FSharedString，GetKeys/operator[] 不再直接接受 FString。
			// 先复制到普通 TMap<FString,...> 再排序，行为与原实现一致。
			TMap<FString, TSharedPtr<FJsonValue>> SortedValues;
			SortedValues.Reserve(Object->Values.Num());
			for (const auto& Entry : Object->Values)
			{
				SortedValues.Emplace(FString(Entry.Key), Entry.Value);
			}

			TArray<FString> Keys;
			SortedValues.GetKeys(Keys);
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
				WriteCanonicalValue(SortedValues[Key], Out);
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
	return FPaths::Combine(GetSaveRootDir(), FString::Printf(TEXT("TC_Slot_%02d.sav"), SlotIndex));
}

FString UTCSaveSubsystem::MakeAutoSlotPath(int32 SlotIndex)
{
	return FPaths::Combine(GetSaveRootDir(), FString::Printf(TEXT("TC_Auto_%02d.sav"), SlotIndex));
}

FString UTCSaveSubsystem::GetSaveRootDir()
{
	// 回归运行自带存档读写用例（含通关自动存档）：重定向到独立目录，绝不覆盖玩家的真实存档
	static const FString Dir = []()
	{
		const FString Base = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("TheChiBaCity"));
		if (FParse::Param(FCommandLine::Get(), TEXT("TCRunRegression")))
		{
			return FPaths::Combine(Base, TEXT("SaveGames_Regression"));
		}
		return FPaths::Combine(Base, TEXT("SaveGames"));
	}();
	return Dir;
}

FTCSaveSlotInfo UTCSaveSubsystem::ReadSlotInfo(const FString& PrimaryPath)
{
	FTCSaveSlotInfo Info;

	// 与 LoadFromPath 同样的候选顺序：主档读不出 Header 时看 .bak（读档时会回退到它）
	const FString CandidatePaths[2] = { PrimaryPath, PrimaryPath + TEXT(".bak") };
	for (int32 CandidateIndex = 0; CandidateIndex < 2; ++CandidateIndex)
	{
		FString Payload;
		if (!FFileHelper::LoadFileToString(Payload, *CandidatePaths[CandidateIndex]) || Payload.IsEmpty())
		{
			continue;
		}

		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Payload);
		const TSharedPtr<FJsonObject>* HeaderJson = nullptr;
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()
			|| !Root->TryGetObjectField(TCSaveJson::KeyHeader, HeaderJson) || !HeaderJson || !(*HeaderJson).IsValid())
		{
			continue;
		}

		// 版本不符的存档读不回来，按"不存在"展示，避免玩家点了读档才报错
		int32 Version = 0;
		if (!(*HeaderJson)->TryGetNumberField(TCSaveJson::KeyVersion, Version) || Version != CurrentSaveVersion)
		{
			continue;
		}

		Info.bExists = true;
		(*HeaderJson)->TryGetStringField(TCSaveJson::KeyTimestamp, Info.Timestamp);
		(*HeaderJson)->TryGetStringField(TCSaveJson::KeyMapName, Info.MapName);
		break;
	}

	Info.bHasBackup = IFileManager::Get().FileExists(*(PrimaryPath + TEXT(".bak")));
	return Info;
}

FTCSaveSlotInfo UTCSaveSubsystem::GetManualSlotInfo(int32 SlotIndex)
{
	return SlotIndex >= 0 && SlotIndex < ManualSlotCount ? ReadSlotInfo(MakeSlotPath(SlotIndex)) : FTCSaveSlotInfo();
}

FTCSaveSlotInfo UTCSaveSubsystem::GetAutoSlotInfo(int32 AutoSlotIndex)
{
	return AutoSlotIndex >= 1 && AutoSlotIndex <= AutoSlotCount ? ReadSlotInfo(MakeAutoSlotPath(AutoSlotIndex)) : FTCSaveSlotInfo();
}

bool UTCSaveSubsystem::DeleteManualSlot(int32 SlotIndex)
{
	if (SlotIndex < 0 || SlotIndex >= ManualSlotCount)
	{
		return false;
	}

	const FString PrimaryPath = MakeSlotPath(SlotIndex);
	IFileManager::Get().Delete(*(PrimaryPath + TEXT(".tmp")), false, true, false);
	IFileManager::Get().Delete(*(PrimaryPath + TEXT(".bak")), false, true, false);
	IFileManager::Get().Delete(*PrimaryPath, false, true, false);
	UE_LOG(LogTCWorld, Log, TEXT("[Save] 已删除手动存档位 %d"), SlotIndex);
	return true;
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
	return LoadFromPath(MakeSlotPath(SlotIndex), SlotIndex, OutError);
}

bool UTCSaveSubsystem::LoadFromAutoSlot(int32 AutoSlotIndex, FString& OutError)
{
	// 自动位不占手动位编号：记为负数（-1 = Auto_01），与手动位区分
	return LoadFromPath(MakeAutoSlotPath(AutoSlotIndex), -AutoSlotIndex, OutError);
}

bool UTCSaveSubsystem::LoadFromPath(const FString& PrimaryPath, int32 SlotId, FString& OutError)
{
	if (UWorld* LoadWorld = GetWorld(); LoadWorld && LoadWorld->GetNetMode() == NM_Client)
	{
		// 读档会改写服务端权威状态（账本 / 属性），远程客户端无权发起
		OutError = TEXT("仅 Host/Server 可读档");
		return false;
	}

	const FString BakPath = PrimaryPath + TEXT(".bak");

	// 主档与备份依次尝试。主档「结构性损坏」（读不到 / 为空 / JSON 解析失败 / 缺 Header 或 Participants）
	// 或版本不符时回退 .bak——这类损坏来自写入中断与磁盘错误，备份是唯一还能救的数据。
	// Checksum 不符则不回退：它意味着内容被改动，按防篡改口径直接拒绝
	// （VerifyPayloadChecksum 反向用例覆盖这一语义）。
	// 两份候选都先完整校验、后统一回灌分片，不会出现"导入一半才发现存档坏了"的半截状态。
	const TCHAR* CandidateLabels[2] = { TEXT("主档"), TEXT("备份") };
	const FString CandidatePaths[2] = { PrimaryPath, BakPath };
	FString CandidateErrors[2];

	TSharedPtr<FJsonObject> Root;
	int32 UsedCandidate = INDEX_NONE;
	for (int32 CandidateIndex = 0; CandidateIndex < 2; ++CandidateIndex)
	{
		FString Payload;
		if (!FFileHelper::LoadFileToString(Payload, *CandidatePaths[CandidateIndex]) || Payload.IsEmpty())
		{
			CandidateErrors[CandidateIndex] = TEXT("文件不存在或为空");
			continue;
		}

		TSharedPtr<FJsonObject> CandidateRoot;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Payload);
		if (!FJsonSerializer::Deserialize(Reader, CandidateRoot) || !CandidateRoot.IsValid())
		{
			CandidateErrors[CandidateIndex] = TEXT("JSON 解析失败");
			continue;
		}

		const TSharedPtr<FJsonObject>* HeaderJson = nullptr;
		if (!CandidateRoot->TryGetObjectField(TCSaveJson::KeyHeader, HeaderJson) || !HeaderJson || !HeaderJson->IsValid())
		{
			CandidateErrors[CandidateIndex] = TEXT("缺少 Header");
			continue;
		}

		int32 Version = 0;
		(*HeaderJson)->TryGetNumberField(TCSaveJson::KeyVersion, Version);
		if (Version != CurrentSaveVersion)
		{
			CandidateErrors[CandidateIndex] = FString::Printf(TEXT("存档版本不匹配：%d（当前 %d）"), Version, CurrentSaveVersion);
			continue;
		}

		const TSharedPtr<FJsonObject>* Participants = nullptr;
		if (!CandidateRoot->TryGetObjectField(TCSaveJson::KeyParticipants, Participants) || !Participants || !Participants->IsValid())
		{
			CandidateErrors[CandidateIndex] = TEXT("缺少 Participants");
			continue;
		}

		FString ExpectedChecksum;
		(*HeaderJson)->TryGetStringField(TCSaveJson::KeyChecksum, ExpectedChecksum);
		const FString ActualChecksum = ComputeChecksum(*Participants);
		if (!ExpectedChecksum.IsEmpty() && !ExpectedChecksum.Equals(ActualChecksum, ESearchCase::IgnoreCase))
		{
			CandidateErrors[CandidateIndex] = FString::Printf(TEXT("Checksum 校验失败：期望 %s 实际 %s（存档被篡改或损坏）"),
				*ExpectedChecksum, *ActualChecksum);
			// 内容被改动的档不回退备份，直接按防篡改口径拒绝
			break;
		}

		Root = CandidateRoot;
		UsedCandidate = CandidateIndex;
		break;
	}

	if (!Root.IsValid() || UsedCandidate == INDEX_NONE)
	{
		OutError = FString::Printf(TEXT("存档不可用（主档：%s；备份：%s）"), *CandidateErrors[0], *CandidateErrors[1]);
		return false;
	}
	if (UsedCandidate == 1)
	{
		UE_LOG(LogTCWorld, Warning, TEXT("[Save] 主档不可用（%s），已回退 .bak"), *CandidateErrors[0]);
	}

	const TSharedPtr<FJsonObject>* HeaderJson = nullptr;
	const TSharedPtr<FJsonObject>* Participants = nullptr;
	Root->TryGetObjectField(TCSaveJson::KeyHeader, HeaderJson);
	Root->TryGetObjectField(TCSaveJson::KeyParticipants, Participants);

	FString SeedString;
	if (HeaderJson && (*HeaderJson)->TryGetStringField(TCSaveJson::KeySeed, SeedString))
	{
		SaveSeed = FCString::Atoi64(*SeedString);
	}

	if (!Participants || !(*Participants).IsValid())
	{
		OutError = TEXT("存档缺少 Participants");
		return false;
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

	LastLoadedSlot = SlotId;
	UE_LOG(LogTCWorld, Log, TEXT("[Save] 读档成功 Slot=%d Seed=%lld"), SlotId, SaveSeed);

	// 读档完成事件：UI / 相机 / 跟随等派生状态在所有分片回灌之后统一重建
	if (UWorld* LoadedWorld = GetWorld())
	{
		if (UTCWorldLedgerSubsystem* LoadedLedger = LoadedWorld->GetSubsystem<UTCWorldLedgerSubsystem>())
		{
			FTCWorldEvent LoadedEvent;
			LoadedEvent.EventTag = TCTags::WorldEvent::SaveLoaded;
			LoadedEvent.PayloadInt = SlotId;
			LoadedLedger->EmitWorldEvent(LoadedEvent);
		}
	}
	return true;
}

bool UTCSaveSubsystem::AutoSave(FString& OutError, float MinIntervalSeconds)
{
	if (IsAutoSaveOnCooldown(MinIntervalSeconds))
	{
		OutError = FString::Printf(TEXT("距上一次自动存档不足 %.0f 秒，跳过"), MinIntervalSeconds);
		return false;
	}

	AutoSaveCursor = (AutoSaveCursor % AutoSlotCount) + 1;

	const FString PrimaryPath = MakeAutoSlotPath(AutoSaveCursor);
	if (!SaveToPath(PrimaryPath, OutError))
	{
		return false;
	}

	if (UWorld* SavedWorld = GetWorld())
	{
		LastAutoSaveTime = SavedWorld->GetTimeSeconds();
	}

	UE_LOG(LogTCWorld, Log, TEXT("[Save] 自动存档写入槽 %d"), AutoSaveCursor);
	return true;
}

bool UTCSaveSubsystem::IsAutoSaveOnCooldown(float MinIntervalSeconds) const
{
	if (MinIntervalSeconds <= 0.f || LastAutoSaveTime < 0.f)
	{
		return false;
	}

	const UWorld* CooldownWorld = GetWorld();
	const float Now = CooldownWorld ? CooldownWorld->GetTimeSeconds() : 0.f;
	return Now - LastAutoSaveTime < MinIntervalSeconds;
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
