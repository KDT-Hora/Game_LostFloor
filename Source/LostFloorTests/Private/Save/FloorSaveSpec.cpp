// LOST FLOOR - セーブの基盤のテスト（P3-03）
// 仕様: LF-SAV-001（安定状態でのみ確定・集約）、LF-SAV-002 / 003 / 005 / 011 / 014（保存項目）、LF-SAV-010（データバージョン）、
//       LF-SAV-015（3 スロット・手動保存・保存禁止状態の拒否）、LF-TST-014 / 031、05 Q-29
// スロットは本番と別の接頭辞（LFTest_Slot）を使い、各テストの後で消す。

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Fixtures/FloorTestZone.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorLayoutData.h"
#include "Power/FloorPowerNodeComponent.h"
#include "Facility/FloorDoor.h"
#include "Gameplay/FloorCheckpoint.h"
#include "Gameplay/FloorRespawnComponent.h"
#include "Gameplay/FloorExplorationSubsystem.h"
#include "Save/FloorSaveSubsystem.h"
#include "Save/LostFloorSaveGame.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"

namespace FloorSaveTest
{
	const TCHAR* Prefix = TEXT("LFTest_Slot");

	FString SlotFilePath(int32 Slot)
	{
		return FPaths::ProjectSavedDir() / TEXT("SaveGames") / FString::Printf(TEXT("%s%d.sav"), Prefix, Slot);
	}
}

BEGIN_DEFINE_SPEC(FFloorSaveSpec, "LostFloor.Save.Foundation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	TUniquePtr<FFloorTestWorld> TestWorld;
	FFloorA01P01Zone Zone;
	APlayerController* PC = nullptr;
	ACharacter* Character = nullptr;
	UFloorRespawnComponent* Respawn = nullptr;
	UFloorSaveSubsystem* Save = nullptr;
	float HalfHeight = 0.f;

	/** ワールド・区画・自キャラを作る（ロードの確認では作り直す） */
	void BuildWorld()
	{
		TestWorld = MakeUnique<FFloorTestWorld>();
		Zone = FFloorA01P01Zone::Spawn(TestWorld->Get());
		PC = TestWorld->Get()->SpawnActor<APlayerController>();
		Character = TestWorld->Get()->SpawnActor<ACharacter>(FVector(-100.f, 0.f, 100.f), FRotator::ZeroRotator);
		HalfHeight = Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		Character->SetActorLocation(FVector(-100.f, 0.f, HalfHeight));
		PC->Possess(Character);
		Respawn = NewObject<UFloorRespawnComponent>(PC);
		Respawn->RegisterComponent();
		Save = TestWorld->Get()->GetSubsystem<UFloorSaveSubsystem>();
		Save->SlotPrefix = FloorSaveTest::Prefix;
		TestWorld->Tick(0.05f); // 開始チェックポイント
	}

	void ApplyAndWait(UFloorLayoutData* Layout)
	{
		Zone.Manager->RequestApplyLayout(Layout);
		TestWorld->TickUntil([this]() { return !Zone.Manager->IsStructureChanging(); }, 10.f);
	}

	FIntVector SlotOfC()
	{
		FIntVector Slot;
		int32 Yaw = 0;
		Zone.Manager->GetCurrentPlacement(Zone.C, Slot, Yaw);
		return Slot;
	}

	/** D の中に置いたチェックポイントを有効にする（→ 自動保存の要求） */
	AFloorCheckpoint* ActivateCheckpointInD()
	{
		AFloorCheckpoint* Checkpoint = TestWorld->Get()->SpawnActor<AFloorCheckpoint>(Zone.D->GetActorLocation(), FRotator::ZeroRotator);
		Checkpoint->CheckpointId = TEXT("CP_TEST_D");
		Checkpoint->AttachToActor(Zone.D, FAttachmentTransformRules::KeepWorldTransform);
		TestTrue(TEXT("checkpoint activated"), Respawn->ActivateCheckpoint(Checkpoint));
		return Checkpoint;
	}

	ULostFloorSaveGame* Load(int32 Slot)
	{
		ULostFloorSaveGame* Out = nullptr;
		TestEqual(TEXT("load result"), Save->LoadSlot(Slot, Out), EFloorLoadResult::Loaded);
		return Out;
	}
END_DEFINE_SPEC(FFloorSaveSpec)

void FFloorSaveSpec::Define()
{
	using namespace FloorSaveTest;

	BeforeEach([this]()
	{
		BuildWorld();
		for (int32 Slot = 1; Slot <= UFloorSaveSubsystem::NumSlots; ++Slot)
		{
			Save->DeleteSlot(Slot);
		}
	});

	AfterEach([this]()
	{
		for (int32 Slot = 1; Slot <= UFloorSaveSubsystem::NumSlots; ++Slot)
		{
			Save->DeleteSlot(Slot);
		}
		TestWorld.Reset();
	});

	It(TEXT("SlotNames"), [this]()
	{
		TestEqual(TEXT("slot 1"), Save->GetSlotName(1), FString(TEXT("LFTest_Slot1")));
		TestFalse(TEXT("slot 0 invalid"), UFloorSaveSubsystem::IsValidSlot(0));
		TestFalse(TEXT("slot 4 invalid"), UFloorSaveSubsystem::IsValidSlot(4));
		TestEqual(TEXT("no active slot"), Save->RequestAutoSave(TEXT("Test")), EFloorSaveResult::RejectedNoSlot);
		TestEqual(TEXT("empty slot"), Save->GetSlotSummary(3).State, EFloorLoadResult::NoData);
	});

	// LF-TST-014: チェックポイントで保存 → ワールドを作り直してロード → 同じ安定状態（構造・電力・扉・進行・探索）
	It(TEXT("SaveThenLoadRestoresStableState"), [this]()
	{
		Save->SetActiveSlot(1);
		Save->CurrentAreaId = TEXT("AREA01");
		ApplyAndWait(Zone.P1);
		Zone.Manager->SetPowerNodeOn(TEXT("PS_C"), true);
		TestWorld->TickUntil([this]() { return Zone.DoorCD->GetDoorState() == EFloorDoorState::Open; }, 5.f);
		TestWorld->Get()->GetSubsystem<UFloorExplorationSubsystem>()->MarkEntered(FFloorA01P01Zone::IdC);
		Save->SetFlag(TEXT("A01_P02_Cleared"));
		Save->MarkEventCompleted(TEXT("EV_TEST"));
		ActivateCheckpointInD(); // 自動保存（S2 の状態）
		TestEqual(TEXT("written"), Save->GetWriteCount(), 2); // フラグ + チェックポイント
		const FTransform SavedTransform = Respawn->GetRespawnTransform();

		// 再起動の代わりにワールドを作り直す
		BuildWorld();
		TestEqual(TEXT("fresh world: C back at P0"), SlotOfC(), FIntVector(2, 1, 0));
		ULostFloorSaveGame* Loaded = Load(1);
		if (!Loaded)
		{
			return;
		}
		TestEqual(TEXT("version"), Loaded->DataVersion, ULostFloorSaveGame::CurrentDataVersion);
		TestEqual(TEXT("area"), Loaded->AreaId, FName(TEXT("AREA01")));
		TestEqual(TEXT("checkpoint id"), Loaded->CheckpointId, FName(TEXT("CP_TEST_D")));
		TestTrue(TEXT("apply"), Save->ApplySaveGame(Loaded));
		TestWorld->Tick(0.1f);

		TestEqual(TEXT("C at P1"), SlotOfC(), FIntVector(2, 0, 0));
		TestTrue(TEXT("PS_C on"), Zone.Manager->FindPowerNode(TEXT("PS_C"))->IsOn());
		TestEqual(TEXT("door open"), Zone.DoorCD->GetDoorState(), EFloorDoorState::Open);
		TestTrue(TEXT("D reachable from A"), Zone.Manager->IsModuleReachable(FFloorA01P01Zone::IdA, FFloorA01P01Zone::IdD));
		TestTrue(TEXT("flag"), Save->HasFlag(TEXT("A01_P02_Cleared")));
		TestTrue(TEXT("event history"), Save->IsEventCompleted(TEXT("EV_TEST")));
		TestTrue(TEXT("exploration"), TestWorld->Get()->GetSubsystem<UFloorExplorationSubsystem>()->GetDiscovery(FFloorA01P01Zone::IdC).bEntered);
		TestEqual(TEXT("respawn checkpoint"), Respawn->GetCheckpointId(), FName(TEXT("CP_TEST_D")));
		TestTrue(TEXT("pawn at checkpoint"), FVector::Dist2D(Character->GetActorLocation(), SavedTransform.GetLocation()) < 1.f);
		TestEqual(TEXT("load does not write"), Save->GetWriteCount(), 0);
	});

	// LF-SAV-014: 構造はチェックポイント時点、記録は最新
	It(TEXT("RecordsAreNewerThanCheckpointSnapshot"), [this]()
	{
		Save->SetActiveSlot(1);
		ApplyAndWait(Zone.P1); // チェックポイント（開始時 = P0）以降の変更
		TestTrue(TEXT("record"), Save->AddRecord(TEXT("LOG_TEST_01")));
		TestFalse(TEXT("record twice"), Save->AddRecord(TEXT("LOG_TEST_01")));
		ULostFloorSaveGame* Loaded = Load(1);
		if (!Loaded)
		{
			return;
		}
		TestTrue(TEXT("record saved"), Loaded->Progress.Records.Contains(TEXT("LOG_TEST_01")));
		const FFloorZoneSnapshot* ZoneSave = Loaded->Zones.FindByPredicate([](const FFloorZoneSnapshot& Z) { return Z.ZoneId == FFloorA01P01Zone::ZoneId; });
		if (TestNotNull(TEXT("zone saved"), ZoneSave))
		{
			TestEqual(TEXT("C at checkpoint position (P0)"), ZoneSave->Modules.FindRef(FFloorA01P01Zone::IdC).Slot, FIntVector(2, 1, 0));
		}
	});

	// LF-SAV-001: 構造変更中の要求は延期し、完了後に 1 回だけ書く
	It(TEXT("AutoSaveDeferredAndAggregatedDuringStructureChange"), [this]()
	{
		Save->SetActiveSlot(1);
		Zone.Manager->RequestApplyLayout(Zone.P1);
		TestWorld->Tick(0.1f);
		TestTrue(TEXT("changing"), Zone.Manager->IsStructureChanging());
		TestFalse(TEXT("unstable"), Save->IsStable());
		TestEqual(TEXT("1st"), Save->RequestAutoSave(TEXT("A")), EFloorSaveResult::Deferred);
		TestEqual(TEXT("2nd"), Save->RequestAutoSave(TEXT("B")), EFloorSaveResult::Deferred);
		Save->SetFlag(TEXT("FLAG_DURING_MOVE"));
		TestEqual(TEXT("nothing written yet"), Save->GetWriteCount(), 0);
		TestFalse(TEXT("no file yet"), UGameplayStatics::DoesSaveGameExist(Save->GetSlotName(1), 0));

		TestWorld->TickUntil([this]() { return !Zone.Manager->IsStructureChanging(); }, 10.f);
		TestWorld->Tick(0.1f);
		TestEqual(TEXT("written once"), Save->GetWriteCount(), 1);
		TestFalse(TEXT("no longer pending"), Save->HasPendingAutoSave());
		if (ULostFloorSaveGame* Loaded = Load(1))
		{
			TestTrue(TEXT("flag in save"), Loaded->Progress.Flags.Contains(TEXT("FLAG_DURING_MOVE")));
		}
	});

	// LF-SAV-015 / LF-TST-031: 保存禁止状態の手動保存は拒否し、既存データを壊さない
	It(TEXT("ManualSaveRejectedWhileUnstable"), [this]()
	{
		Save->SetFlag(TEXT("FIRST"));
		TestEqual(TEXT("manual save"), Save->ManualSave(2), EFloorSaveResult::Saved);
		TestEqual(TEXT("active slot follows manual save"), Save->GetActiveSlot(), 2);
		TArray<uint8> Before;
		FFileHelper::LoadFileToArray(Before, *SlotFilePath(2));

		Zone.Manager->RequestApplyLayout(Zone.P1);
		TestWorld->Tick(0.1f);
		Save->SetFlag(TEXT("SECOND")); // 自動保存は延期される
		TestEqual(TEXT("rejected"), Save->ManualSave(2), EFloorSaveResult::RejectedUnstable);
		TArray<uint8> After;
		FFileHelper::LoadFileToArray(After, *SlotFilePath(2));
		TestTrue(TEXT("file untouched"), Before == After && Before.Num() > 0);
	});

	// LF-TST-031: 3 スロットは独立
	It(TEXT("SlotsAreIndependent"), [this]()
	{
		Save->SetFlag(TEXT("ONLY_ONE"));
		Save->ManualSave(1);
		Save->SetActiveSlot(0); // 以降の自動保存でスロット 1 を書き換えない（手動保存はそのスロットを書き込み先にする）
		Save->SetFlag(TEXT("BOTH"));
		Save->ManualSave(2);
		ULostFloorSaveGame* One = Load(1);
		ULostFloorSaveGame* Two = Load(2);
		if (One && Two)
		{
			TestTrue(TEXT("slot1 has its flag"), One->Progress.Flags.Contains(TEXT("ONLY_ONE")));
			TestFalse(TEXT("slot1 lacks later flag"), One->Progress.Flags.Contains(TEXT("BOTH")));
			TestTrue(TEXT("slot2 has later flag"), Two->Progress.Flags.Contains(TEXT("BOTH")));
		}
		TestEqual(TEXT("slot3 empty"), Save->GetSlotSummary(3).State, EFloorLoadResult::NoData);
		TestEqual(TEXT("summary"), Save->GetSlotSummary(1).State, EFloorLoadResult::Loaded);
		TestTrue(TEXT("delete"), Save->DeleteSlot(1));
		TestEqual(TEXT("deleted"), Save->GetSlotSummary(1).State, EFloorLoadResult::NoData);
	});

	// LF-SAV-010 / Q-29: 未知のバージョン・破損データは読み込みを拒否し、元ファイルを上書きしない
	It(TEXT("UnknownVersionAndCorruptAreRejectedWithoutOverwrite"), [this]()
	{
		ULostFloorSaveGame* Future = Save->CaptureSaveGame();
		Future->DataVersion = ULostFloorSaveGame::CurrentDataVersion + 1;
		TArray<uint8> FutureBytes;
		TestTrue(TEXT("encode future"), UFloorSaveSubsystem::EncodeSave(Future, FutureBytes));
		TestTrue(TEXT("write future"), FFileHelper::SaveArrayToFile(FutureBytes, *SlotFilePath(1)));

		ULostFloorSaveGame* Out = nullptr;
		TestEqual(TEXT("unknown version"), Save->LoadSlot(1, Out), EFloorLoadResult::UnknownVersion);
		TestNull(TEXT("no object"), Out);

		const TArray<uint8> Garbage = { 'N', 'O', 'T', 'A', 'S', 'A', 'V', 'E', 0, 1, 2, 3 };
		TestTrue(TEXT("write garbage"), FFileHelper::SaveArrayToFile(Garbage, *SlotFilePath(2)));
		TestEqual(TEXT("corrupt"), Save->LoadSlot(2, Out), EFloorLoadResult::Corrupt);

		TArray<uint8> FutureAfter, GarbageAfter;
		FFileHelper::LoadFileToArray(FutureAfter, *SlotFilePath(1));
		FFileHelper::LoadFileToArray(GarbageAfter, *SlotFilePath(2));
		TestTrue(TEXT("future file untouched"), FutureAfter == FutureBytes);
		TestTrue(TEXT("garbage file untouched"), GarbageAfter == Garbage);
		TestEqual(TEXT("summary shows corrupt"), Save->GetSlotSummary(2).State, EFloorLoadResult::Corrupt);
	});

	// 正しいファイルの途中切れ・1 バイト化けも Corrupt（CRC で止め、エンジンの読み込みに渡さない）
	It(TEXT("TruncatedOrBitFlippedIsCorrupt"), [this]()
	{
		TestEqual(TEXT("save"), Save->ManualSave(1), EFloorSaveResult::Saved);
		TArray<uint8> Good;
		FFileHelper::LoadFileToArray(Good, *SlotFilePath(1));
		ULostFloorSaveGame* Out = nullptr;
		TestEqual(TEXT("good file loads"), UFloorSaveSubsystem::DecodeSave(Good, Out), EFloorLoadResult::Loaded);

		TArray<uint8> Truncated(Good.GetData(), Good.Num() / 2);
		TestEqual(TEXT("truncated"), UFloorSaveSubsystem::DecodeSave(Truncated, Out), EFloorLoadResult::Corrupt);
		TArray<uint8> Flipped = Good;
		Flipped[Flipped.Num() - 5] ^= 0x5A;
		TestEqual(TEXT("bit flipped"), UFloorSaveSubsystem::DecodeSave(Flipped, Out), EFloorLoadResult::Corrupt);
		TestEqual(TEXT("empty"), UFloorSaveSubsystem::DecodeSave(TArray<uint8>(), Out), EFloorLoadResult::Corrupt);
		TestNull(TEXT("no object"), Out);
	});
}
