// LOST FLOOR - セーブの基盤（P3-03）
// 参照仕様: LF-SAV-001〜005, 009〜011, 014, 015、05 Q-29

#include "Save/FloorSaveSubsystem.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorStructureEvent.h"
#include "Gameplay/FloorRespawnComponent.h"
#include "Gameplay/FloorExplorationSubsystem.h"
#include "Gameplay/FloorInteractionComponent.h"
#include "Gameplay/FloorText.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/PlatformTime.h"
#include "PlatformFeatures.h"
#include "SaveGameSystem.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/MemoryReader.h"
#include "Misc/Crc.h"

namespace
{
	UFloorRespawnComponent* FindRespawn(const UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		return PC ? PC->FindComponentByClass<UFloorRespawnComponent>() : nullptr;
	}
}

FString UFloorSaveSubsystem::GetSlotName(int32 Slot) const
{
	return FString::Printf(TEXT("%s%d"), *SlotPrefix, Slot);
}

void UFloorSaveSubsystem::SetActiveSlot(int32 Slot)
{
	ActiveSlot = IsValidSlot(Slot) ? Slot : 0;
}

bool UFloorSaveSubsystem::DeleteSlot(int32 Slot)
{
	if (!IsValidSlot(Slot))
	{
		return false;
	}
	const FString Name = GetSlotName(Slot);
	return !UGameplayStatics::DoesSaveGameExist(Name, 0) || UGameplayStatics::DeleteGameInSlot(Name, 0);
}

FFloorSlotSummary UFloorSaveSubsystem::GetSlotSummary(int32 Slot) const
{
	FFloorSlotSummary Summary;
	Summary.Slot = Slot;
	ULostFloorSaveGame* Save = nullptr;
	Summary.State = LoadSlot(Slot, Save);
	if (Save)
	{
		Summary.AreaId = Save->AreaId;
		Summary.CheckpointId = Save->CheckpointId;
		Summary.SavedAt = Save->SavedAt;
		Summary.PlaySeconds = Save->PlaySeconds;
	}
	return Summary;
}

bool UFloorSaveSubsystem::SetFlag(FName Flag)
{
	if (Flag.IsNone() || Progress.Flags.Contains(Flag))
	{
		return false;
	}
	Progress.Flags.Add(Flag);
	RequestAutoSave(TEXT("Flag"));
	return true;
}

bool UFloorSaveSubsystem::AddRecord(FName RecordId)
{
	if (RecordId.IsNone() || Progress.Records.Contains(RecordId))
	{
		return false;
	}
	Progress.Records.Add(RecordId);
	RequestAutoSave(TEXT("Record"));
	return true;
}

void UFloorSaveSubsystem::SetAccessLevel(int32 Level)
{
	Progress.AccessLevel = Level;
	for (TActorIterator<AFloorStructureManager> It(GetWorld()); It; ++It)
	{
		It->PlayerAccessLevel = Level;
	}
}

bool UFloorSaveSubsystem::IsStable() const
{
	for (TActorIterator<AFloorStructureManager> It(GetWorld()); It; ++It)
	{
		if (It->IsStructureChanging())
		{
			return false;
		}
	}
	const UFloorRespawnComponent* Respawn = FindRespawn(GetWorld());
	return !(Respawn && Respawn->HasPendingRestore());
}

EFloorSaveResult UFloorSaveSubsystem::RequestAutoSave(FName Reason)
{
	if (!IsValidSlot(ActiveSlot))
	{
		return EFloorSaveResult::RejectedNoSlot;
	}
	if (!IsStable())
	{
		// 安定したら Tick で 1 回だけ書く（LF-SAV-001: 重複要求は集約）
		bPendingAuto = true;
		UE_LOG(LogFloorStructure, Log, TEXT("[Save] Auto deferred Reason=%s"), *Reason.ToString());
		return EFloorSaveResult::Deferred;
	}
	bPendingAuto = false;
	return Write(ActiveSlot, true);
}

EFloorSaveResult UFloorSaveSubsystem::ManualSave(int32 Slot)
{
	if (!IsValidSlot(Slot))
	{
		return EFloorSaveResult::RejectedNoSlot;
	}
	if (!IsStable())
	{
		UE_LOG(LogFloorStructure, Log, TEXT("[Save] Manual rejected (unstable) Slot=%d"), Slot);
		return EFloorSaveResult::RejectedUnstable; // LF-SAV-015: 既存データは触らない
	}
	const EFloorSaveResult Result = Write(Slot, false);
	if (Result == EFloorSaveResult::Saved)
	{
		ActiveSlot = Slot;
	}
	return Result;
}

ULostFloorSaveGame* UFloorSaveSubsystem::CaptureSaveGame()
{
	UWorld* World = GetWorld();
	ULostFloorSaveGame* Save = Cast<ULostFloorSaveGame>(UGameplayStatics::CreateSaveGameObject(ULostFloorSaveGame::StaticClass()));
	Save->DataVersion = ULostFloorSaveGame::CurrentDataVersion;
	Save->SavedAt = FDateTime::UtcNow();
	Save->MapName = World ? UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()) : FString();
	Save->AreaId = CurrentAreaId;
	Save->PlaySeconds = PlaySeconds;

	// 権限は Manager 側で変わっていることがあるので大きい方を採る
	for (TActorIterator<AFloorStructureManager> It(World); It; ++It)
	{
		Progress.AccessLevel = FMath::Max(Progress.AccessLevel, It->PlayerAccessLevel);
	}
	Save->Progress = Progress;

	if (const UFloorExplorationSubsystem* Exploration = World ? World->GetSubsystem<UFloorExplorationSubsystem>() : nullptr)
	{
		Save->Exploration = Exploration->GetAll();
	}

	// 構造はチェックポイント時点（LF-SAV-011 / 014）。チェックポイントがなければ今の安定状態と今の位置
	const UFloorRespawnComponent* Respawn = FindRespawn(World);
	if (Respawn && Respawn->HasCheckpoint())
	{
		Save->CheckpointId = Respawn->GetCheckpointId();
		Save->CheckpointTransform = Respawn->GetRespawnTransform();
		Respawn->GetCheckpointSnapshots(Save->Zones);
	}
	else
	{
		for (TActorIterator<AFloorStructureManager> It(World); It; ++It)
		{
			Save->Zones.Add(It->CaptureSnapshot());
		}
		if (const APawn* Pawn = World && World->GetFirstPlayerController() ? World->GetFirstPlayerController()->GetPawn() : nullptr)
		{
			Save->CheckpointTransform = FTransform(FRotator(0.f, Pawn->GetActorRotation().Yaw, 0.f), Pawn->GetActorLocation());
		}
	}
	return Save;
}

EFloorSaveResult UFloorSaveSubsystem::Write(int32 Slot, bool bAuto)
{
	ULostFloorSaveGame* Save = CaptureSaveGame();
	TArray<uint8> Bytes;
	ISaveGameSystem* System = IPlatformFeaturesModule::Get().GetSaveGameSystem();
	if (!System || !EncodeSave(Save, Bytes) || !System->SaveGame(false, *GetSlotName(Slot), 0, Bytes))
	{
		UE_LOG(LogFloorStructure, Error, TEXT("[Save] Write failed Slot=%d"), Slot);
		return EFloorSaveResult::Failed;
	}
	++WriteCount;
	LastSaveTime = FPlatformTime::Seconds();
	UE_LOG(LogFloorStructure, Log, TEXT("[Save] %s Slot=%d Checkpoint=%s Zones=%d"), bAuto ? TEXT("Auto") : TEXT("Manual"), Slot,
		*Save->CheckpointId.ToString(), Save->Zones.Num());
	OnSaved.Broadcast(Slot, bAuto);
	return EFloorSaveResult::Saved;
}

float UFloorSaveSubsystem::GetSecondsSinceLastSave() const
{
	return LastSaveTime < 0.0 ? TNumericLimits<float>::Max() : float(FPlatformTime::Seconds() - LastSaveTime);
}

EFloorLoadResult UFloorSaveSubsystem::LoadSlot(int32 Slot, ULostFloorSaveGame*& OutSave) const
{
	OutSave = nullptr;
	const FString Name = GetSlotName(Slot);
	if (!IsValidSlot(Slot) || !UGameplayStatics::DoesSaveGameExist(Name, 0))
	{
		return EFloorLoadResult::NoData;
	}
	TArray<uint8> Bytes;
	ISaveGameSystem* System = IPlatformFeaturesModule::Get().GetSaveGameSystem();
	if (!System || !System->LoadGame(false, *Name, 0, Bytes))
	{
		UE_LOG(LogFloorStructure, Warning, TEXT("[Save] Slot=%d could not be read"), Slot);
		return EFloorLoadResult::Corrupt;
	}
	const EFloorLoadResult Result = DecodeSave(Bytes, OutSave);
	if (Result != EFloorLoadResult::Loaded)
	{
		UE_LOG(LogFloorStructure, Warning, TEXT("[Save] Slot=%d rejected: %s"), Slot, *StaticEnum<EFloorLoadResult>()->GetNameStringByValue((int64)Result));
	}
	return Result;
}

namespace
{
	/** ヘッダの大きさ（識別子・データバージョン・長さ・CRC） */
	constexpr int32 SaveHeaderSize = 16;

	bool IsKnownDataVersion(int32 Version)
	{
		return Version >= 1 && Version <= ULostFloorSaveGame::CurrentDataVersion;
	}
}

bool UFloorSaveSubsystem::EncodeSave(ULostFloorSaveGame* Save, TArray<uint8>& OutBytes)
{
	TArray<uint8> Payload;
	if (!Save || !UGameplayStatics::SaveGameToMemory(Save, Payload))
	{
		return false;
	}
	uint32 Magic = FileMagic;
	int32 Version = Save->DataVersion;
	int32 Size = Payload.Num();
	uint32 Crc = FCrc::MemCrc32(Payload.GetData(), Payload.Num());
	OutBytes.Reset();
	FMemoryWriter Writer(OutBytes);
	Writer << Magic << Version << Size << Crc;
	Writer.Serialize(Payload.GetData(), Payload.Num());
	return true;
}

EFloorLoadResult UFloorSaveSubsystem::DecodeSave(const TArray<uint8>& Bytes, ULostFloorSaveGame*& OutSave)
{
	OutSave = nullptr;
	if (Bytes.Num() < SaveHeaderSize)
	{
		return EFloorLoadResult::Corrupt;
	}
	uint32 Magic = 0, Crc = 0;
	int32 Version = 0, Size = 0;
	FMemoryReader Reader(Bytes);
	Reader << Magic << Version << Size << Crc;
	if (Magic != FileMagic)
	{
		return EFloorLoadResult::Corrupt;
	}
	// 版はヘッダで先に見る（未知の形式の本体は直列化し直さない）
	if (!IsKnownDataVersion(Version))
	{
		return EFloorLoadResult::UnknownVersion;
	}
	if (Size < 0 || Size != Bytes.Num() - SaveHeaderSize || FCrc::MemCrc32(Bytes.GetData() + SaveHeaderSize, Size) != Crc)
	{
		return EFloorLoadResult::Corrupt;
	}
	const TArray<uint8> Payload(Bytes.GetData() + SaveHeaderSize, Size);
	ULostFloorSaveGame* Save = Cast<ULostFloorSaveGame>(UGameplayStatics::LoadGameFromMemory(Payload));
	if (!Save || Save->DataVersion != Version)
	{
		return EFloorLoadResult::Corrupt;
	}
	OutSave = Save;
	return EFloorLoadResult::Loaded;
}

bool UFloorSaveSubsystem::ApplySaveGame(const ULostFloorSaveGame* Save, FFloorLoadReport* OutReport)
{
	UWorld* World = GetWorld();
	FFloorLoadReport LocalReport;
	FFloorLoadReport& Report = OutReport ? *OutReport : LocalReport;
	Report = FFloorLoadReport();
	if (!Save || !World)
	{
		return false;
	}

	// 発生履歴を先に戻し、完了済みイベントの Layout を区画の開始状態に含める（LF-SAV-005 / Q-31）
	Progress = Save->Progress;
	for (TActorIterator<AFloorStructureEvent> It(World); It; ++It)
	{
		It->SyncFromHistory();
	}

	// 区画ごとの検証（LF-SAV-008）。不整合のある区画とセーブに無い区画は開始状態にする
	TArray<FFloorZoneSnapshot> Zones;
	TSet<FName> Seen;
	for (const FFloorZoneSnapshot& Zone : Save->Zones)
	{
		AFloorStructureManager* Manager = nullptr;
		for (TActorIterator<AFloorStructureManager> It(World); It; ++It)
		{
			if (It->ZoneId == Zone.ZoneId)
			{
				Manager = *It;
				break;
			}
		}
		if (!Manager || Seen.Contains(Zone.ZoneId))
		{
			FFloorDataIssueEntry& Entry = Report.Issues.AddDefaulted_GetRef();
			Entry.Code = EFloorDataIssue::SaveZoneMismatch;
			Entry.Subject = Zone.ZoneId;
			Entry.Message = Manager ? TEXT("同じ区画のスナップショットが重複") : TEXT("このレベルに無い区画");
			continue;
		}
		Seen.Add(Zone.ZoneId);
		const TArray<FFloorDataIssueEntry> Issues = Manager->ValidateSnapshot(Zone);
		if (Issues.Num() > 0)
		{
			Report.Issues.Append(Issues);
			Report.ResetZones.Add(Zone.ZoneId);
			Zones.Add(Manager->GetInitialSnapshot());
		}
		else
		{
			Zones.Add(Zone);
		}
	}
	for (TActorIterator<AFloorStructureManager> It(World); It; ++It)
	{
		if (!Seen.Contains(It->ZoneId))
		{
			Zones.Add(It->GetInitialSnapshot());
		}
	}
	Report.bRecovered = Report.Issues.Num() > 0;
	for (const FFloorDataIssueEntry& Issue : Report.Issues)
	{
		UE_LOG(LogFloorStructure, Warning, TEXT("[Save] Load issue %s Subject=%s %s"),
			*StaticEnum<EFloorDataIssue>()->GetNameStringByValue((int64)Issue.Code), *Issue.Subject.ToString(), *Issue.Message);
	}
	if (Report.bRecovered)
	{
		UE_LOG(LogFloorStructure, Warning, TEXT("[Save] Recovered: reset zones [%s] to their start state"),
			*FString::JoinBy(Report.ResetZones, TEXT(","), [](const FName& N) { return N.ToString(); }));
	}
	Progress = Save->Progress;
	PlaySeconds = Save->PlaySeconds;
	CurrentAreaId = Save->AreaId;
	bPendingAuto = false;
	SetAccessLevel(Progress.AccessLevel);
	if (UFloorExplorationSubsystem* Exploration = World->GetSubsystem<UFloorExplorationSubsystem>())
	{
		Exploration->RestoreAll(Save->Exploration);
	}

	if (UFloorRespawnComponent* Respawn = FindRespawn(World))
	{
		Respawn->LoadCheckpoint(Save->CheckpointId, Save->CheckpointTransform, Zones);
		if (Report.bRecovered)
		{
			if (UFloorInteractionComponent* Interaction = World->GetFirstPlayerController()->FindComponentByClass<UFloorInteractionComponent>())
			{
				Interaction->ShowMessage(FloorText::Get(TEXT("MSG_LoadRecovered")));
			}
		}
		return !Report.bRecovered;
	}

	// 自キャラの復帰部品がない（テストなど）: 区画だけ戻す
	for (const FFloorZoneSnapshot& Zone : Zones)
	{
		for (TActorIterator<AFloorStructureManager> It(World); It; ++It)
		{
			if (It->ZoneId == Zone.ZoneId)
			{
				It->RestoreSnapshot(Zone);
				break;
			}
		}
	}
	return !Report.bRecovered;
}

EFloorLoadResult UFloorSaveSubsystem::LoadAndApplySlot(int32 Slot, FFloorLoadReport* OutReport)
{
	ULostFloorSaveGame* Save = nullptr;
	const EFloorLoadResult Result = LoadSlot(Slot, Save);
	if (Result != EFloorLoadResult::Loaded)
	{
		return Result; // 書き込み先にしない（元ファイルを上書きしない, LF-SAV-010）
	}
	FFloorLoadReport LocalReport;
	FFloorLoadReport& Report = OutReport ? *OutReport : LocalReport;
	ApplySaveGame(Save, &Report);
	if (Report.bRecovered)
	{
		// 次の自動保存で上書きされる前に元ファイルを残す
		ISaveGameSystem* System = IPlatformFeaturesModule::Get().GetSaveGameSystem();
		TArray<uint8> Original;
		const FString Backup = GetSlotName(Slot) + TEXT("_Backup");
		if (System && System->LoadGame(false, *GetSlotName(Slot), 0, Original) && System->SaveGame(false, *Backup, 0, Original))
		{
			Report.BackupSlotName = Backup;
		}
	}
	SetActiveSlot(Slot);
	return Result;
}

void UFloorSaveSubsystem::Tick(float DeltaTime)
{
	PlaySeconds += DeltaTime;
	if (bPendingAuto && IsValidSlot(ActiveSlot) && IsStable())
	{
		bPendingAuto = false;
		Write(ActiveSlot, true);
	}
}

TStatId UFloorSaveSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UFloorSaveSubsystem, STATGROUP_Tickables);
}
