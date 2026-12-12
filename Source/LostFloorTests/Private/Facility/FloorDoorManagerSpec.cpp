// LOST FLOOR - 扉・シャッター・電力を Manager 経由で動かす機能テスト（T08 / Issue #7）
// 仕様: LF-DR-003/004, LF-PWR-009, LF-TST-004/009/020/021/027/030
// 正解: 03_初期パズル詳細設計 §5.1 / §5.3 / §6

#include "Misc/AutomationTest.h"
#include "Fixtures/FloorTestZone.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorConnectorComponent.h"
#include "Facility/FloorDoor.h"

namespace FloorDoorManagerTest
{
	UFloorConnectorComponent* FindConnector(const AFloorModule* Module, const TCHAR* Id)
	{
		for (UFloorConnectorComponent* Connector : Module->GetConnectors())
		{
			if (Connector->ConnectorId == FName(Id))
			{
				return Connector;
			}
		}
		return nullptr;
	}
}

BEGIN_DEFINE_SPEC(FFloorDoorManagerSpec, "LostFloor.Facility.DoorManager",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	TUniquePtr<FFloorTestWorld> TestWorld;
	FFloorA01P01Zone Zone;

	/** 03 §5.3 のシャッター期待値（A.E, B.W, B.E, C.W, C.E, D.W の開/閉） */
	void TestShutters(const TCHAR* What, std::initializer_list<bool> Expected)
	{
		using namespace FloorDoorManagerTest;
		const UFloorConnectorComponent* Connectors[] = {
			FindConnector(Zone.A, TEXT("E")), FindConnector(Zone.B, TEXT("W")), FindConnector(Zone.B, TEXT("E")),
			FindConnector(Zone.C, TEXT("W")), FindConnector(Zone.C, TEXT("E")), FindConnector(Zone.D, TEXT("W")) };
		int32 I = 0;
		for (const bool bOpen : Expected)
		{
			TestEqual(*FString::Printf(TEXT("%s shutter #%d open"), What, I), Connectors[I]->IsShutterOpen(), bOpen);
			++I;
		}
	}
	/** Layout を適用し、変更が終わるまで Tick する。開始できて完了したら true */
	bool ApplyAndWait(const UFloorLayoutData* Layout)
	{
		const bool bDone = Zone.Manager->RequestApplyLayout(Layout).IsExecutable()
			&& TestWorld->TickUntil([this]() { return !Zone.Manager->IsStructureChanging(); }, 15.f);
		TestWorld->Tick(1.f); // シャッターが開き切るまで
		return bDone;
	}
END_DEFINE_SPEC(FFloorDoorManagerSpec)

void FFloorDoorManagerSpec::Define()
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

	It(TEXT("S0_InitialShuttersAndDoor"), [this]()
	{
		TestShutters(TEXT("S0"), { true, true, false, false, false, false });
		TestEqual(TEXT("DOOR_CD"), (int32)Zone.DoorCD->GetDoorState(), (int32)EFloorDoorState::Closed);
		TestTrue(TEXT("A reaches B"), Zone.Manager->IsModuleReachable(FFloorA01P01Zone::IdA, FFloorA01P01Zone::IdB));
		TestFalse(TEXT("A reaches C"), Zone.Manager->IsModuleReachable(FFloorA01P01Zone::IdA, FFloorA01P01Zone::IdC));
	});

	// LF-TST-005 / 016: プレビュー分類と拒否理由
	It(TEXT("PreviewClassifiesLayouts"), [this]()
	{
		TestEqual(TEXT("P0"), (int32)Zone.Manager->PreviewLayout(Zone.P0).Result, (int32)EFloorPreviewResult::DestinationUnreachable);
		TestEqual(TEXT("P1"), (int32)Zone.Manager->PreviewLayout(Zone.P1).Result, (int32)EFloorPreviewResult::ConnectedButLocked);
		TestEqual(TEXT("P2"), (int32)Zone.Manager->PreviewLayout(Zone.P2).Result, (int32)EFloorPreviewResult::DestinationUnreachable);
	});

	// LF-MOV-002 / LF-TST-009
	It(TEXT("RejectsWhenPlayerInsideMovingModule"), [this]()
	{
		Zone.Manager->PlayerFootLocationOverride = FVector(800.f, 400.f, 0.f); // C の中
		const FFloorValidationResult Result = Zone.Manager->PreviewLayout(Zone.P1);
		TestEqual(TEXT("result"), (int32)Result.Result, (int32)EFloorPreviewResult::NotExecutable);
		TestTrue(TEXT("PlayerOccupied"), Result.Reasons.Contains(EFloorRejectReason::PlayerOccupied));
	});

	// LF-MOV-001 / LF-TST-021: B.E の安全領域（x=480〜720）
	It(TEXT("RejectsWhenPlayerInBoundaryZone"), [this]()
	{
		Zone.Manager->PlayerFootLocationOverride = FVector(480.f, 0.f, 0.f);
		TestTrue(TEXT("x=480 BoundaryOccupied"), Zone.Manager->PreviewLayout(Zone.P1).Reasons.Contains(EFloorRejectReason::BoundaryOccupied));
		Zone.Manager->PlayerFootLocationOverride = FVector(470.f, 0.f, 0.f);
		TestTrue(TEXT("x=470 executable"), Zone.Manager->PreviewLayout(Zone.P1).IsExecutable());
	});

	// LF-DR-004 / LF-TST-020 / LF-TST-030: 電源ON前後で Traversal が切り替わる
	It(TEXT("PowerOnOpensDoorAndTraversal"), [this]()
	{
		TestTrue(TEXT("apply P1"), ApplyAndWait(Zone.P1));
		TestTrue(TEXT("S1 C-D physical"), Zone.Manager->IsModulePhysicallyConnected(FFloorA01P01Zone::IdC, FFloorA01P01Zone::IdD));
		TestFalse(TEXT("S1 A reaches D"), Zone.Manager->IsModuleReachable(FFloorA01P01Zone::IdA, FFloorA01P01Zone::IdD));
		TestEqual(TEXT("S1 DOOR_CD"), (int32)Zone.DoorCD->GetDoorState(), (int32)EFloorDoorState::Closed);
		TestShutters(TEXT("S1"), { true, true, true, true, true, true });

		TestTrue(TEXT("power on"), Zone.Manager->SetPowerNodeOn(TEXT("PS_C"), true));
		TestTrue(TEXT("consumer powered"), Zone.Manager->IsPowerNodePowered(TEXT("CONS_DOOR_CD")));
		TestTrue(TEXT("door opens"), TestWorld->TickUntil([this]() { return Zone.DoorCD->GetDoorState() == EFloorDoorState::Open; }, 3.f));
		TestTrue(TEXT("S2 A reaches D"), Zone.Manager->IsModuleReachable(FFloorA01P01Zone::IdA, FFloorA01P01Zone::IdD));
	});

	// LF-PWR-009 / Q-11 / Q-13: S4 = 扉は開いたまま保持、D.W のシャッターは閉
	It(TEXT("S4_DoorHoldsOpenWhenPowerIsCut"), [this]()
	{
		TestTrue(TEXT("apply P1"), ApplyAndWait(Zone.P1));
		Zone.Manager->SetPowerNodeOn(TEXT("PS_C"), true);
		TestWorld->TickUntil([this]() { return Zone.DoorCD->GetDoorState() == EFloorDoorState::Open; }, 3.f);

		Zone.Manager->PlayerFootLocationOverride = FVector(-100.f, 0.f, 0.f);
		TestTrue(TEXT("apply P0"), ApplyAndWait(Zone.P0));
		TestFalse(TEXT("consumer"), Zone.Manager->IsPowerNodePowered(TEXT("CONS_DOOR_CD")));
		TestTrue(TEXT("PS_C stays on"), Zone.Manager->IsPowerNodePowered(TEXT("PS_C")));
		TestEqual(TEXT("DOOR_CD hold"), (int32)Zone.DoorCD->GetDoorState(), (int32)EFloorDoorState::Open);
		TestShutters(TEXT("S4"), { true, true, false, false, false, false });
		TestFalse(TEXT("A reaches D"), Zone.Manager->IsModuleReachable(FFloorA01P01Zone::IdA, FFloorA01P01Zone::IdD));

		// S5: P1 を再適用すると電源ON済みで実行可・到達可
		TestEqual(TEXT("S5 preview"), (int32)Zone.Manager->PreviewLayout(Zone.P1).Result, (int32)EFloorPreviewResult::Executable);
		TestTrue(TEXT("apply P1 again"), ApplyAndWait(Zone.P1));
		TestTrue(TEXT("S5 A reaches D"), Zone.Manager->IsModuleReachable(FFloorA01P01Zone::IdA, FFloorA01P01Zone::IdD));
	});
}
