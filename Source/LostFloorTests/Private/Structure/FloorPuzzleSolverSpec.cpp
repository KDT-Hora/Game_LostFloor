// LOST FLOOR - パズル解法の自動検証のテスト（P3-02）
// 仕様: LF-TST-018（意図した解法でクリアでき、詰み状態がない）、LF-LAY-015、LF-SAV-012
// 正解: 03_初期パズル詳細設計 §7（P1 → PS_C ON）、08_AREA01詳細設計 §5.5（P03: 起動 → P1 の 2 手）

#include "Misc/AutomationTest.h"
#include "Fixtures/FloorTestZone.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorPuzzleSolver.h"
#include "Gameplay/FloorPuzzleAudit.h"
#include "Gameplay/FloorTerminals.h"

namespace FloorPuzzleSolverTest
{
	constexpr float Half = 200.f;

	/** 方角 → (ローカル位置, 法線) */
	void Dir(TCHAR D, FVector& OutOffset, FVector& OutNormal)
	{
		switch (D)
		{
		case 'E': OutNormal = FVector(1, 0, 0); break;
		case 'W': OutNormal = FVector(-1, 0, 0); break;
		case 'N': OutNormal = FVector(0, 1, 0); break;
		default:  OutNormal = FVector(0, -1, 0); break;
		}
		OutOffset = OutNormal * Half;
	}

	/** ワールドなしで区画の入力を組み立てる（1 セルのモジュールのみ） */
	struct FModelBuilder
	{
		FFloorPuzzleModel Model;

		void Module(const TCHAR* Id, const FIntVector& Slot, const TCHAR* Connectors, bool bMovable = false, TArray<FIntVector> Allowed = {})
		{
			FFloorModulePlacementDesc& Desc = Model.Modules.AddDefaulted_GetRef();
			Desc.ModuleId = Id;
			Desc.bIsMovable = bMovable;
			Desc.CurrentSlot = Slot;
			Desc.AllowedSlots = MoveTemp(Allowed);
			for (const TCHAR* C = Connectors; *C; ++C)
			{
				FVector Offset, Normal;
				Dir(*C, Offset, Normal);
				FFloorConnectorDesc& Conn = Model.StartInput.Connectors.AddDefaulted_GetRef();
				Conn.ModuleId = Id;
				Conn.ConnectorId = FName(FString::Chr(*C));
				Conn.Location = Model.Grid.SlotToWorld(Slot) + Offset;
				Conn.Normal = Normal;
			}
		}

		FFloorConnectorDesc* FindConnector(const TCHAR* ModuleId, const TCHAR* ConnectorId)
		{
			return Model.StartInput.Connectors.FindByPredicate([&](const FFloorConnectorDesc& C) { return C.ModuleId == ModuleId && C.ConnectorId == ConnectorId; });
		}

		void Power(const TCHAR* ModuleId, const TCHAR* NodeId, EFloorPowerNodeType Type, TArray<FName> Links = {}, TCHAR BoundDir = 0)
		{
			FFloorPowerNodeDesc& Node = Model.StartInput.PowerNodes.AddDefaulted_GetRef();
			Node.ModuleId = ModuleId;
			Node.NodeId = NodeId;
			Node.Type = Type;
			Node.InternalLinks = MoveTemp(Links);
			if (BoundDir)
			{
				const FFloorModulePlacementDesc* Desc = Model.Modules.FindByPredicate([&](const FFloorModulePlacementDesc& M) { return M.ModuleId == ModuleId; });
				FVector Offset, Normal;
				Dir(BoundDir, Offset, Normal);
				Node.Location = Model.Grid.SlotToWorld(Desc->CurrentSlot) + Offset;
				Node.Normal = Normal;
			}
		}

		void PoweredDoor(const TCHAR* DoorId, const TCHAR* ModuleId, const TCHAR* ConnectorId, const TCHAR* Consumer, EFloorDoorFailState FailState)
		{
			FFloorDoorDesc& Door = Model.StartInput.Doors.AddDefaulted_GetRef();
			Door.DoorId = DoorId;
			Door.ModuleId = ModuleId;
			Door.ConnectorId = ConnectorId;
			Door.Type = EFloorDoorType::Powered;
			Door.PowerConsumerNodeId = Consumer;
			Door.FailState = FailState;
		}

		void Layout(const TCHAR* LayoutId, TArray<TPair<FName, FIntVector>> Targets)
		{
			FFloorPuzzleLayout& Layout = Model.Layouts.AddDefaulted_GetRef();
			Layout.LayoutId = LayoutId;
			for (const TPair<FName, FIntVector>& Target : Targets)
			{
				FFloorModulePlacement& Placement = Layout.Placements.AddDefaulted_GetRef();
				Placement.ModuleId = Target.Key;
				Placement.TargetSlot = Target.Value;
			}
		}
	};

	/** 08 §5 の P03（電力ロック扉の復旧）。AREA01 の格子座標 */
	FFloorPuzzleModel MakeArea01P03()
	{
		FModelBuilder B;
		const TArray<FIntVector> CdSlots = { FIntVector(7, -1, 0), FIntVector(7, 0, 0) };
		B.Module(TEXT("A01_P03_START"), FIntVector(6, -1, 0), TEXT("NE"));
		B.Module(TEXT("A01_P03_GEN"), FIntVector(6, 0, 0), TEXT("SE"));
		B.Module(TEXT("A01_P03_CONDUIT"), FIntVector(7, -1, 0), TEXT("WE"), true, CdSlots);
		B.Module(TEXT("A01_P03_BRKR"), FIntVector(8, -1, 0), TEXT("W"));
		B.Module(TEXT("A01_P03_LOCK"), FIntVector(8, 0, 0), TEXT("W"));
		B.Power(TEXT("A01_P03_GEN"), TEXT("PS_GEN"), EFloorPowerNodeType::Source, { TEXT("PC_GEN_E") });
		B.Power(TEXT("A01_P03_GEN"), TEXT("PC_GEN_E"), EFloorPowerNodeType::Connector, {}, 'E');
		B.Power(TEXT("A01_P03_CONDUIT"), TEXT("PC_CD_W"), EFloorPowerNodeType::Connector, { TEXT("PC_CD_E") }, 'W');
		B.Power(TEXT("A01_P03_CONDUIT"), TEXT("PC_CD_E"), EFloorPowerNodeType::Connector, {}, 'E');
		B.Power(TEXT("A01_P03_LOCK"), TEXT("PC_LOCK_W"), EFloorPowerNodeType::Connector, { TEXT("CONS_DOOR_LOCK") }, 'W');
		B.Power(TEXT("A01_P03_LOCK"), TEXT("CONS_DOOR_LOCK"), EFloorPowerNodeType::Consumer);
		B.PoweredDoor(TEXT("DOOR_LOCK"), TEXT("A01_P03_LOCK"), TEXT("W"), TEXT("CONS_DOOR_LOCK"), EFloorDoorFailState::Hold);
		B.Layout(TEXT("A01_P03_P0_SERVICE"), { { TEXT("A01_P03_CONDUIT"), FIntVector(7, -1, 0) } });
		B.Layout(TEXT("A01_P03_P1_FEEDER"), { { TEXT("A01_P03_CONDUIT"), FIntVector(7, 0, 0) } });
		B.Model.ZoneId = TEXT("A01_P03");
		B.Model.StructureControls.Add({ TEXT("A01_P03_START"), { TEXT("A01_P03_P0_SERVICE"), TEXT("A01_P03_P1_FEEDER") }, true });
		B.Model.PowerControls.Add({ TEXT("A01_P03_BRKR"), TEXT("PS_GEN"), false });
		B.Model.StartModule = TEXT("A01_P03_START");
		B.Model.GoalModule = TEXT("A01_P03_LOCK");
		return B.Model;
	}

	TArray<FString> StepStrings(const FFloorPuzzleSolveResult& Result)
	{
		TArray<FString> Out;
		for (const FFloorPuzzleStep& Step : Result.Solution)
		{
			Out.Add(Step.ToString());
		}
		return Out;
	}
}

BEGIN_DEFINE_SPEC(FFloorPuzzleSolverSpec, "LostFloor.Structure.PuzzleSolver",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	TUniquePtr<FFloorTestWorld> TestWorld;
	FFloorA01P01Zone Zone;
	AFloorStructureTerminal* StructTerminal = nullptr;
	AFloorPowerTerminal* PowerTerminal = nullptr;

	template <typename T>
	T* SpawnTerminal(AFloorModule* Module)
	{
		T* Terminal = TestWorld->Get()->SpawnActor<T>(Module->GetActorLocation(), FRotator::ZeroRotator);
		Terminal->ZoneId = FFloorA01P01Zone::ZoneId;
		Terminal->AttachToActor(Module, FAttachmentTransformRules::KeepWorldTransform);
		return Terminal;
	}
END_DEFINE_SPEC(FFloorPuzzleSolverSpec)

void FFloorPuzzleSolverSpec::Define()
{
	using namespace FloorPuzzleSolverTest;

	// 初期パズル A01P01（ワールドの区画から入力を組み立てる）
	Describe(TEXT("A01P01"), [this]()
	{
		BeforeEach([this]()
		{
			TestWorld = MakeUnique<FFloorTestWorld>();
			Zone = FFloorA01P01Zone::Spawn(TestWorld->Get());
			StructTerminal = SpawnTerminal<AFloorStructureTerminal>(Zone.A);
			PowerTerminal = SpawnTerminal<AFloorPowerTerminal>(Zone.C);
			PowerTerminal->NodeId = TEXT("PS_C");
		});
		AfterEach([this]()
		{
			TestWorld.Reset();
		});

		// ワールドから端末・Layout・電力が集まる
		It(TEXT("BuildModelFromWorld"), [this]()
		{
			const FFloorPuzzleModel Model = FloorPuzzleAudit::BuildModel(Zone.Manager, FFloorA01P01Zone::IdA, FFloorA01P01Zone::IdD);
			TestEqual(TEXT("modules"), Model.Modules.Num(), 4);
			TestEqual(TEXT("layouts"), Model.Layouts.Num(), 3);
			TestEqual(TEXT("connectors"), Model.StartInput.Connectors.Num(), 6);
			TestEqual(TEXT("doors"), Model.StartInput.Doors.Num(), 1);
			if (TestEqual(TEXT("structure controls"), Model.StructureControls.Num(), 1))
			{
				TestEqual(TEXT("terminal module"), Model.StructureControls[0].ModuleId, FFloorA01P01Zone::IdA);
				TestEqual(TEXT("terminal layouts"), Model.StructureControls[0].LayoutIds.Num(), 3);
			}
			if (TestEqual(TEXT("power controls"), Model.PowerControls.Num(), 1))
			{
				TestEqual(TEXT("power module"), Model.PowerControls[0].ModuleId, FFloorA01P01Zone::IdC);
			}
		});

		// 最短解は P1 → PS_C ON（03 §7）。詰み状態なし（LF-TST-018）
		It(TEXT("FindsIntendedSolutionAndNoDeadEnd"), [this]()
		{
			const FFloorPuzzleSolveResult Result = FloorPuzzleAudit::Audit(Zone.Manager, FFloorA01P01Zone::IdA, FFloorA01P01Zone::IdD);
			TestTrue(TEXT("solvable"), Result.bSolvable);
			TestEqual(TEXT("solution"), FString::Join(StepStrings(Result), TEXT(" > ")), FString::Join(TArray<FString>{ TEXT("Layout:A01P01_P1_ROUTE_OPEN@A01P01_A_START"), TEXT("Power:PS_C=ON@A01P01_C_POWER") }, TEXT(" > ")));
			TestEqual(TEXT("dead ends"), Result.DeadEnds.Num(), 0);
			TestFalse(TEXT("truncated"), Result.bTruncated);
			TestTrue(TEXT("sound"), Result.IsSound());
			// 状態空間: C の位置 3 × PS_C 2 × 扉 × プレイヤー位置。小さいことだけ確かめる
			TestTrue(TEXT("state count"), Result.StateCount > 3 && Result.StateCount < 200);
		});

		// 電源端末がなければ解けない（D は電力ロックのまま）
		It(TEXT("UnsolvableWithoutPowerTerminal"), [this]()
		{
			FFloorPuzzleModel Model = FloorPuzzleAudit::BuildModel(Zone.Manager, FFloorA01P01Zone::IdA, FFloorA01P01Zone::IdD);
			Model.PowerControls.Reset();
			const FFloorPuzzleSolveResult Result = FFloorPuzzleSolver::Solve(Model);
			TestFalse(TEXT("solvable"), Result.bSolvable);
			TestEqual(TEXT("no dead ends listed when unsolvable"), Result.DeadEnds.Num(), 0);
		});

		// 故意に詰む配置: A の北に一方通行で落ちる袋小路を足すと、そこが詰みとして検出される
		It(TEXT("DetectsDeliberateDeadEnd"), [this]()
		{
			FFloorPuzzleModel Model = FloorPuzzleAudit::BuildModel(Zone.Manager, FFloorA01P01Zone::IdA, FFloorA01P01Zone::IdD);
			FFloorModulePlacementDesc& Pit = Model.Modules.AddDefaulted_GetRef();
			Pit.ModuleId = TEXT("A01P01_X_PIT");
			Pit.CurrentSlot = FIntVector(0, 1, 0);
			FFloorConnectorDesc& AN = Model.StartInput.Connectors.AddDefaulted_GetRef();
			AN.ModuleId = FFloorA01P01Zone::IdA;
			AN.ConnectorId = TEXT("N");
			AN.Location = FVector(0.f, Half, 0.f);
			AN.Normal = FVector(0, 1, 0);
			AN.Direction = EFloorTraversalDirection::OutgoingOnly;
			FFloorConnectorDesc& PS = Model.StartInput.Connectors.AddDefaulted_GetRef();
			PS.ModuleId = Pit.ModuleId;
			PS.ConnectorId = TEXT("S");
			PS.Location = FVector(0.f, Half, 0.f);
			PS.Normal = FVector(0, -1, 0);

			const FFloorPuzzleSolveResult Result = FFloorPuzzleSolver::Solve(Model);
			TestTrue(TEXT("still solvable from start"), Result.bSolvable);
			TestTrue(TEXT("dead end found"), Result.DeadEnds.Num() > 0);
			TestFalse(TEXT("not sound"), Result.IsSound());
			for (const FString& DeadEnd : Result.DeadEnds)
			{
				TestTrue(TEXT("dead end is in the pit"), DeadEnd.Contains(TEXT("Player=A01P01_X_PIT")));
			}
			TestEqual(TEXT("shortest way in"), FString::Join(Result.DeadEndPathExample, TEXT(" > ")), FString(TEXT("Walk:A01P01_X_PIT")));
		});

		// 状態数の上限で打ち切ったら健全とみなさない
		It(TEXT("TruncationIsReported"), [this]()
		{
			const FFloorPuzzleModel Model = FloorPuzzleAudit::BuildModel(Zone.Manager, FFloorA01P01Zone::IdA, FFloorA01P01Zone::IdD);
			const FFloorPuzzleSolveResult Result = FFloorPuzzleSolver::Solve(Model, 3);
			TestTrue(TEXT("truncated"), Result.bTruncated);
			TestEqual(TEXT("state count capped"), Result.StateCount, 3);
			TestFalse(TEXT("not sound"), Result.IsSound());
		});
	});

	// 08 §5 の P03 設計（ワールドなし）: 起動 → P1 の 2 手、詰みなし（08 §5.5）
	Describe(TEXT("Area01P03Design"), [this]()
	{
		It(TEXT("GeneratorFirstThenFeeder"), [this]()
		{
			const FFloorPuzzleSolveResult Result = FFloorPuzzleSolver::Solve(MakeArea01P03());
			AddInfo(Result.Summary());
			TestTrue(TEXT("solvable"), Result.bSolvable);
			TestEqual(TEXT("solution"), FString::Join(StepStrings(Result), TEXT(" > ")), FString::Join(TArray<FString>{ TEXT("Power:PS_GEN=ON@A01_P03_BRKR"), TEXT("Layout:A01_P03_P1_FEEDER@A01_P03_START") }, TEXT(" > ")));
			TestEqual(TEXT("dead ends"), Result.DeadEnds.Num(), 0);
			TestTrue(TEXT("sound"), Result.IsSound());
		});

		// 発電機の起動盤がなければ解けない（P1 は電力ロックのまま）
		It(TEXT("UnsolvableWithoutBreaker"), [this]()
		{
			FFloorPuzzleModel Model = MakeArea01P03();
			Model.PowerControls.Reset();
			TestFalse(TEXT("solvable"), FFloorPuzzleSolver::Solve(Model).bSolvable);
		});

		// 初期化がなくても P0 を選べれば詰まない。P0 も選べない端末だと「起動前に P1」で配電室へ戻れず詰む（検出できること）
		It(TEXT("DeadEndWithoutWayBack"), [this]()
		{
			FFloorPuzzleModel Model = MakeArea01P03();
			Model.StructureControls[0].bAllowReset = false;
			const FFloorPuzzleSolveResult Result = FFloorPuzzleSolver::Solve(Model);
			TestTrue(TEXT("solvable"), Result.bSolvable);
			TestEqual(TEXT("dead ends without reset"), Result.DeadEnds.Num(), 0);

			Model.StructureControls[0].LayoutIds = { TEXT("A01_P03_P1_FEEDER") };
			const FFloorPuzzleSolveResult Trap = FFloorPuzzleSolver::Solve(Model);
			TestTrue(TEXT("still solvable if done in order"), Trap.bSolvable);
			TestTrue(TEXT("dead end found"), Trap.DeadEnds.Num() > 0);
			TestEqual(TEXT("way into the dead end"), FString::Join(Trap.DeadEndPathExample, TEXT(" > ")), FString(TEXT("Layout:A01_P03_P1_FEEDER@A01_P03_START")));
		});
	});
}
