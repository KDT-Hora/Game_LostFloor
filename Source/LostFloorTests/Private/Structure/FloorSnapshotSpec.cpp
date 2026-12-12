// LOST FLOOR - スナップショットとパズル初期化の機能テスト（T11 / Issue #10）
// 仕様: LF-SAV-003/011/012、技術設計書 §9、03_初期パズル詳細設計 §6（初期化で S0 に戻る, PS_C も OFF）

#include "Misc/AutomationTest.h"
#include "Fixtures/FloorTestZone.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorConnectorComponent.h"
#include "Facility/FloorDoor.h"
#include "Power/FloorPowerNodeComponent.h"

BEGIN_DEFINE_SPEC(FFloorSnapshotSpec, "LostFloor.Structure.Snapshot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	TUniquePtr<FFloorTestWorld> TestWorld;
	FFloorA01P01Zone Zone;

	void ApplyAndWait(const UFloorLayoutData* Layout)
	{
		TestTrue(TEXT("apply"), Zone.Manager->RequestApplyLayout(Layout).IsExecutable());
		TestTrue(TEXT("settled"), TestWorld->TickUntil([this]() { return !Zone.Manager->IsStructureChanging(); }, 15.f));
	}

	/** S2（P1 + 電源ON + 扉開）まで進める */
	void ReachS2()
	{
		ApplyAndWait(Zone.P1);
		Zone.Manager->SetPowerNodeOn(TEXT("PS_C"), true);
		TestWorld->TickUntil([this]() { return Zone.DoorCD->GetDoorState() == EFloorDoorState::Open; }, 3.f);
	}
END_DEFINE_SPEC(FFloorSnapshotSpec)

void FFloorSnapshotSpec::Define()
{
	BeforeEach([this]()
	{
		TestWorld = MakeUnique<FFloorTestWorld>();
		Zone = FFloorA01P01Zone::Spawn(TestWorld->Get());
	});

	AfterEach([this]()
	{
		TestWorld.Reset();
	});

	It(TEXT("CapturesStableState"), [this]()
	{
		ReachS2();
		const FFloorZoneSnapshot Snapshot = Zone.Manager->CaptureSnapshot();
		TestTrue(TEXT("valid"), Snapshot.IsValid());
		TestEqual(TEXT("layout"), Snapshot.LayoutId, FName(TEXT("A01P01_P1_ROUTE_OPEN")));
		TestEqual(TEXT("C slot"), Snapshot.Modules[FFloorA01P01Zone::IdC].Slot, FIntVector(2, 0, 0));
		TestTrue(TEXT("PS_C on"), Snapshot.PowerSwitches[TEXT("PS_C")]);
		TestEqual(TEXT("door"), (int32)Snapshot.Doors[TEXT("DOOR_CD")], (int32)EFloorDoorState::Open);
	});

	It(TEXT("RefusesCaptureWhileChanging"), [this]()
	{
		Zone.Manager->RequestApplyLayout(Zone.P1);
		TestFalse(TEXT("invalid while moving"), Zone.Manager->CaptureSnapshot().IsValid());
		TestFalse(TEXT("restore refused while moving"), Zone.Manager->RestoreSnapshot(Zone.Manager->GetInitialSnapshot()));
		TestWorld->TickUntil([this]() { return !Zone.Manager->IsStructureChanging(); }, 15.f);
	});

	// LF-SAV-012 / 03 §6: 初期化で S0 に戻る（PS_C も OFF）
	It(TEXT("ResetPuzzleReturnsToS0"), [this]()
	{
		ReachS2();
		TestTrue(TEXT("A reaches D in S2"), Zone.Manager->IsModuleReachable(FFloorA01P01Zone::IdA, FFloorA01P01Zone::IdD));

		TestTrue(TEXT("reset"), Zone.Manager->ResetPuzzle());
		TestEqual(TEXT("C at (2,1,0)"), Zone.C->GetActorLocation(), FVector(800.f, 400.f, 0.f));
		TestFalse(TEXT("PS_C off"), Zone.Manager->FindPowerNode(TEXT("PS_C"))->IsOn());
		TestFalse(TEXT("CONS unpowered"), Zone.Manager->IsPowerNodePowered(TEXT("CONS_DOOR_CD")));
		TestEqual(TEXT("door closed"), (int32)Zone.DoorCD->GetDoorState(), (int32)EFloorDoorState::Closed);
		TestFalse(TEXT("B-C not connected"), Zone.Manager->IsModulePhysicallyConnected(FFloorA01P01Zone::IdB, FFloorA01P01Zone::IdC));
		TestEqual(TEXT("layout id"), Zone.Manager->GetCurrentLayoutId(), FName(NAME_None));
		TestEqual(TEXT("P1 preview is S0 again"), (int32)Zone.Manager->PreviewLayout(Zone.P1).Result, (int32)EFloorPreviewResult::ConnectedButLocked);
	});

	It(TEXT("RestoreRoundTrip"), [this]()
	{
		ReachS2();
		const FFloorZoneSnapshot S2 = Zone.Manager->CaptureSnapshot();
		Zone.Manager->ResetPuzzle();
		TestTrue(TEXT("restore S2"), Zone.Manager->RestoreSnapshot(S2));
		TestEqual(TEXT("C at (2,0,0)"), Zone.C->GetActorLocation(), FVector(800.f, 0.f, 0.f));
		TestEqual(TEXT("door open"), (int32)Zone.DoorCD->GetDoorState(), (int32)EFloorDoorState::Open);
		TestTrue(TEXT("A reaches D"), Zone.Manager->IsModuleReachable(FFloorA01P01Zone::IdA, FFloorA01P01Zone::IdD));
		for (const UFloorConnectorComponent* Connector : Zone.C->GetConnectors())
		{
			TestTrue(TEXT("C shutters open immediately"), Connector->IsShutterOpen());
		}
	});
}
