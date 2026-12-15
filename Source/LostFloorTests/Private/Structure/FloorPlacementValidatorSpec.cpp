// LOST FLOOR - FFloorPlacementValidator のテスト（T05 / Issue #4）
// 仕様: LF-LAY-007/010/013/014, LF-MOV-004〜007, LF-ANC-004, LF-TST-002/007/008/019/026
// 座標規約: 決定書 §5 / §6（スロット座標, 軸平行の軌道, セル単位の掃引）

#include "Misc/AutomationTest.h"
#include "Structure/FloorPlacementValidator.h"

namespace FloorPlacementTest
{
	FFloorModulePlacementDesc Fixed(FName Id, const FIntVector& Slot)
	{
		FFloorModulePlacementDesc Desc;
		Desc.ModuleId = Id;
		Desc.CurrentSlot = Slot;
		return Desc;
	}

	FFloorModulePlacementDesc Movable(FName Id, const FIntVector& Slot, TArray<FIntVector> Allowed = {}, bool bAnchorPoint = false)
	{
		FFloorModulePlacementDesc Desc = Fixed(Id, Slot);
		Desc.bIsMovable = true;
		Desc.AllowedSlots = MoveTemp(Allowed);
		Desc.bHasAnchorPoint = bAnchorPoint;
		return Desc;
	}

	FFloorModulePlacement To(FName Id, const FIntVector& Slot, int32 Phase = 0, TArray<FIntVector> Waypoints = {})
	{
		FFloorModulePlacement Placement;
		Placement.ModuleId = Id;
		Placement.TargetSlot = Slot;
		Placement.MovePhase = Phase;
		Placement.WaypointSlots = MoveTemp(Waypoints);
		return Placement;
	}

	bool Has(const FFloorPlacementCheck& Check, EFloorRejectReason Reason)
	{
		return Check.Reasons.Contains(Reason);
	}

	const FName A(TEXT("A01P01_A_START"));
	const FName B(TEXT("A01P01_B_CORRIDOR"));
	const FName C(TEXT("A01P01_C_POWER"));
	const FName D(TEXT("A01P01_D_CONTROL"));
	const FName M1(TEXT("TEST_M1"));
	const FName M2(TEXT("TEST_M2"));
	const FName M3(TEXT("TEST_M3"));
	const FName W(TEXT("TEST_WALL"));

	/** 初期パズル A01P01（03_初期パズル詳細設計 §2）。C の現在 Y を指定 */
	TArray<FFloorModulePlacementDesc> InitialPuzzle(int32 CPowerY)
	{
		return {
			Fixed(A, FIntVector(0, 0, 0)),
			Movable(B, FIntVector(1, 0, 0), { FIntVector(1, 0, 0) }),
			Movable(C, FIntVector(2, CPowerY, 0), { FIntVector(2, 0, 0), FIntVector(2, 1, 0), FIntVector(2, 2, 0) }),
			Fixed(D, FIntVector(3, 0, 0)),
		};
	}
}

BEGIN_DEFINE_SPEC(FFloorPlacementValidatorSpec, "LostFloor.Structure.PlacementValidator",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
END_DEFINE_SPEC(FFloorPlacementValidatorSpec)

void FFloorPlacementValidatorSpec::Define()
{
	using namespace FloorPlacementTest;

	Describe(TEXT("Path"), [this]()
	{
		It(TEXT("ExpandsAxisAlignedSegments"), [this]()
		{
			TArray<FIntVector> Cells;
			TestTrue(TEXT("valid"), FFloorPlacementValidator::ExpandPath({ FIntVector(0, 0, 0), FIntVector(2, 0, 0), FIntVector(2, -1, 0) }, Cells));
			TestEqual(TEXT("count"), Cells.Num(), 4);
			TestEqual(TEXT("last"), Cells.Last(), FIntVector(2, -1, 0));
		});

		It(TEXT("RejectsDiagonalSegment"), [this]()
		{
			TArray<FIntVector> Cells;
			TestFalse(TEXT("diagonal"), FFloorPlacementValidator::ExpandPath({ FIntVector(0, 0, 0), FIntVector(1, 1, 0) }, Cells));
		});
	});

	// 技術設計書 §4-1 / LF-TST-002
	Describe(TEXT("LayoutData"), [this]()
	{
		It(TEXT("AcceptsInitialPuzzleP1"), [this]()
		{
			const FFloorPlacementCheck Check = FFloorPlacementValidator::Validate(InitialPuzzle(1), { To(B, FIntVector(1, 0, 0)), To(C, FIntVector(2, 0, 0)) });
			TestTrue(TEXT("valid"), Check.IsValid());
			TestEqual(TEXT("moves"), Check.Moves.Num(), 1);
			TestEqual(TEXT("C swept cells"), Check.Moves[0].SweptCells.Num(), 2);
		});

		It(TEXT("SwitchingP1ToP2SweepsThroughMiddleSlot"), [this]()
		{
			const FFloorPlacementCheck Check = FFloorPlacementValidator::Validate(InitialPuzzle(0), { To(B, FIntVector(1, 0, 0)), To(C, FIntVector(2, 2, 0)) });
			TestTrue(TEXT("valid"), Check.IsValid());
			TestEqual(TEXT("C swept cells"), Check.Moves[0].SweptCells.Num(), 3); // (2,0)(2,1)(2,2)（03 §4）
		});

		It(TEXT("RejectsSlotOutsideAllowedSlots"), [this]()
		{
			const FFloorPlacementCheck Check = FFloorPlacementValidator::Validate(InitialPuzzle(1), { To(B, FIntVector(1, 0, 0)), To(C, FIntVector(2, 3, 0)) });
			TestTrue(TEXT("InvalidData"), Has(Check, EFloorRejectReason::InvalidData));
			TestTrue(TEXT("offender C"), Check.OffendingModules.Contains(C));
		});

		It(TEXT("RejectsYawOutsideAllowedSteps"), [this]()
		{
			FFloorModulePlacement P = To(C, FIntVector(2, 0, 0));
			P.TargetYawSteps = 1;
			const FFloorPlacementCheck Check = FFloorPlacementValidator::Validate(InitialPuzzle(1), { To(B, FIntVector(1, 0, 0)), P });
			TestTrue(TEXT("InvalidData"), Has(Check, EFloorRejectReason::InvalidData));
		});

		It(TEXT("RejectsMissingMovableModule"), [this]()
		{
			const FFloorPlacementCheck Check = FFloorPlacementValidator::Validate(InitialPuzzle(1), { To(C, FIntVector(2, 0, 0)) });
			TestTrue(TEXT("InvalidData"), Has(Check, EFloorRejectReason::InvalidData));
			TestTrue(TEXT("offender B"), Check.OffendingModules.Contains(B));
		});

		It(TEXT("RejectsFixedOrUnknownOrDuplicateModule"), [this]()
		{
			for (const TArray<FFloorModulePlacement>& Placements : {
				TArray<FFloorModulePlacement>{ To(B, FIntVector(1, 0, 0)), To(C, FIntVector(2, 0, 0)), To(D, FIntVector(3, 0, 0)) },
				TArray<FFloorModulePlacement>{ To(B, FIntVector(1, 0, 0)), To(C, FIntVector(2, 0, 0)), To(TEXT("UNKNOWN"), FIntVector(9, 9, 0)) },
				TArray<FFloorModulePlacement>{ To(B, FIntVector(1, 0, 0)), To(C, FIntVector(2, 0, 0)), To(C, FIntVector(2, 2, 0)) } })
			{
				TestTrue(TEXT("InvalidData"), Has(FFloorPlacementValidator::Validate(InitialPuzzle(1), Placements), EFloorRejectReason::InvalidData));
			}
		});

		It(TEXT("RejectsDiagonalWaypoint"), [this]()
		{
			const FFloorPlacementCheck Check = FFloorPlacementValidator::Validate(
				{ Movable(M1, FIntVector(0, 0, 0)) }, { To(M1, FIntVector(2, 1, 0), 0, { FIntVector(1, 1, 0) }) });
			TestTrue(TEXT("InvalidData"), Has(Check, EFloorRejectReason::InvalidData));
		});
	});

	// LF-MOV-007
	Describe(TEXT("FinalPlacement"), [this]()
	{
		It(TEXT("RejectsOverlapWithFixedModule"), [this]()
		{
			const FFloorPlacementCheck Check = FFloorPlacementValidator::Validate(
				{ Fixed(W, FIntVector(1, 0, 0)), Movable(M1, FIntVector(1, 1, 0)) }, { To(M1, FIntVector(1, 0, 0)) });
			TestTrue(TEXT("FinalPlacementOverlap"), Has(Check, EFloorRejectReason::FinalPlacementOverlap));
			TestFalse(TEXT("not an anchor conflict (K-05)"), Has(Check, EFloorRejectReason::AnchorConflict));
		});

		It(TEXT("UsesRotatedFootprint"), [this]()
		{
			// 2セルの M1（東へ伸びる）を Yaw 1 で北向きにすると (0,1) が W と重なる
			FFloorModulePlacementDesc Long = Movable(M1, FIntVector(0, 0, 0));
			Long.FootprintCells = { FIntVector(0, 0, 0), FIntVector(1, 0, 0) };
			Long.AllowedYawSteps = { 0, 1 };
			FFloorModulePlacement P = To(M1, FIntVector(0, 0, 0));
			P.TargetYawSteps = 1;
			const FFloorPlacementCheck Check = FFloorPlacementValidator::Validate({ Long, Fixed(W, FIntVector(0, 1, 0)) }, { P });
			TestTrue(TEXT("FinalPlacementOverlap"), Has(Check, EFloorRejectReason::FinalPlacementOverlap));
		});
	});

	// LF-MOV-004 / LF-MOV-005 / LF-TST-026（Lvl_Test_Sweep と同じ構成）
	Describe(TEXT("Sweep"), [this]()
	{
		It(TEXT("RejectsPathThroughStaticModule"), [this]()
		{
			// 終点は空いているが、途中の (1,0) に壁がある
			const FFloorPlacementCheck Check = FFloorPlacementValidator::Validate(
				{ Movable(M1, FIntVector(0, 0, 0)), Fixed(W, FIntVector(1, 0, 0)) }, { To(M1, FIntVector(2, 0, 0)) });
			TestFalse(TEXT("no final overlap"), Has(Check, EFloorRejectReason::FinalPlacementOverlap));
			TestTrue(TEXT("SweptVolumeCollision"), Has(Check, EFloorRejectReason::SweptVolumeCollision));
		});

		It(TEXT("WaypointsAvoidStaticModule"), [this]()
		{
			const FFloorPlacementCheck Check = FFloorPlacementValidator::Validate(
				{ Movable(M1, FIntVector(0, 0, 0)), Fixed(W, FIntVector(1, 0, 0)) },
				{ To(M1, FIntVector(2, 0, 0), 0, { FIntVector(0, 1, 0), FIntVector(2, 1, 0) }) });
			TestTrue(TEXT("valid"), Check.IsValid());
		});

		It(TEXT("RejectsCrossingPathsInSamePhase"), [this]()
		{
			// M1: (0,0)→(2,0)、M2: (1,-1)→(1,1)。最終配置は重ならないが (1,0) で交差する
			const TArray<FFloorModulePlacementDesc> Modules = { Movable(M1, FIntVector(0, 0, 0)), Movable(M2, FIntVector(1, -1, 0)) };
			const FFloorPlacementCheck Check = FFloorPlacementValidator::Validate(Modules, { To(M1, FIntVector(2, 0, 0)), To(M2, FIntVector(1, 1, 0)) });
			TestFalse(TEXT("no final overlap"), Has(Check, EFloorRejectReason::FinalPlacementOverlap));
			TestTrue(TEXT("SweptVolumeCollision"), Has(Check, EFloorRejectReason::SweptVolumeCollision));
			TestTrue(TEXT("both offenders"), Check.OffendingModules.Contains(M1) && Check.OffendingModules.Contains(M2));
		});

		It(TEXT("SplittingPhasesResolvesCrossing"), [this]()
		{
			const TArray<FFloorModulePlacementDesc> Modules = { Movable(M1, FIntVector(0, 0, 0)), Movable(M2, FIntVector(1, -1, 0)) };
			const FFloorPlacementCheck Check = FFloorPlacementValidator::Validate(Modules, { To(M2, FIntVector(1, 1, 0), 1), To(M1, FIntVector(2, 0, 0), 0) });
			TestTrue(TEXT("valid"), Check.IsValid());
			TestEqual(TEXT("order"), Check.Moves.Num(), 2);
			TestEqual(TEXT("phase 0 first"), Check.Moves[0].ModuleId, M1);
			TestEqual(TEXT("phase 1 second"), Check.Moves[1].ModuleId, M2);
		});

		It(TEXT("RejectsMovingIntoSlotOfLaterPhaseModule"), [this]()
		{
			// M1 が先に (1,0) へ入ろうとするが、そこにいる M2 は次のフェーズまで動かない
			const TArray<FFloorModulePlacementDesc> Modules = { Movable(M1, FIntVector(0, 0, 0)), Movable(M2, FIntVector(1, 0, 0)) };
			const FFloorPlacementCheck Bad = FFloorPlacementValidator::Validate(Modules, { To(M1, FIntVector(1, 0, 0), 0), To(M2, FIntVector(1, 1, 0), 1) });
			TestTrue(TEXT("wrong order rejected"), Has(Bad, EFloorRejectReason::SweptVolumeCollision));

			const FFloorPlacementCheck Good = FFloorPlacementValidator::Validate(Modules, { To(M1, FIntVector(1, 0, 0), 1), To(M2, FIntVector(1, 1, 0), 0) });
			TestTrue(TEXT("M2 leaves first"), Good.IsValid());
		});
	});

	// LF-LAY-010 / LF-LAY-013 / LF-TST-008 / LF-TST-019（Lvl_Test_Anchor と同じ構成）
	Describe(TEXT("Anchor"), [this]()
	{
		TArray<FFloorModulePlacementDesc> Modules = {
			Movable(M1, FIntVector(0, 0, 0), {}, /*bAnchorPoint*/ true),
			Movable(M2, FIntVector(0, 1, 0)),
			Movable(M3, FIntVector(2, 0, 0)),
		};

		It(TEXT("AnchoredModuleStaysWhileOthersMove"), [this, Modules]() mutable
		{
			Modules[0].bAnchored = true;
			const FFloorPlacementCheck Check = FFloorPlacementValidator::Validate(Modules,
				{ To(M1, FIntVector(5, 5, 0)), To(M2, FIntVector(1, 1, 0)), To(M3, FIntVector(3, 0, 0)) });
			TestTrue(TEXT("valid (anchored target is only a reference)"), Check.IsValid());
			TestEqual(TEXT("M1 final"), Check.FinalPlacements[M1].Key, FIntVector(0, 0, 0));
			TestEqual(TEXT("moves"), Check.Moves.Num(), 2);
		});

		It(TEXT("RejectsTargetCollidingWithAnchoredModule"), [this, Modules]() mutable
		{
			Modules[0].bAnchored = true;
			const FFloorPlacementCheck Check = FFloorPlacementValidator::Validate(Modules,
				{ To(M1, FIntVector(5, 5, 0)), To(M2, FIntVector(0, 0, 0)), To(M3, FIntVector(3, 0, 0)) });
			TestTrue(TEXT("FinalPlacementOverlap"), Has(Check, EFloorRejectReason::FinalPlacementOverlap));
			// K-05: 原因が固定であることも返す（端末で「固定中のモジュールと競合」と出す）
			TestTrue(TEXT("AnchorConflict"), Has(Check, EFloorRejectReason::AnchorConflict));
		});

		It(TEXT("RejectsPathThroughAnchoredModule"), [this, Modules]() mutable
		{
			Modules[0].bAnchored = true;
			const FFloorPlacementCheck Check = FFloorPlacementValidator::Validate(Modules,
				{ To(M1, FIntVector(0, 0, 0)), To(M2, FIntVector(0, 1, 0)), To(M3, FIntVector(-1, 0, 0)) });
			TestTrue(TEXT("SweptVolumeCollision"), Has(Check, EFloorRejectReason::SweptVolumeCollision));
			TestFalse(TEXT("not caused by the anchor (M1 stays in the layout too)"), Has(Check, EFloorRejectReason::AnchorConflict));
		});

		// K-05: 固定のせいで残ったモジュールを掃引が通る
		It(TEXT("PathThroughHeldModuleIsAnchorConflict"), [this, Modules]() mutable
		{
			Modules[0].bAnchored = true;
			const FFloorPlacementCheck Check = FFloorPlacementValidator::Validate(Modules,
				{ To(M1, FIntVector(0, -1, 0)), To(M2, FIntVector(0, 1, 0)), To(M3, FIntVector(-1, 0, 0)) });
			TestTrue(TEXT("SweptVolumeCollision"), Has(Check, EFloorRejectReason::SweptVolumeCollision));
			TestTrue(TEXT("AnchorConflict"), Has(Check, EFloorRejectReason::AnchorConflict));
		});

		// LF-ANC-004 / LF-TST-007
		It(TEXT("EnforcesAnchorLimit"), [this, Modules]()
		{
			FFloorModulePlacementDesc Second = Modules[0];
			Second.ModuleId = TEXT("TEST_M4");
			TestTrue(TEXT("first anchor"), FFloorPlacementValidator::CanAnchor(Modules[0], 0, 1));
			TestFalse(TEXT("over limit 1"), FFloorPlacementValidator::CanAnchor(Second, 1, 1));
			TestTrue(TEXT("limit 2 after upgrade"), FFloorPlacementValidator::CanAnchor(Second, 1, 2));
			TestFalse(TEXT("over limit 2"), FFloorPlacementValidator::CanAnchor(Second, 2, 2));
		});

		It(TEXT("RejectsAnchorWithoutPointOrLarge"), [this, Modules]()
		{
			TestFalse(TEXT("no anchor point"), FFloorPlacementValidator::CanAnchor(Modules[1], 0, 1));
			FFloorModulePlacementDesc Large = Modules[0];
			Large.bIsLarge = true;
			TestFalse(TEXT("large"), FFloorPlacementValidator::CanAnchor(Large, 0, 1));
			TestFalse(TEXT("fixed module"), FFloorPlacementValidator::CanAnchor(Fixed(W, FIntVector::ZeroValue), 0, 1));
		});
	});
}
