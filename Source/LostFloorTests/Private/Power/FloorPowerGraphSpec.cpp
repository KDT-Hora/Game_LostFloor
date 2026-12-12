// LOST FLOOR - FFloorPowerGraph のテスト（T04 / Issue #3）
// 仕様: LF-PWR-001〜008, LF-TST-020、決定書 §2.1、03_初期パズル詳細設計 §5.1
// 座標規約: 決定書 §6（+X=東, +Y=北, 1スロット=400cm）

#include "Misc/AutomationTest.h"
#include "Power/FloorPowerGraph.h"
#include "Structure/FloorTraversalGraph.h"

namespace FloorPowerTest
{
	constexpr float Slot = 400.f;
	constexpr float Half = Slot * 0.5f;

	const FName C(TEXT("A01P01_C_POWER"));
	const FName D(TEXT("A01P01_D_CONTROL"));
	const FName PS_C(TEXT("PS_C"));
	const FName PC_C_E(TEXT("PC_C_E"));
	const FName PC_D_W(TEXT("PC_D_W"));
	const FName CONS(TEXT("CONS_DOOR_CD"));
	const FName SW(TEXT("SW_D"));

	FFloorPowerNodeDesc Node(FName Module, FName Id, EFloorPowerNodeType Type, bool bOn = false, TArray<FName> Links = {})
	{
		FFloorPowerNodeDesc Desc;
		Desc.ModuleId = Module;
		Desc.NodeId = Id;
		Desc.Type = Type;
		Desc.bOn = bOn;
		Desc.InternalLinks = MoveTemp(Links);
		return Desc;
	}

	FFloorPowerNodeDesc Connector(FName Module, FName Id, const FVector& Location, const FVector& Normal, TArray<FName> Links = {})
	{
		FFloorPowerNodeDesc Desc = Node(Module, Id, EFloorPowerNodeType::Connector, false, MoveTemp(Links));
		Desc.Location = Location;
		Desc.Normal = Normal;
		return Desc;
	}

	/**
	 * 初期パズルの電力ノード（決定書 §2.1）。
	 * PS_C—PC_C_E（C 内部）、PC_C_E—PC_D_W（物理接続時のみ）、PC_D_W—CONS_DOOR_CD（D 内部）。
	 */
	TArray<FFloorPowerNodeDesc> InitialPuzzle(int32 CPowerY, bool bSourceOn)
	{
		return {
			Node(C, PS_C, EFloorPowerNodeType::Source, bSourceOn, { PC_C_E }),
			Connector(C, PC_C_E, FVector(2 * Slot + Half, CPowerY * Slot, 0.f), FVector(1, 0, 0)),
			Connector(D, PC_D_W, FVector(3 * Slot - Half, 0.f, 0.f), FVector(-1, 0, 0), { CONS }),
			Node(D, CONS, EFloorPowerNodeType::Consumer),
		};
	}
}

BEGIN_DEFINE_SPEC(FFloorPowerGraphSpec, "LostFloor.Power.PowerGraph",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
END_DEFINE_SPEC(FFloorPowerGraphSpec)

void FFloorPowerGraphSpec::Define()
{
	using namespace FloorPowerTest;

	// LF-PWR-004: 電源・スイッチ・接続状態から給電先を一意に算出する
	Describe(TEXT("Propagation"), [this]()
	{
		It(TEXT("SourceOnPowersLinkedConsumer"), [this]()
		{
			FFloorPowerGraph Graph;
			Graph.Build(TArray<FFloorPowerNodeDesc>{ Node(C, PS_C, EFloorPowerNodeType::Source, true, { CONS }), Node(C, CONS, EFloorPowerNodeType::Consumer) });
			TestTrue(TEXT("consumer powered"), Graph.IsPowered(CONS));
			TestTrue(TEXT("source powered"), Graph.IsPowered(PS_C));
		});

		It(TEXT("SourceOffPowersNothing"), [this]()
		{
			FFloorPowerGraph Graph;
			Graph.Build(TArray<FFloorPowerNodeDesc>{ Node(C, PS_C, EFloorPowerNodeType::Source, false, { CONS }), Node(C, CONS, EFloorPowerNodeType::Consumer) });
			TestFalse(TEXT("consumer"), Graph.IsPowered(CONS));
			TestEqual(TEXT("powered count"), Graph.GetPoweredNodes().Num(), 0);
		});

		It(TEXT("LinksAreBidirectional"), [this]()
		{
			// 配線は消費設備側にだけ書いても通る
			FFloorPowerGraph Graph;
			Graph.Build(TArray<FFloorPowerNodeDesc>{ Node(C, PS_C, EFloorPowerNodeType::Source, true), Node(C, CONS, EFloorPowerNodeType::Consumer, false, { PS_C }) });
			TestTrue(TEXT("consumer powered"), Graph.IsPowered(CONS));
		});

		// LF-PWR-005
		It(TEXT("SwitchOffStopsPropagation"), [this]()
		{
			for (const bool bSwitchOn : { true, false })
			{
				FFloorPowerGraph Graph;
				Graph.Build(TArray<FFloorPowerNodeDesc>{
					Node(C, PS_C, EFloorPowerNodeType::Source, true, { SW }),
					Node(C, SW, EFloorPowerNodeType::Switch, bSwitchOn, { CONS }),
					Node(C, CONS, EFloorPowerNodeType::Consumer) });
				TestEqual(*FString::Printf(TEXT("switch %d -> consumer"), bSwitchOn), Graph.IsPowered(CONS), bSwitchOn);
			}
		});

		It(TEXT("IgnoresInternalLinkAcrossModules"), [this]()
		{
			AddExpectedError(TEXT("crosses modules"), EAutomationExpectedErrorFlags::Contains, 1);
			FFloorPowerGraph Graph;
			Graph.Build(TArray<FFloorPowerNodeDesc>{ Node(C, PS_C, EFloorPowerNodeType::Source, true, { CONS }), Node(D, CONS, EFloorPowerNodeType::Consumer) });
			TestFalse(TEXT("consumer in other module"), Graph.IsPowered(CONS));
			TestEqual(TEXT("data errors"), Graph.GetDataErrorCount(), 1);
		});

		It(TEXT("ReportsDuplicateNodeId"), [this]()
		{
			AddExpectedError(TEXT("duplicate NodeId"), EAutomationExpectedErrorFlags::Contains, 1);
			FFloorPowerGraph Graph;
			Graph.Build(TArray<FFloorPowerNodeDesc>{ Node(C, CONS, EFloorPowerNodeType::Consumer), Node(D, CONS, EFloorPowerNodeType::Consumer) });
			TestEqual(TEXT("data errors"), Graph.GetDataErrorCount(), 1);
		});
	});

	// LF-PWR-003 / LF-TST-020: 物理接続と電力伝播
	Describe(TEXT("Connectors"), [this]()
	{
		It(TEXT("PropagatesAcrossPhysicallyLinkedConnectors"), [this]()
		{
			FFloorPowerGraph Graph;
			Graph.Build(InitialPuzzle(/*CPowerY*/ 0, /*bSourceOn*/ true));
			TestTrue(TEXT("linked"), Graph.AreConnectorsCurrentlyLinked(PC_C_E, PC_D_W));
			TestTrue(TEXT("consumer powered"), Graph.IsPowered(CONS));
		});

		It(TEXT("StopsWhenPhysicallyDisconnected"), [this]()
		{
			FFloorPowerGraph Graph;
			Graph.Build(InitialPuzzle(1, true));
			TestFalse(TEXT("linked"), Graph.AreConnectorsCurrentlyLinked(PC_C_E, PC_D_W));
			TestEqual(TEXT("partner"), Graph.GetConnectorPartner(PC_C_E), FName(NAME_None));
			TestTrue(TEXT("source side still powered"), Graph.IsPowered(PC_C_E));
			TestFalse(TEXT("consumer"), Graph.IsPowered(CONS));
		});

		It(TEXT("IgnoresTraversalAndDoorState"), [this]()
		{
			// 電力グラフは扉・シャッター・Traversal の入力を持たない (LF-PWR-001)。
			// 閉じた扉越しの給電は、通路側を通行不可にしても電力が届くことで確認する。
			FFloorConnectorDesc CE;
			CE.ModuleId = C; CE.Location = FVector(2 * Slot + Half, 0, 0); CE.Normal = FVector(1, 0, 0);
			FFloorConnectorDesc DW;
			DW.ModuleId = D; DW.Location = FVector(3 * Slot - Half, 0, 0); DW.Normal = FVector(-1, 0, 0); DW.bPassable = false;
			FFloorTraversalGraph Traversal;
			Traversal.Build(TArray<FFloorConnectorDesc>{ CE, DW });
			TestFalse(TEXT("C -> D traversal (door closed)"), Traversal.CanTraverseDirect(C, D));

			FFloorPowerGraph Power;
			Power.Build(InitialPuzzle(0, true));
			TestTrue(TEXT("consumer powered through closed door"), Power.IsPowered(CONS));
		});

		It(TEXT("RequiresSameConnectorType"), [this]()
		{
			TArray<FFloorPowerNodeDesc> Nodes = InitialPuzzle(0, true);
			Nodes[2].ConnectorType = TEXT("HighVoltage");
			FFloorPowerGraph Graph;
			Graph.Build(Nodes);
			TestFalse(TEXT("consumer"), Graph.IsPowered(CONS));
		});

		It(TEXT("AppliesPositionTolerance"), [this]()
		{
			TArray<FFloorPowerNodeDesc> Nodes = InitialPuzzle(0, true);
			Nodes[2].Location.Y += 9.9f;
			FFloorPowerGraph Graph;
			Graph.Build(Nodes);
			TestTrue(TEXT("9.9cm"), Graph.IsPowered(CONS));
			Nodes[2].Location.Y += 0.2f;
			Graph.Build(Nodes);
			TestFalse(TEXT("10.1cm"), Graph.IsPowered(CONS));
		});
	});

	// 03_初期パズル詳細設計 §5.1 の電力列（S0〜S5）
	Describe(TEXT("InitialPuzzleA01P01"), [this]()
	{
		struct FRow { const TCHAR* Name; int32 CPowerY; bool bSourceOn; bool bLinked; bool bConsumer; };
		const FRow Rows[] = {
			{ TEXT("S0"), 1, false, false, false },
			{ TEXT("S1"), 0, false, true, false },
			{ TEXT("S2"), 0, true, true, true },
			{ TEXT("S3"), 2, false, false, false },
			{ TEXT("S4"), 1, true, false, false },
			{ TEXT("S5"), 0, true, true, true },
		};
		for (const FRow& Row : Rows)
		{
			It(Row.Name, [this, Row]()
			{
				FFloorPowerGraph Graph;
				Graph.Build(InitialPuzzle(Row.CPowerY, Row.bSourceOn));
				TestEqual(TEXT("PC_C_E-PC_D_W linked"), Graph.AreConnectorsCurrentlyLinked(PC_C_E, PC_D_W), Row.bLinked);
				TestEqual(TEXT("CONS_DOOR_CD powered"), Graph.IsPowered(CONS), Row.bConsumer);
				TestEqual(TEXT("data errors"), Graph.GetDataErrorCount(), 0);
			});
		}
	});
}
