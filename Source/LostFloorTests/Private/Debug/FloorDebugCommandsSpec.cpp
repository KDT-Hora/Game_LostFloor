// LOST FLOOR - lf.* デバッグコマンドの機能テスト（T12 / Issue #11）
// 仕様: LF-DEV-006/007/013, LF-CON-011、技術設計書 §7

#include "Misc/AutomationTest.h"
#include "Fixtures/FloorTestZone.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorModule.h"
#include "Power/FloorPowerNodeComponent.h"
#include "Debug/FloorDebug.h"
#include "Engine/Engine.h"

#if !UE_BUILD_SHIPPING

BEGIN_DEFINE_SPEC(FFloorDebugCommandsSpec, "LostFloor.Debug.Commands",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	TUniquePtr<FFloorTestWorld> TestWorld;
	FFloorA01P01Zone Zone;

	void Exec(const TCHAR* Command)
	{
		GEngine->Exec(TestWorld->Get(), Command);
	}
END_DEFINE_SPEC(FFloorDebugCommandsSpec)

void FFloorDebugCommandsSpec::Define()
{
	BeforeEach([this]()
	{
		TestWorld = MakeUnique<FFloorTestWorld>();
		Zone = FFloorA01P01Zone::Spawn(TestWorld->Get());
	});

	AfterEach([this]()
	{
		GEngine->Exec(TestWorld->Get(), TEXT("lf.Debug.Connectors 0"));
		GEngine->Exec(TestWorld->Get(), TEXT("lf.Debug.Power 0"));
		GEngine->Exec(TestWorld->Get(), TEXT("lf.Debug.Occupancy 0"));
		TestWorld.Reset();
	});

	It(TEXT("LayoutApplyAndPreview"), [this]()
	{
		Exec(TEXT("lf.Layout.Preview A01P01_P1_ROUTE_OPEN"));
		TestFalse(TEXT("preview does not move"), Zone.Manager->IsStructureChanging());
		Exec(TEXT("lf.Layout.Apply A01P01_P1_ROUTE_OPEN"));
		TestTrue(TEXT("apply starts change"), Zone.Manager->IsStructureChanging());
		TestWorld->TickUntil([this]() { return !Zone.Manager->IsStructureChanging(); }, 15.f);
		TestEqual(TEXT("C moved"), Zone.C->GetActorLocation(), FVector(800.f, 0.f, 0.f));
	});

	It(TEXT("UnknownLayoutIsIgnored"), [this]()
	{
		Exec(TEXT("lf.Layout.Apply NO_SUCH_LAYOUT"));
		TestFalse(TEXT("nothing started"), Zone.Manager->IsStructureChanging());
	});

	It(TEXT("PowerSetAndPuzzleReset"), [this]()
	{
		Exec(TEXT("lf.Power.Set PS_C 1"));
		TestTrue(TEXT("PS_C on"), Zone.Manager->FindPowerNode(TEXT("PS_C"))->IsOn());
		Exec(TEXT("lf.Puzzle.Reset"));
		TestFalse(TEXT("PS_C off after reset"), Zone.Manager->FindPowerNode(TEXT("PS_C"))->IsOn());
	});

	It(TEXT("FailNextMoveArmsInjection"), [this]()
	{
		Exec(TEXT("lf.Debug.FailNextMove"));
		TestTrue(TEXT("armed"), Zone.Manager->bFailNextMove);
	});

	It(TEXT("DrawTogglesRunWithoutErrors"), [this]()
	{
		Exec(TEXT("lf.Debug.Connectors 1"));
		Exec(TEXT("lf.Debug.Power 1"));
		Exec(TEXT("lf.Debug.Occupancy 1"));
		TestTrue(TEXT("flags"), FloorDebug::bDrawConnectors && FloorDebug::bDrawPower && FloorDebug::bDrawOccupancy);
		TestTrue(TEXT("manager ticks for drawing"), Zone.Manager->IsActorTickEnabled());
		Zone.Manager->RequestApplyLayout(Zone.P1);
		TestWorld->Tick(1.f); // 移動中の掃引セル描画も通す
		TestWorld->TickUntil([this]() { return !Zone.Manager->IsStructureChanging(); }, 15.f);
		Exec(TEXT("lf.Debug.Connectors 0"));
		Exec(TEXT("lf.Debug.Power 0"));
		Exec(TEXT("lf.Debug.Occupancy 0"));
		TestWorld->Tick(0.1f);
		TestFalse(TEXT("manager stops ticking when idle"), Zone.Manager->IsActorTickEnabled());
	});
}

#endif
