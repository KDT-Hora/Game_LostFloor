// LOST FLOOR - 区画間ゲートのテスト（P3-08, 08 §9.1 / 05 Q-30）
// ゲート: 固定モジュールの接続口に付ける。シャッターは常に開、スキャン・マップでは「区画の出入口」、未接続エラーにしない。
// 構造変更中も閉じない。移動モジュールに付けるとデータ検証で警告。

#include "Misc/AutomationTest.h"
#include "Fixtures/FloorTestZone.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorConnectorComponent.h"
#include "Structure/FloorLayoutData.h"

namespace FloorZoneGateTest
{
	const FName ZoneX(TEXT("TGX")), ZoneY(TEXT("TGY"));

	AFloorStructureManager* SpawnManager(UWorld* World, FName ZoneId, TArray<TObjectPtr<UFloorLayoutData>> Layouts = {})
	{
		FActorSpawnParameters Params;
		Params.bDeferConstruction = true;
		AFloorStructureManager* Manager = World->SpawnActor<AFloorStructureManager>(AFloorStructureManager::StaticClass(), FTransform::Identity, Params);
		Manager->ZoneId = ZoneId;
		Manager->AvailableLayouts = MoveTemp(Layouts);
		Manager->PlayerFootLocationOverride = FVector(-10000.f, 0.f, 0.f);
		Manager->FinishSpawning(FTransform::Identity);
		return Manager;
	}

	const FFloorConnectorStatus* FindGateStatus(const TArray<FFloorConnectorStatus>& Statuses, FName Module, FName Connector)
	{
		return Statuses.FindByPredicate([&](const FFloorConnectorStatus& S) { return S.ModuleId == Module && S.ConnectorId == Connector; });
	}
}

BEGIN_DEFINE_SPEC(FFloorZoneGateSpec, "LostFloor.Structure.ZoneGate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	TUniquePtr<FFloorTestWorld> TestWorld;
	AFloorModule* XHall = nullptr;
	AFloorModule* XLift = nullptr;
	AFloorModule* YRoom = nullptr;
	UFloorConnectorComponent* XGate = nullptr;
	UFloorConnectorComponent* YGate = nullptr;
	UFloorConnectorComponent* XDeadEnd = nullptr;
	UFloorLayoutData* LiftAway = nullptr;
	AFloorStructureManager* ManagerX = nullptr;
	AFloorStructureManager* ManagerY = nullptr;
END_DEFINE_SPEC(FFloorZoneGateSpec)

void FFloorZoneGateSpec::Define()
{
	using namespace FloorZoneGateTest;

	// 区画 X: HALL(0,0) 固定（E=ゲート, N=相手なし, S⇄LIFT）、LIFT 移動 (0,-1)/(-1,-1)。区画 Y: ROOM(1,0) 固定（W=ゲート）
	BeforeEach([this]()
	{
		TestWorld = MakeUnique<FFloorTestWorld>();
		UWorld* World = TestWorld->Get();
		XHall = FloorTestBuild::SpawnModule(World, ZoneX, TEXT("TGX_HALL"), FIntVector(0, 0, 0), false);
		XGate = FloorTestBuild::AddConnector(XHall, TEXT("E"), FVector(200.f, 0.f, 0.f), 0.f);
		XGate->bZoneGate = true;
		XDeadEnd = FloorTestBuild::AddConnector(XHall, TEXT("N"), FVector(0.f, 200.f, 0.f), 90.f);
		FloorTestBuild::AddConnector(XHall, TEXT("S"), FVector(0.f, -200.f, 0.f), -90.f);
		XLift = FloorTestBuild::SpawnModule(World, ZoneX, TEXT("TGX_LIFT"), FIntVector(0, -1, 0), true, { FIntVector(0, -1, 0), FIntVector(-1, -1, 0) });
		FloorTestBuild::AddConnector(XLift, TEXT("N"), FVector(0.f, 200.f, 0.f), 90.f);
		LiftAway = FloorTestBuild::MakeLayout(TEXT("TGX_AWAY"), ZoneX, { { TEXT("TGX_LIFT"), FIntVector(-1, -1, 0) } }, {}, {}, { TEXT("TGX_LIFT") });
		YRoom = FloorTestBuild::SpawnModule(World, ZoneY, TEXT("TGY_ROOM"), FIntVector(1, 0, 0), false);
		YGate = FloorTestBuild::AddConnector(YRoom, TEXT("W"), FVector(-200.f, 0.f, 0.f), 180.f);
		YGate->bZoneGate = true;
		ManagerX = SpawnManager(World, ZoneX, { LiftAway });
		ManagerY = SpawnManager(World, ZoneY);
		TestWorld->Tick(1.f);
	});

	AfterEach([this]()
	{
		TestWorld.Reset();
	});

	It(TEXT("GateShuttersAreOpen"), [this]()
	{
		TestTrue(TEXT("X gate open"), XGate->IsShutterOpen());
		TestTrue(TEXT("Y gate open"), YGate->IsShutterOpen());
		TestTrue(TEXT("plain unconnected connector stays closed"), XDeadEnd->IsShutterClosed());
	});

	It(TEXT("GateIsReportedAsZoneExit"), [this]()
	{
		const TArray<FFloorConnectorStatus> Statuses = ManagerX->GetConnectorStatuses();
		const FFloorConnectorStatus* Gate = FindGateStatus(Statuses, TEXT("TGX_HALL"), TEXT("E"));
		const FFloorConnectorStatus* Dead = FindGateStatus(Statuses, TEXT("TGX_HALL"), TEXT("N"));
		if (TestNotNull(TEXT("gate status"), Gate) && TestNotNull(TEXT("dead end status"), Dead))
		{
			TestEqual(TEXT("gate"), Gate->State, EFloorLinkState::ZoneGate);
			TestEqual(TEXT("dead end"), Dead->State, EFloorLinkState::Disconnected);
		}
		TestEqual(TEXT("no data issues"), ManagerX->CollectZoneIssues().Num(), 0);
		TestEqual(TEXT("no data issues in Y"), ManagerY->CollectZoneIssues().Num(), 0);
	});

	It(TEXT("GateStaysOpenDuringStructureChange"), [this]()
	{
		ManagerX->RequestApplyLayout(LiftAway);
		TestWorld->Tick(0.2f);
		TestTrue(TEXT("changing"), ManagerX->IsStructureChanging());
		TestTrue(TEXT("gate open while changing"), XGate->IsShutterOpen());
		TestTrue(TEXT("done"), TestWorld->TickUntil([this]() { return !ManagerX->IsStructureChanging(); }, 10.f));
		TestTrue(TEXT("gate open after"), XGate->IsShutterOpen());
	});

	It(TEXT("GateOnMovableModuleIsDataIssue"), [this]()
	{
		UFloorConnectorComponent* Bad = FloorTestBuild::AddConnector(XLift, TEXT("W"), FVector(-200.f, 0.f, 0.f), 180.f);
		Bad->bZoneGate = true;
		const TArray<FFloorDataIssueEntry> Issues = ManagerX->CollectZoneIssues();
		TestTrue(TEXT("issue"), Issues.ContainsByPredicate([](const FFloorDataIssueEntry& E) { return E.Code == EFloorDataIssue::ZoneGateOnMovable; }));
	});
}
