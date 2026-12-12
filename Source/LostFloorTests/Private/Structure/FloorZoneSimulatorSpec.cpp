// LOST FLOOR - FFloorZoneSimulator / FFloorDoorRules のテスト（T06 / Issue #5）
// 仕様: LF-LAY-006/015, LF-CON-008/012, LF-DR-004, LF-PWR-009, LF-TST-004/005/016/030
// 正解: 03_初期パズル詳細設計 §5.1 / §5.2（期待状態表 S0〜S5）

#include "Misc/AutomationTest.h"
#include "Structure/FloorZoneSimulator.h"

namespace FloorZoneSimTest
{
	constexpr float Slot = 400.f;
	constexpr float Half = Slot * 0.5f;

	const FName A(TEXT("A01P01_A_START"));
	const FName B(TEXT("A01P01_B_CORRIDOR"));
	const FName C(TEXT("A01P01_C_POWER"));
	const FName D(TEXT("A01P01_D_CONTROL"));
	const FName DoorCD(TEXT("DOOR_CD"));
	const FName PS_C(TEXT("PS_C"));
	const FName PC_C_E(TEXT("PC_C_E"));
	const FName PC_D_W(TEXT("PC_D_W"));
	const FName CONS(TEXT("CONS_DOOR_CD"));

	FFloorConnectorDesc Conn(FName Module, const TCHAR* Id, float X, float Y, float NormalX)
	{
		FFloorConnectorDesc Desc;
		Desc.ModuleId = Module;
		Desc.ConnectorId = Id;
		Desc.Location = FVector(X, Y, 0.f);
		Desc.Normal = FVector(NormalX, 0.f, 0.f);
		return Desc;
	}

	FFloorPowerNodeDesc Power(FName Module, FName Id, EFloorPowerNodeType Type, bool bOn, TArray<FName> Links, const FVector& Location = FVector::ZeroVector, float NormalX = 1.f)
	{
		FFloorPowerNodeDesc Desc;
		Desc.ModuleId = Module;
		Desc.NodeId = Id;
		Desc.Type = Type;
		Desc.bOn = bOn;
		Desc.InternalLinks = MoveTemp(Links);
		Desc.Location = Location;
		Desc.Normal = FVector(NormalX, 0.f, 0.f);
		return Desc;
	}

	/** 初期パズル A01P01 の入力（03 §2 / §3、決定書 §2.1） */
	FFloorZoneSimInput InitialPuzzle(int32 CPowerY, bool bSourceOn, EFloorDoorState DoorState)
	{
		FFloorZoneSimInput In;
		const float CY = CPowerY * Slot;
		In.Connectors = {
			Conn(A, TEXT("E"), Half, 0, 1),
			Conn(B, TEXT("W"), Half, 0, -1), Conn(B, TEXT("E"), Slot + Half, 0, 1),
			Conn(C, TEXT("W"), Slot + Half, CY, -1), Conn(C, TEXT("E"), 2 * Slot + Half, CY, 1),
			Conn(D, TEXT("W"), 2 * Slot + Half, 0, -1),
		};
		In.PowerNodes = {
			Power(C, PS_C, EFloorPowerNodeType::Source, bSourceOn, { PC_C_E }),
			Power(C, PC_C_E, EFloorPowerNodeType::Connector, false, {}, FVector(2 * Slot + Half, CY, 0), 1),
			Power(D, PC_D_W, EFloorPowerNodeType::Connector, false, { CONS }, FVector(2 * Slot + Half, 0, 0), -1),
			Power(D, CONS, EFloorPowerNodeType::Consumer, false, {}),
		};
		FFloorDoorDesc Door;
		Door.DoorId = DoorCD;
		Door.ModuleId = D;
		Door.ConnectorId = TEXT("W");
		Door.Type = EFloorDoorType::Powered;
		Door.State = DoorState;
		Door.PowerConsumerNodeId = CONS;
		In.Doors = { Door };
		return In;
	}

	/** Layout の検証データ（03 §4） */
	struct FLayoutRule
	{
		TArray<FName> Required;
		TArray<FName> ExpectedBlocked;
		TSet<FName> AllowedIsolated;
	};
	const FLayoutRule P0{ { D }, {}, { C, D } };
	const FLayoutRule P1{ { D }, { D }, {} };
	const FLayoutRule P2{ { D }, {}, { C, D } };
	const TArray<FName> AllModules = { A, B, C, D };

	FFloorReachability ClassifyFromA(const FFloorZoneSimResult& Sim, const FLayoutRule& Rule)
	{
		return FFloorZoneSimulator::Classify(Sim, A, Rule.Required, Rule.ExpectedBlocked, Rule.AllowedIsolated, AllModules);
	}
}

BEGIN_DEFINE_SPEC(FFloorZoneSimulatorSpec, "LostFloor.Puzzle.A01P01",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
END_DEFINE_SPEC(FFloorZoneSimulatorSpec)

void FFloorZoneSimulatorSpec::Define()
{
	using namespace FloorZoneSimTest;

	// 03 §5.1 / §5.2。DoorBefore = 適用前の扉の状態
	struct FRow
	{
		const TCHAR* Name; int32 CPowerY; bool bSourceOn; EFloorDoorState DoorBefore;
		bool bBC; bool bCD; bool bCDTraversal; bool bConsumer; EFloorDoorState DoorAfter;
		bool bReachC; bool bReachD; const FLayoutRule* Rule; EFloorPreviewResult Preview;
	};
	static const FRow Rows[] = {
		{ TEXT("S0"), 1, false, EFloorDoorState::Closed, false, false, false, false, EFloorDoorState::Closed, false, false, &P0, EFloorPreviewResult::DestinationUnreachable },
		{ TEXT("S1"), 0, false, EFloorDoorState::Closed, true, true, false, false, EFloorDoorState::Closed, true, false, &P1, EFloorPreviewResult::ConnectedButLocked },
		{ TEXT("S2"), 0, true, EFloorDoorState::Closed, true, true, true, true, EFloorDoorState::Open, true, true, nullptr, EFloorPreviewResult::Executable },
		{ TEXT("S3"), 2, false, EFloorDoorState::Closed, false, false, false, false, EFloorDoorState::Closed, false, false, &P2, EFloorPreviewResult::DestinationUnreachable },
		{ TEXT("S4"), 1, true, EFloorDoorState::Open, false, false, false, false, EFloorDoorState::Open, false, false, nullptr, EFloorPreviewResult::Executable },
		{ TEXT("S5"), 0, true, EFloorDoorState::Open, true, true, true, true, EFloorDoorState::Open, true, true, &P1, EFloorPreviewResult::Executable },
	};

	Describe(TEXT("ExpectedStates"), [this]()
	{
		for (const FRow& Row : Rows)
		{
			It(Row.Name, [this, &Row]()
			{
				FFloorZoneSimResult Sim;
				FFloorZoneSimulator::Simulate(InitialPuzzle(Row.CPowerY, Row.bSourceOn, Row.DoorBefore), Sim);

				// §5.1 物理接続・通行・電力
				TestTrue(TEXT("A-B physical"), Sim.Physical.IsPhysicallyConnected(A, B));
				TestTrue(TEXT("A-B traversal"), Sim.Traversal.CanTraverseDirect(A, B));
				TestEqual(TEXT("B-C physical"), Sim.Physical.IsPhysicallyConnected(B, C), Row.bBC);
				TestEqual(TEXT("B-C traversal"), Sim.Traversal.CanTraverseDirect(B, C), Row.bBC);
				TestEqual(TEXT("C-D physical"), Sim.Physical.IsPhysicallyConnected(C, D), Row.bCD);
				TestEqual(TEXT("C-D traversal"), Sim.Traversal.CanTraverseDirect(C, D), Row.bCDTraversal);
				TestEqual(TEXT("PC_C_E-PC_D_W"), Sim.Power.AreConnectorsCurrentlyLinked(PC_C_E, PC_D_W), Row.bCD);
				TestEqual(TEXT("CONS_DOOR_CD powered"), Sim.Power.IsPowered(CONS), Row.bConsumer);
				TestEqual(TEXT("DOOR_CD state"), (int32)Sim.DoorStates[DoorCD], (int32)Row.DoorAfter);

				// §5.2 到達性とプレビュー分類
				TestEqual(TEXT("reach C"), Sim.Traversal.IsReachable(A, C), Row.bReachC);
				TestEqual(TEXT("reach D"), Sim.Traversal.IsReachable(A, D), Row.bReachD);
				if (Row.Rule)
				{
					const FFloorReachability Reach = ClassifyFromA(Sim, *Row.Rule);
					TestEqual(TEXT("preview"), (int32)Reach.Result, (int32)Row.Preview);
					TestEqual(TEXT("no unexpected isolation"), Reach.UnexpectedIsolatedModules.Num(), 0);
				}
			});
		}
	});

	// LF-CON-012
	Describe(TEXT("Isolation"), [this]()
	{
		It(TEXT("WarnsWhenIsolationIsNotAllowed"), [this]()
		{
			FFloorZoneSimResult Sim;
			FFloorZoneSimulator::Simulate(InitialPuzzle(1, false, EFloorDoorState::Closed), Sim);
			const FFloorReachability Reach = ClassifyFromA(Sim, P1); // P1 の規則には孤立許可が無い
			TestEqual(TEXT("isolated"), Reach.UnexpectedIsolatedModules.Num(), 2);
			TestEqual(TEXT("unreachable"), Reach.UnreachableDestinations.Num(), 1);
		});

		It(TEXT("LockedOnlyWhenPhysicallyConnectedAndExpected"), [this]()
		{
			FFloorZoneSimResult Sim;
			FFloorZoneSimulator::Simulate(InitialPuzzle(0, false, EFloorDoorState::Closed), Sim);
			const FLayoutRule NoExpectation{ { D }, {}, {} };
			TestEqual(TEXT("not expected -> unreachable"), (int32)ClassifyFromA(Sim, NoExpectation).Result, (int32)EFloorPreviewResult::DestinationUnreachable);
			TestEqual(TEXT("locked list"), ClassifyFromA(Sim, P1).LockedDestinations.Num(), 1);
		});
	});
}

BEGIN_DEFINE_SPEC(FFloorDoorRulesSpec, "LostFloor.Facility.DoorRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
END_DEFINE_SPEC(FFloorDoorRulesSpec)

void FFloorDoorRulesSpec::Define()
{
	auto Make = [](EFloorDoorType Type, EFloorDoorState State)
	{
		FFloorDoorDesc Door;
		Door.Type = Type;
		Door.State = State;
		return Door;
	};

	// LF-DR-004 / LF-PWR-009 / Q-11 / Q-19
	It(TEXT("PoweredDoorOpensOnlyWithPowerAndConnection"), [this, Make]()
	{
		const FFloorDoorDesc Door = Make(EFloorDoorType::Powered, EFloorDoorState::Closed);
		TestEqual(TEXT("powered+connected"), (int32)FFloorDoorRules::ResolveStableState(Door, true, true), (int32)EFloorDoorState::Open);
		TestEqual(TEXT("powered only"), (int32)FFloorDoorRules::ResolveStableState(Door, true, false), (int32)EFloorDoorState::Closed);
		TestEqual(TEXT("unpowered"), (int32)FFloorDoorRules::ResolveStableState(Door, false, true), (int32)EFloorDoorState::Closed);
	});

	It(TEXT("PoweredDoorFailStates"), [this, Make]()
	{
		FFloorDoorDesc Door = Make(EFloorDoorType::Powered, EFloorDoorState::Opening);
		TestEqual(TEXT("Hold completes opening"), (int32)FFloorDoorRules::ResolveStableState(Door, false, true), (int32)EFloorDoorState::Open);
		Door.State = EFloorDoorState::Closing;
		TestEqual(TEXT("Hold completes closing"), (int32)FFloorDoorRules::ResolveStableState(Door, false, true), (int32)EFloorDoorState::Closed);
		Door.State = EFloorDoorState::Open;
		Door.FailState = EFloorDoorFailState::Close;
		TestEqual(TEXT("Close"), (int32)FFloorDoorRules::ResolveStableState(Door, false, true), (int32)EFloorDoorState::Closed);
	});

	It(TEXT("PoweredDoorPassableOnlyWhenOpen"), [this]()
	{
		TestTrue(TEXT("open"), FFloorDoorRules::IsPassable(EFloorDoorType::Powered, EFloorDoorState::Open));
		TestFalse(TEXT("closed"), FFloorDoorRules::IsPassable(EFloorDoorType::Powered, EFloorDoorState::Closed));
		TestFalse(TEXT("opening"), FFloorDoorRules::IsPassable(EFloorDoorType::Powered, EFloorDoorState::Opening));
	});

	// LF-DR-005
	It(TEXT("AccessLockedDependsOnPermission"), [this, Make]()
	{
		FFloorDoorDesc Door = Make(EFloorDoorType::AccessLocked, EFloorDoorState::Locked);
		Door.bAccessGranted = false;
		const EFloorDoorState Denied = FFloorDoorRules::ResolveStableState(Door, false, true);
		TestEqual(TEXT("denied"), (int32)Denied, (int32)EFloorDoorState::Locked);
		TestFalse(TEXT("denied passable"), FFloorDoorRules::IsPassable(Door.Type, Denied));
		Door.bAccessGranted = true;
		const EFloorDoorState Granted = FFloorDoorRules::ResolveStableState(Door, false, true);
		TestTrue(TEXT("granted passable"), FFloorDoorRules::IsPassable(Door.Type, Granted));
	});

	It(TEXT("ManualDoorIsPassableUnlessLockedOrDisabled"), [this, Make]()
	{
		TestTrue(TEXT("closed"), FFloorDoorRules::IsPassable(EFloorDoorType::Manual, EFloorDoorState::Closed));
		TestFalse(TEXT("locked"), FFloorDoorRules::IsPassable(EFloorDoorType::Manual, EFloorDoorState::Locked));
		TestEqual(TEXT("disabled stays"), (int32)FFloorDoorRules::ResolveStableState(Make(EFloorDoorType::Manual, EFloorDoorState::Disabled), true, true), (int32)EFloorDoorState::Disabled);
	});

	// LF-DR-003 / Q-09
	It(TEXT("SafetyShutterFollowsConnection"), [this, Make]()
	{
		const FFloorDoorDesc Door = Make(EFloorDoorType::SafetyShutter, EFloorDoorState::Open);
		TestEqual(TEXT("disconnected"), (int32)FFloorDoorRules::ResolveStableState(Door, true, false), (int32)EFloorDoorState::Closed);
		TestEqual(TEXT("connected"), (int32)FFloorDoorRules::ResolveStableState(Door, false, true), (int32)EFloorDoorState::Open);
	});
}
