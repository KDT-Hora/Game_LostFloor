// LOST FLOOR - スモークテスト（テスト基盤とゲームモジュールへのリンク確認, T02 / Issue #1）
// 実行: Automation RunTests LostFloor
// テスト名は英数字のみ（'.' は階層区切りになるため使わない）。説明はコメントに書く。

#include "Misc/AutomationTest.h"
#include "Structure/FloorTypes.h"

BEGIN_DEFINE_SPEC(FFloorSmokeSpec, "LostFloor.Smoke",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
END_DEFINE_SPEC(FFloorSmokeSpec)

void FFloorSmokeSpec::Define()
{
	// 決定書 §6: +X=東, +Y=北, Yaw は 90 度ステップ
	Describe(TEXT("RotateCell"), [this]()
	{
		It(TEXT("KeepsCellAtYaw0"), [this]()
		{
			TestEqual(TEXT("(1,2,3)"), FloorGrid::RotateCell(FIntVector(1, 2, 3), 0), FIntVector(1, 2, 3));
		});

		// 東(+X)が 90 度回転で北(+Y)へ
		It(TEXT("RotatesEastToNorthAtYaw1"), [this]()
		{
			TestEqual(TEXT("East -> North"), FloorGrid::RotateCell(FIntVector(1, 0, 0), 1), FIntVector(0, 1, 0));
		});

		It(TEXT("WrapsFourStepsAndNegativeSteps"), [this]()
		{
			const FIntVector Cell(2, -1, 0);
			TestEqual(TEXT("Yaw 4"), FloorGrid::RotateCell(Cell, 4), Cell);
			TestEqual(TEXT("Yaw -1 == Yaw 3"), FloorGrid::RotateCell(Cell, -1), FloorGrid::RotateCell(Cell, 3));
		});
	});

	// 決定書 §2.3: NotExecutable 以外は実行可
	Describe(TEXT("ValidationResult"), [this]()
	{
		It(TEXT("OnlyNotExecutableBlocksExecution"), [this]()
		{
			FFloorValidationResult Result;
			Result.Result = EFloorPreviewResult::NotExecutable;
			TestFalse(TEXT("NotExecutable"), Result.IsExecutable());

			Result.Result = EFloorPreviewResult::Executable;
			TestTrue(TEXT("Executable"), Result.IsExecutable());

			Result.Result = EFloorPreviewResult::ConnectedButLocked;
			TestTrue(TEXT("ConnectedButLocked"), Result.IsExecutable());

			Result.Result = EFloorPreviewResult::DestinationUnreachable;
			TestTrue(TEXT("DestinationUnreachable"), Result.IsExecutable());
		});
	});
}
