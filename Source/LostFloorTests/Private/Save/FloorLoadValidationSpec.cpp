// LOST FLOOR - ロード時の検証と復旧のテスト（P3-04）
// 仕様: LF-SAV-004（存在しない固定IDは破棄して安全な状態へ）、LF-SAV-008（不整合時は安全なレイアウトへ）、
//       LF-SAV-010（元ファイルを壊さない）、LF-TST-015（存在しないモジュールID・古い Layout ID を含むセーブ）
// 不整合のある区画は開始状態（03 S0）へ戻し、進行情報（記録など）は残す。

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Kismet/GameplayStatics.h"
#include "Fixtures/FloorTestZone.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorLayoutData.h"
#include "Power/FloorPowerNodeComponent.h"
#include "Facility/FloorDoor.h"
#include "Gameplay/FloorCheckpoint.h"
#include "Gameplay/FloorRespawnComponent.h"
#include "Save/FloorSaveSubsystem.h"
#include "Save/LostFloorSaveGame.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"

namespace FloorLoadValidationTest
{
	const TCHAR* Prefix = TEXT("LFTestLoad_Slot");

	FString SlotFilePath(const FString& SlotName)
	{
		return FPaths::ProjectSavedDir() / TEXT("SaveGames") / (SlotName + TEXT(".sav"));
	}
}

BEGIN_DEFINE_SPEC(FFloorLoadValidationSpec, "LostFloor.Save.LoadValidation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	TUniquePtr<FFloorTestWorld> TestWorld;
	FFloorA01P01Zone Zone;
	APlayerController* PC = nullptr;
	ACharacter* Character = nullptr;
	UFloorRespawnComponent* Respawn = nullptr;
	UFloorSaveSubsystem* Save = nullptr;
	/** S2（P1 + 電源 ON）の正しいセーブ */
	ULostFloorSaveGame* Good = nullptr;

	void BuildWorld()
	{
		TestWorld = MakeUnique<FFloorTestWorld>();
		Zone = FFloorA01P01Zone::Spawn(TestWorld->Get());
		PC = TestWorld->Get()->SpawnActor<APlayerController>();
		Character = TestWorld->Get()->SpawnActor<ACharacter>(FVector(-100.f, 0.f, 100.f), FRotator::ZeroRotator);
		Character->SetActorLocation(FVector(-100.f, 0.f, Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
		PC->Possess(Character);
		Respawn = NewObject<UFloorRespawnComponent>(PC);
		Respawn->RegisterComponent();
		Save = TestWorld->Get()->GetSubsystem<UFloorSaveSubsystem>();
		Save->SlotPrefix = FloorLoadValidationTest::Prefix;
		TestWorld->Tick(0.05f);
	}

	/** S2 を作ってチェックポイントにし、セーブデータを作る（書き込みはしない） */
	ULostFloorSaveGame* MakeGoodSave()
	{
		Zone.Manager->RequestApplyLayout(Zone.P1);
		TestWorld->TickUntil([this]() { return !Zone.Manager->IsStructureChanging(); }, 10.f);
		Zone.Manager->SetPowerNodeOn(TEXT("PS_C"), true);
		TestWorld->TickUntil([this]() { return Zone.DoorCD->GetDoorState() == EFloorDoorState::Open; }, 5.f);
		AFloorCheckpoint* Checkpoint = TestWorld->Get()->SpawnActor<AFloorCheckpoint>(Zone.D->GetActorLocation(), FRotator::ZeroRotator);
		Checkpoint->CheckpointId = TEXT("CP_TEST_D");
		Respawn->ActivateCheckpoint(Checkpoint);
		Save->AddRecord(TEXT("LOG_TEST_KEEP"));
		ULostFloorSaveGame* Out = Save->CaptureSaveGame();
		Out->AddToRoot(); // ワールドを作り直す間に回収されないように
		return Out;
	}

	FFloorZoneSnapshot& ZoneOf(ULostFloorSaveGame* InSave)
	{
		return *InSave->Zones.FindByPredicate([](const FFloorZoneSnapshot& Z) { return Z.ZoneId == FFloorA01P01Zone::ZoneId; });
	}

	FIntVector SlotOfC()
	{
		FIntVector Slot;
		int32 Yaw = 0;
		Zone.Manager->GetCurrentPlacement(Zone.C, Slot, Yaw);
		return Slot;
	}

	bool HasIssue(const FFloorLoadReport& Report, EFloorDataIssue Code)
	{
		return Report.Issues.ContainsByPredicate([Code](const FFloorDataIssueEntry& E) { return E.Code == Code; });
	}

	/** 改ざんしたセーブを新しいワールドに読み込み、区画が開始状態（S0）に戻って記録は残ることを確かめる */
	void ExpectRecovered(ULostFloorSaveGame* Tampered, EFloorDataIssue Expected)
	{
		BuildWorld();
		FFloorLoadReport Report;
		TestFalse(TEXT("apply reports inconsistency"), Save->ApplySaveGame(Tampered, &Report));
		TestWorld->Tick(0.1f);
		TestTrue(TEXT("recovered"), Report.bRecovered);
		TestTrue(TEXT("expected issue code"), HasIssue(Report, Expected));
		TestTrue(TEXT("zone reset"), Report.ResetZones.Contains(FFloorA01P01Zone::ZoneId));
		TestEqual(TEXT("C at start (S0)"), SlotOfC(), FIntVector(2, 1, 0));
		TestFalse(TEXT("PS_C off (S0)"), Zone.Manager->FindPowerNode(TEXT("PS_C"))->IsOn());
		TestEqual(TEXT("door closed (S0)"), Zone.DoorCD->GetDoorState(), EFloorDoorState::Closed);
		TestTrue(TEXT("record kept"), Save->GetProgress().Records.Contains(TEXT("LOG_TEST_KEEP")));
		TestTrue(TEXT("puzzle start reachable from A to B"), Zone.Manager->IsModuleReachable(FFloorA01P01Zone::IdA, FFloorA01P01Zone::IdB));
	}
END_DEFINE_SPEC(FFloorLoadValidationSpec)

void FFloorLoadValidationSpec::Define()
{
	using namespace FloorLoadValidationTest;

	BeforeEach([this]()
	{
		BuildWorld();
		Good = MakeGoodSave();
	});

	AfterEach([this]()
	{
		if (Good)
		{
			Good->RemoveFromRoot();
			Good = nullptr;
		}
		for (int32 Slot = 1; Slot <= UFloorSaveSubsystem::NumSlots; ++Slot)
		{
			Save->DeleteSlot(Slot);
			UGameplayStatics::DeleteGameInSlot(Save->GetSlotName(Slot) + TEXT("_Backup"), 0);
		}
		TestWorld.Reset();
	});

	It(TEXT("ConsistentSaveIsAppliedAsIs"), [this]()
	{
		TestEqual(TEXT("no issues in the zone itself"), Zone.Manager->ValidateSnapshot(ZoneOf(Good)).Num(), 0);
		BuildWorld();
		FFloorLoadReport Report;
		TestTrue(TEXT("apply"), Save->ApplySaveGame(Good, &Report));
		TestWorld->Tick(0.1f);
		TestFalse(TEXT("not recovered"), Report.bRecovered);
		TestEqual(TEXT("C at P1"), SlotOfC(), FIntVector(2, 0, 0));
		TestEqual(TEXT("door open"), Zone.DoorCD->GetDoorState(), EFloorDoorState::Open);
	});

	// LF-TST-015: 存在しないモジュールID
	It(TEXT("UnknownModuleIdResetsZone"), [this]()
	{
		ZoneOf(Good).Modules.Add(TEXT("A01P01_X_GHOST"), FFloorModuleSnapshot());
		ExpectRecovered(Good, EFloorDataIssue::SaveUnknownModule);
	});

	It(TEXT("MissingModuleResetsZone"), [this]()
	{
		ZoneOf(Good).Modules.Remove(FFloorA01P01Zone::IdC);
		ExpectRecovered(Good, EFloorDataIssue::SaveMissingModule);
	});

	// LF-TST-015: 古い Layout ID
	It(TEXT("OldLayoutIdResetsZone"), [this]()
	{
		ZoneOf(Good).LayoutId = TEXT("A01P01_P9_REMOVED");
		ExpectRecovered(Good, EFloorDataIssue::SaveUnknownLayout);
	});

	// LF-SAV-004: 固定数超過・固定ポイントの無いモジュール
	It(TEXT("AnchorOverLimitResetsZone"), [this]()
	{
		ZoneOf(Good).AnchoredModules = { FFloorA01P01Zone::IdB, FFloorA01P01Zone::IdC };
		ExpectRecovered(Good, EFloorDataIssue::SaveInvalidAnchor);
	});

	It(TEXT("DisallowedOrOverlappingPlacementResetsZone"), [this]()
	{
		ZoneOf(Good).Modules[FFloorA01P01Zone::IdC].Slot = FIntVector(1, 0, 0); // B と重なり、許可外
		ExpectRecovered(Good, EFloorDataIssue::SaveInvalidPlacement);
	});

	It(TEXT("MovedFixedModuleResetsZone"), [this]()
	{
		ZoneOf(Good).Modules[FFloorA01P01Zone::IdD].Slot = FIntVector(3, 5, 0);
		ExpectRecovered(Good, EFloorDataIssue::SaveInvalidPlacement);
	});

	It(TEXT("UnknownPowerNodeOrDoorResetsZone"), [this]()
	{
		ZoneOf(Good).PowerSwitches.Add(TEXT("PS_GHOST"), true);
		ZoneOf(Good).Doors.Add(FName(TEXT("DOOR_CD")), 200);
		ExpectRecovered(Good, EFloorDataIssue::SaveUnknownFacility);
	});

	// このレベルに無い区画のスナップショットは捨て、正しい区画はそのまま使う
	It(TEXT("UnknownZoneIsDroppedOthersKept"), [this]()
	{
		FFloorZoneSnapshot Ghost = ZoneOf(Good);
		Ghost.ZoneId = TEXT("ZZ_GHOST");
		Good->Zones.Add(Ghost);
		BuildWorld();
		FFloorLoadReport Report;
		Save->ApplySaveGame(Good, &Report);
		TestWorld->Tick(0.1f);
		TestTrue(TEXT("issue reported"), HasIssue(Report, EFloorDataIssue::SaveZoneMismatch));
		TestEqual(TEXT("no zone reset"), Report.ResetZones.Num(), 0);
		TestEqual(TEXT("valid zone applied (C at P1)"), SlotOfC(), FIntVector(2, 0, 0));
	});

	// LF-SAV-010: 復旧したら元ファイルを _Backup に残し、元のスロットはそのまま
	It(TEXT("RecoveryKeepsBackupOfOriginalFile"), [this]()
	{
		ZoneOf(Good).LayoutId = TEXT("A01P01_P9_REMOVED");
		TArray<uint8> Bytes;
		TestTrue(TEXT("encode"), UFloorSaveSubsystem::EncodeSave(Good, Bytes));
		TestTrue(TEXT("write"), FFileHelper::SaveArrayToFile(Bytes, *SlotFilePath(Save->GetSlotName(2))));

		BuildWorld();
		FFloorLoadReport Report;
		TestEqual(TEXT("loaded"), Save->LoadAndApplySlot(2, &Report), EFloorLoadResult::Loaded);
		TestTrue(TEXT("recovered"), Report.bRecovered);
		TestEqual(TEXT("backup name"), Report.BackupSlotName, Save->GetSlotName(2) + TEXT("_Backup"));
		TArray<uint8> Backup, Original;
		FFileHelper::LoadFileToArray(Backup, *SlotFilePath(Report.BackupSlotName));
		FFileHelper::LoadFileToArray(Original, *SlotFilePath(Save->GetSlotName(2)));
		TestTrue(TEXT("backup equals original"), Backup == Bytes);
		TestTrue(TEXT("original untouched by loading"), Original == Bytes);
		TestEqual(TEXT("active slot"), Save->GetActiveSlot(), 2);
		TestEqual(TEXT("load does not write"), Save->GetWriteCount(), 0);
	});

	// 読めない・未知の版のスロットは書き込み先にしない（次の自動保存で上書きしない）
	It(TEXT("RejectedSlotIsNotActivated"), [this]()
	{
		Good->DataVersion = ULostFloorSaveGame::CurrentDataVersion + 1;
		TArray<uint8> Bytes;
		UFloorSaveSubsystem::EncodeSave(Good, Bytes);
		FFileHelper::SaveArrayToFile(Bytes, *SlotFilePath(Save->GetSlotName(3)));
		BuildWorld();
		TestEqual(TEXT("unknown version"), Save->LoadAndApplySlot(3, nullptr), EFloorLoadResult::UnknownVersion);
		TestEqual(TEXT("not active"), Save->GetActiveSlot(), 0);
		TestEqual(TEXT("autosave refused"), Save->RequestAutoSave(TEXT("Test")), EFloorSaveResult::RejectedNoSlot);
		TArray<uint8> After;
		FFileHelper::LoadFileToArray(After, *SlotFilePath(Save->GetSlotName(3)));
		TestTrue(TEXT("file untouched"), After == Bytes);
	});
}
