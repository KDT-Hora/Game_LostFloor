// LOST FLOOR - FFloorOccupancy のテスト（T07 / Issue #6）
// 仕様: LF-MOV-001/002, LF-TST-009/021、03_初期パズル詳細設計 §3 / §6
// 境界安全領域: 接続面から両側120cm（B.E = x 480〜720, A.E = x 80〜320）

#include "Misc/AutomationTest.h"
#include "Structure/FloorOccupancy.h"

namespace FloorOccupancyTest
{
	FFloorConnectorDesc BEast()
	{
		FFloorConnectorDesc Desc;
		Desc.ModuleId = TEXT("A01P01_B_CORRIDOR");
		Desc.ConnectorId = TEXT("E");
		Desc.Location = FVector(600.f, 0.f, 0.f);
		Desc.Normal = FVector(1.f, 0.f, 0.f);
		return Desc;
	}
}

BEGIN_DEFINE_SPEC(FFloorOccupancySpec, "LostFloor.Structure.Occupancy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
END_DEFINE_SPEC(FFloorOccupancySpec)

void FFloorOccupancySpec::Define()
{
	using namespace FloorOccupancyTest;

	// LF-MOV-001 / LF-TST-021
	Describe(TEXT("BoundaryZone"), [this]()
	{
		It(TEXT("DepthBoundaryIs120cmOnBothSides"), [this]()
		{
			const FFloorConnectorDesc BE = BEast();
			TestFalse(TEXT("x=479"), FFloorOccupancy::IsInsideBoundaryZone(BE, FVector(479.f, 0, 0)));
			TestTrue(TEXT("x=480"), FFloorOccupancy::IsInsideBoundaryZone(BE, FVector(480.f, 0, 0)));
			TestTrue(TEXT("x=600 (straddling)"), FFloorOccupancy::IsInsideBoundaryZone(BE, FVector(600.f, 0, 0)));
			TestTrue(TEXT("x=720"), FFloorOccupancy::IsInsideBoundaryZone(BE, FVector(720.f, 0, 0)));
			TestFalse(TEXT("x=721"), FFloorOccupancy::IsInsideBoundaryZone(BE, FVector(721.f, 0, 0)));
		});

		It(TEXT("WidthIsHalfOpeningPlusCapsuleRadius"), [this]()
		{
			const FFloorConnectorDesc BE = BEast();
			TestTrue(TEXT("y=162"), FFloorOccupancy::IsInsideBoundaryZone(BE, FVector(600.f, 162.f, 0)));
			TestFalse(TEXT("y=-163"), FFloorOccupancy::IsInsideBoundaryZone(BE, FVector(600.f, -163.f, 0)));
		});

		It(TEXT("FollowsRotatedNormal"), [this]()
		{
			FFloorConnectorDesc North = BEast();
			North.Location = FVector(0.f, 200.f, 0.f);
			North.Normal = FVector(0.f, 1.f, 0.f);
			TestTrue(TEXT("y=320"), FFloorOccupancy::IsInsideBoundaryZone(North, FVector(0.f, 320.f, 0)));
			TestFalse(TEXT("y=321"), FFloorOccupancy::IsInsideBoundaryZone(North, FVector(0.f, 321.f, 0)));
			TestFalse(TEXT("x=163"), FFloorOccupancy::IsInsideBoundaryZone(North, FVector(163.f, 200.f, 0)));
		});

		It(TEXT("PlayerStartIsOutsideAEastZone"), [this]()
		{
			FFloorConnectorDesc AE = BEast();
			AE.Location = FVector(200.f, 0.f, 0.f);
			TestFalse(TEXT("PLAYER_START (-100,0,0)"), FFloorOccupancy::IsInsideBoundaryZone(AE, FVector(-100.f, 0, 0)));
			TestTrue(TEXT("x=80"), FFloorOccupancy::IsInsideBoundaryZone(AE, FVector(80.f, 0, 0)));
		});

		It(TEXT("IgnoresOtherFloor"), [this]()
		{
			TestFalse(TEXT("one floor up"), FFloorOccupancy::IsInsideBoundaryZone(BEast(), FVector(600.f, 0.f, 450.f)));
		});
	});

	// LF-MOV-002 / LF-TST-009
	Describe(TEXT("ModuleCells"), [this]()
	{
		It(TEXT("DetectsPlayerInsideModule"), [this]()
		{
			const FFloorGridSpec Grid;
			const TArray<FIntVector> C = { FIntVector(2, 1, 0) };
			TestTrue(TEXT("center of C"), FFloorOccupancy::IsInsideCells(C, FVector(800.f, 400.f, 0.f), Grid));
			TestTrue(TEXT("edge of C"), FFloorOccupancy::IsInsideCells(C, FVector(1000.f, 400.f, 0.f), Grid));
			TestFalse(TEXT("in B"), FFloorOccupancy::IsInsideCells(C, FVector(400.f, 0.f, 0.f), Grid));
			TestFalse(TEXT("C slot one floor up"), FFloorOccupancy::IsInsideCells(C, FVector(800.f, 400.f, 450.f), Grid));
		});

		It(TEXT("UsesGridOrigin"), [this]()
		{
			FFloorGridSpec Grid;
			Grid.Origin = FVector(10000.f, 0.f, 0.f);
			TestTrue(TEXT("offset grid"), FFloorOccupancy::IsInsideCells(TArray<FIntVector>{ FIntVector(0, 0, 0) }, FVector(10100.f, 0.f, 50.f), Grid));
		});
	});
}
