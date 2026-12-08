// LOST FLOOR - FFloorTraversalGraph のテスト（T03 / Issue #2）
// 仕様: LF-CON-001〜009, LF-DR-006, LF-TST-003, LF-TST-004
// 座標規約: 決定書 §6（+X=東, +Y=北, 1スロット=400cm, 接続口はセル境界の床面）

#include "Misc/AutomationTest.h"
#include "Structure/FloorTraversalGraph.h"

namespace FloorTraversalTest
{
	constexpr float Slot = 400.f;
	constexpr float Half = Slot * 0.5f;

	FFloorConnectorDesc Make(FName Module, FName Id, const FVector& Location, const FVector& Normal, bool bPassable = true)
	{
		FFloorConnectorDesc Desc;
		Desc.ModuleId = Module;
		Desc.ConnectorId = Id;
		Desc.Location = Location;
		Desc.Normal = Normal;
		Desc.bPassable = bPassable;
		return Desc;
	}

	/** 1セルのモジュールの東/西接続口（スロット座標から） */
	FFloorConnectorDesc East(FName Module, int32 X, int32 Y, bool bPassable = true)
	{
		return Make(Module, TEXT("E"), FVector(X * Slot + Half, Y * Slot, 0.f), FVector(1, 0, 0), bPassable);
	}

	FFloorConnectorDesc West(FName Module, int32 X, int32 Y, bool bPassable = true)
	{
		return Make(Module, TEXT("W"), FVector(X * Slot - Half, Y * Slot, 0.f), FVector(-1, 0, 0), bPassable);
	}

	bool SetEquals(const TSet<FName>& Actual, const TSet<FName>& Expected)
	{
		return Actual.Num() == Expected.Num() && Actual.Includes(Expected);
	}

	const FName A(TEXT("A01P01_A_START"));
	const FName B(TEXT("A01P01_B_CORRIDOR"));
	const FName C(TEXT("A01P01_C_POWER"));
	const FName D(TEXT("A01P01_D_CONTROL"));

	/**
	 * 初期パズル A01P01 の接続口（03_初期パズル詳細設計 §2）。
	 * C の Y スロットと、D.W（電動扉 DOOR_CD）が通れるかを指定する。
	 */
	TArray<FFloorConnectorDesc> InitialPuzzle(int32 CPowerY, bool bDoorCDOpen)
	{
		return {
			East(A, 0, 0),
			West(B, 1, 0), East(B, 1, 0),
			West(C, 2, CPowerY), East(C, 2, CPowerY),
			West(D, 3, 0, bDoorCDOpen),
		};
	}
}

BEGIN_DEFINE_SPEC(FFloorTraversalGraphSpec, "LostFloor.Structure.TraversalGraph",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
END_DEFINE_SPEC(FFloorTraversalGraphSpec)

void FFloorTraversalGraphSpec::Define()
{
	using namespace FloorTraversalTest;

	// LF-CON-001〜004 / LF-TST-003
	Describe(TEXT("ConnectorCompatibility"), [this]()
	{
		const FFloorConnectorDesc Base = East(A, 0, 0);

		It(TEXT("ConnectsFacingConnectorsAtSamePosition"), [this, Base]()
		{
			TestTrue(TEXT("A.E <-> B.W"), FFloorTraversalGraph::AreConnectorsCompatible(Base, West(B, 1, 0)));
		});

		It(TEXT("AcceptsHorizontalOffsetWithinTolerance"), [this, Base]()
		{
			FFloorConnectorDesc Other = West(B, 1, 0);
			Other.Location.Y += 9.9f;
			TestTrue(TEXT("9.9cm"), FFloorTraversalGraph::AreConnectorsCompatible(Base, Other));
			Other.Location.Y += 0.2f;
			TestFalse(TEXT("10.1cm"), FFloorTraversalGraph::AreConnectorsCompatible(Base, Other));
		});

		It(TEXT("RejectsHeightDifferenceOverTolerance"), [this, Base]()
		{
			FFloorConnectorDesc Other = West(B, 1, 0);
			Other.Location.Z += 10.f;
			TestTrue(TEXT("10cm"), FFloorTraversalGraph::AreConnectorsCompatible(Base, Other));
			Other.Location.Z += 0.1f;
			TestFalse(TEXT("10.1cm"), FFloorTraversalGraph::AreConnectorsCompatible(Base, Other));
		});

		It(TEXT("RejectsNormalsNotFacingEachOther"), [this, Base]()
		{
			FFloorConnectorDesc Same = West(B, 1, 0);
			Same.Normal = FVector(1, 0, 0);
			TestFalse(TEXT("same direction"), FFloorTraversalGraph::AreConnectorsCompatible(Base, Same));

			FFloorConnectorDesc Perpendicular = West(B, 1, 0);
			Perpendicular.Normal = FVector(0, 1, 0);
			TestFalse(TEXT("perpendicular"), FFloorTraversalGraph::AreConnectorsCompatible(Base, Perpendicular));
		});

		It(TEXT("RejectsDifferentTypeOrSize"), [this, Base]()
		{
			FFloorConnectorDesc Type = West(B, 1, 0);
			Type.ConnectorType = TEXT("Cargo");
			TestFalse(TEXT("type"), FFloorTraversalGraph::AreConnectorsCompatible(Base, Type));

			FFloorConnectorDesc Size = West(B, 1, 0);
			Size.OpeningSize = FVector2D(300.f, 300.f);
			TestFalse(TEXT("size"), FFloorTraversalGraph::AreConnectorsCompatible(Base, Size));
		});

		It(TEXT("RejectsConnectorsOfSameModule"), [this, Base]()
		{
			TestFalse(TEXT("same module"), FFloorTraversalGraph::AreConnectorsCompatible(Base, West(A, 1, 0)));
		});
	});

	// LF-CON-005 / LF-TST-004: 物理接続と通行の分離
	Describe(TEXT("ConnectionVsTraversal"), [this]()
	{
		It(TEXT("ClosedDoorKeepsPhysicalConnectionButBlocksTraversal"), [this]()
		{
			const TArray<FFloorConnectorDesc> Connectors = { East(A, 0, 0), West(B, 1, 0, /*bPassable*/ false) };
			FFloorTraversalGraph Graph;
			Graph.Build(Connectors);

			TestTrue(TEXT("physically connected"), Graph.IsPhysicallyConnected(A, B));
			TestFalse(TEXT("A -> B"), Graph.CanTraverseDirect(A, B));
			TestFalse(TEXT("B -> A"), Graph.CanTraverseDirect(B, A));
			TestFalse(TEXT("reachable"), Graph.IsReachable(A, B));
		});

		It(TEXT("RecordsPartnersOnlyForConnectedConnectors"), [this]()
		{
			const TArray<FFloorConnectorDesc> Connectors = { East(A, 0, 0), West(B, 1, 0), East(B, 1, 0) };
			FFloorTraversalGraph Graph;
			Graph.Build(Connectors);

			TestEqual(TEXT("connections"), Graph.GetConnections().Num(), 1);
			TestEqual(TEXT("A.E partner"), Graph.GetConnectedPartner(0), 1);
			TestEqual(TEXT("B.E partner"), Graph.GetConnectedPartner(2), (int32)INDEX_NONE);
		});
	});

	// LF-DR-006: 一方通行
	Describe(TEXT("OneWay"), [this]()
	{
		It(TEXT("OutgoingOnlyAllowsSingleDirection"), [this]()
		{
			FFloorConnectorDesc AE = East(A, 0, 0);
			AE.Direction = EFloorTraversalDirection::OutgoingOnly;
			const TArray<FFloorConnectorDesc> Connectors = { AE, West(B, 1, 0) };
			FFloorTraversalGraph Graph;
			Graph.Build(Connectors);

			TestTrue(TEXT("physically connected"), Graph.IsPhysicallyConnected(A, B));
			TestTrue(TEXT("A -> B"), Graph.IsReachable(A, B));
			TestFalse(TEXT("B -> A"), Graph.IsReachable(B, A));
		});

		It(TEXT("IncomingOnlyOnTargetAllowsSingleDirection"), [this]()
		{
			FFloorConnectorDesc BW = West(B, 1, 0);
			BW.Direction = EFloorTraversalDirection::IncomingOnly;
			const TArray<FFloorConnectorDesc> Connectors = { East(A, 0, 0), BW };
			FFloorTraversalGraph Graph;
			Graph.Build(Connectors);

			TestTrue(TEXT("A -> B"), Graph.IsReachable(A, B));
			TestFalse(TEXT("B -> A"), Graph.IsReachable(B, A));
		});
	});

	// 03_初期パズル詳細設計 §5（グラフ層のみ。電力・分類は T04/T06）
	Describe(TEXT("InitialPuzzleA01P01"), [this]()
	{
		It(TEXT("S0_OnlyABConnected"), [this]()
		{
			FFloorTraversalGraph Graph;
			Graph.Build(InitialPuzzle(/*CPowerY*/ 1, /*bDoorCDOpen*/ false));

			TestTrue(TEXT("A-B physical"), Graph.IsPhysicallyConnected(A, B));
			TestFalse(TEXT("B-C physical"), Graph.IsPhysicallyConnected(B, C));
			TestFalse(TEXT("C-D physical"), Graph.IsPhysicallyConnected(C, D));
			TestTrue(TEXT("reachable from A == { A,B }"), SetEquals(Graph.GetReachableModules(A), { A, B }));
		});

		It(TEXT("S1_P1BeforePowerReachesCButNotD"), [this]()
		{
			FFloorTraversalGraph Graph;
			Graph.Build(InitialPuzzle(0, false));

			TestTrue(TEXT("B-C physical"), Graph.IsPhysicallyConnected(B, C));
			TestTrue(TEXT("C-D physical"), Graph.IsPhysicallyConnected(C, D));
			TestFalse(TEXT("C -> D traversal"), Graph.CanTraverseDirect(C, D));
			TestTrue(TEXT("A reaches C"), Graph.IsReachable(A, C));
			TestFalse(TEXT("A reaches D"), Graph.IsReachable(A, D));
		});

		It(TEXT("S2_PowerOnReachesD"), [this]()
		{
			FFloorTraversalGraph Graph;
			Graph.Build(InitialPuzzle(0, true));

			TestTrue(TEXT("reachable from A == { A,B,C,D }"), SetEquals(Graph.GetReachableModules(A), { A, B, C, D }));
		});

		It(TEXT("S3_P2IsolatesCAndD"), [this]()
		{
			FFloorTraversalGraph Graph;
			Graph.Build(InitialPuzzle(2, false));

			TestTrue(TEXT("reachable from A == { A,B }"), SetEquals(Graph.GetReachableModules(A), { A, B }));
			TestEqual(TEXT("connections"), Graph.GetConnections().Num(), 1);
		});
	});
}
