// LOST FLOOR - 構造変更トランザクションとActor追従の機能テスト（T09 / Issue #8, T10 / Issue #9）
// 仕様: LF-LAY-008/009, LF-MOD-009/010/016, LF-MOV-008/009/014, LF-DR-003, LF-TST-006/012/022/027
// 正解: 03_初期パズル詳細設計 §5.3 / §6、技術設計書 §3

#include "Misc/AutomationTest.h"
#include "Fixtures/FloorTestZone.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorConnectorComponent.h"
#include "Facility/FloorDoor.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"

namespace FloorTransactionTest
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

	AStaticMeshActor* SpawnCube(UWorld* World, const FVector& Location)
	{
		AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(Location, FRotator::ZeroRotator);
		Actor->SetMobility(EComponentMobility::Movable);
		Actor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Actor->SetActorScale3D(FVector(0.3f));
		return Actor;
	}
}

BEGIN_DEFINE_SPEC(FFloorTransactionSpec, "LostFloor.Structure.Transaction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	TUniquePtr<FFloorTestWorld> TestWorld;
	FFloorA01P01Zone Zone;

	bool WaitIdle()
	{
		return TestWorld->TickUntil([this]() { return !Zone.Manager->IsStructureChanging(); }, 15.f);
	}
END_DEFINE_SPEC(FFloorTransactionSpec)

void FFloorTransactionSpec::Define()
{
	using namespace FloorTransactionTest;

	BeforeEach([this]()
	{
		TestWorld = MakeUnique<FFloorTestWorld>();
		Zone = FFloorA01P01Zone::Spawn(TestWorld->Get());
	});

	AfterEach([this]()
	{
		TestWorld.Reset();
	});

	// S0 では対象シャッターが全て閉じている（03 §5.3）ので待たずに移動を始める
	It(TEXT("StartsImmediatelyWhenShuttersAlreadyClosed"), [this]()
	{
		TestTrue(TEXT("started"), Zone.Manager->RequestApplyLayout(Zone.P1).IsExecutable());
		TestEqual(TEXT("step"), (int32)Zone.Manager->GetChangeStep(), (int32)EFloorChangeStep::Moving);
		WaitIdle();
	});

	// LF-DR-003 / LF-TST-027: シャッター閉鎖完了前に移動しない（S1 から P0 へ戻す）
	It(TEXT("ClosesShuttersBeforeMoving"), [this]()
	{
		Zone.Manager->RequestApplyLayout(Zone.P1);
		WaitIdle();
		TestWorld->Tick(1.f);
		TestTrue(TEXT("S1 B.E open"), FindConnector(Zone.B, TEXT("E"))->IsShutterOpen());

		const FVector Start = Zone.C->GetActorLocation();
		TestTrue(TEXT("started"), Zone.Manager->RequestApplyLayout(Zone.P0).IsExecutable());
		TestTrue(TEXT("changing"), Zone.Manager->IsStructureChanging());
		TestEqual(TEXT("step"), (int32)Zone.Manager->GetChangeStep(), (int32)EFloorChangeStep::ClosingShutters);

		TestWorld->Tick(0.2f);
		TestEqual(TEXT("C not moved while shutters close"), Zone.C->GetActorLocation(), Start);
		TestFalse(TEXT("B.E closing"), FindConnector(Zone.B, TEXT("E"))->IsShutterOpen() || FindConnector(Zone.B, TEXT("E"))->IsShutterClosed());
		TestTrue(TEXT("A.E stays open (not affected)"), FindConnector(Zone.A, TEXT("E"))->IsShutterOpen());

		TestTrue(TEXT("moving after shutters closed"), TestWorld->TickUntil([this]() { return Zone.Manager->GetChangeStep() == EFloorChangeStep::Moving; }, 2.f));
		TestTrue(TEXT("B.E closed"), FindConnector(Zone.B, TEXT("E"))->IsShutterClosed());
		TestEqual(TEXT("C state"), (int32)Zone.C->GetModuleState(), (int32)EFloorModuleState::Moving);
	});

	// LF-MOD-009 / 決定書 §5: 1スロット2秒で補間し、到着時に厳密にスナップ
	It(TEXT("InterpolatesAndSnapsToTarget"), [this]()
	{
		Zone.Manager->RequestApplyLayout(Zone.P1);
		TestWorld->TickUntil([this]() { return Zone.Manager->GetChangeStep() == EFloorChangeStep::Moving; }, 2.f);
		TestWorld->Tick(1.f);
		const float MidY = Zone.C->GetActorLocation().Y;
		TestTrue(*FString::Printf(TEXT("midway Y=%.1f"), MidY), MidY > 50.f && MidY < 350.f);
		TestTrue(TEXT("still changing"), Zone.Manager->IsStructureChanging());

		TestTrue(TEXT("finished"), WaitIdle());
		TestEqual(TEXT("C snapped"), Zone.C->GetActorLocation(), FVector(800.f, 0.f, 0.f));
		TestEqual(TEXT("C state"), (int32)Zone.C->GetModuleState(), (int32)EFloorModuleState::Normal);
		TestEqual(TEXT("layout id"), Zone.Manager->GetCurrentLayoutId(), FName(TEXT("A01P01_P1_ROUTE_OPEN")));
		TestTrue(TEXT("B-C connected"), Zone.Manager->IsModulePhysicallyConnected(FFloorA01P01Zone::IdB, FFloorA01P01Zone::IdC));
		TestWorld->Tick(1.f);
		TestTrue(TEXT("B.E reopened"), FindConnector(Zone.B, TEXT("E"))->IsShutterOpen());
		TestTrue(TEXT("D.W reopened"), FindConnector(Zone.D, TEXT("W"))->IsShutterOpen());
	});

	// LF-LAY-009: 連打しても1回だけ
	It(TEXT("RejectsRequestsWhileChanging"), [this]()
	{
		TestTrue(TEXT("first"), Zone.Manager->RequestApplyLayout(Zone.P1).IsExecutable());
		const FFloorValidationResult Second = Zone.Manager->RequestApplyLayout(Zone.P1);
		const FFloorValidationResult Other = Zone.Manager->RequestApplyLayout(Zone.P2);
		TestTrue(TEXT("same layout AlreadyMoving"), Second.Reasons.Contains(EFloorRejectReason::AlreadyMoving));
		TestTrue(TEXT("other layout AlreadyMoving"), Other.Reasons.Contains(EFloorRejectReason::AlreadyMoving));
		TestFalse(TEXT("power switch rejected while moving"), Zone.Manager->SetPowerNodeOn(TEXT("PS_C"), true));
		TestTrue(TEXT("finished"), WaitIdle());
		TestEqual(TEXT("C at P1 target"), Zone.C->GetActorLocation(), FVector(800.f, 0.f, 0.f));
	});

	// LF-LAY-008 / LF-TST-006: 失敗注入で全体を戻す（03 §6）
	It(TEXT("RollsBackOnInjectedFailure"), [this]()
	{
		Zone.Manager->bFailNextMove = true;
		TestTrue(TEXT("started"), Zone.Manager->RequestApplyLayout(Zone.P1).IsExecutable());
		TestTrue(TEXT("finished"), WaitIdle());
		TestEqual(TEXT("C back to (2,1,0)"), Zone.C->GetActorLocation(), FVector(800.f, 400.f, 0.f));
		TestFalse(TEXT("B-C not connected (S0)"), Zone.Manager->IsModulePhysicallyConnected(FFloorA01P01Zone::IdB, FFloorA01P01Zone::IdC));
		TestFalse(TEXT("CONS not powered"), Zone.Manager->IsPowerNodePowered(TEXT("CONS_DOOR_CD")));
		TestEqual(TEXT("layout id unchanged"), Zone.Manager->GetCurrentLayoutId(), FName(NAME_None));
		TestFalse(TEXT("injection consumed"), Zone.Manager->bFailNextMove);
		TestWorld->Tick(1.f);
		TestTrue(TEXT("B.E stays closed"), FindConnector(Zone.B, TEXT("E"))->IsShutterClosed());
		TestTrue(TEXT("A.E open"), FindConnector(Zone.A, TEXT("E"))->IsShutterOpen());

		// 次の変更は通常どおり実行できる
		TestTrue(TEXT("retry"), Zone.Manager->RequestApplyLayout(Zone.P1).IsExecutable());
		TestTrue(TEXT("retry finished"), WaitIdle());
		TestEqual(TEXT("C at P1 target"), Zone.C->GetActorLocation(), FVector(800.f, 0.f, 0.f));
	});

	// 03 §4: P1 → P2 の直接切り替えは Y=1 を通過する
	It(TEXT("SwitchesP1ToP2ThroughMiddleSlot"), [this]()
	{
		Zone.Manager->RequestApplyLayout(Zone.P1);
		WaitIdle();
		Zone.Manager->RequestApplyLayout(Zone.P2);
		TestWorld->TickUntil([this]() { return Zone.Manager->GetChangeStep() == EFloorChangeStep::Moving; }, 2.f);
		TestWorld->Tick(2.f);
		const float MidY = Zone.C->GetActorLocation().Y;
		TestTrue(*FString::Printf(TEXT("passing Y=1 (Y=%.1f)"), MidY), MidY > 300.f && MidY < 500.f);
		TestTrue(TEXT("finished"), WaitIdle());
		TestEqual(TEXT("C at (2,2,0)"), Zone.C->GetActorLocation(), FVector(800.f, 800.f, 0.f));
	});

	// LF-MOD-016 / LF-MOV-008 / LF-TST-022: Attach した Actor は相対Transformを維持
	It(TEXT("AttachedActorsFollowModule"), [this]()
	{
		AStaticMeshActor* Terminal = SpawnCube(TestWorld->Get(), Zone.C->GetActorLocation() + FVector(50.f, 60.f, 100.f));
		Terminal->AttachToActor(Zone.C, FAttachmentTransformRules::KeepWorldTransform);
		const FTransform Relative = Terminal->GetActorTransform().GetRelativeTransform(Zone.C->GetActorTransform());

		Zone.Manager->RequestApplyLayout(Zone.P1);
		TestTrue(TEXT("finished"), WaitIdle());
		const FTransform After = Terminal->GetActorTransform().GetRelativeTransform(Zone.C->GetActorTransform());
		TestTrue(TEXT("relative kept"), After.Equals(Relative, 0.01f));
		TestEqual(TEXT("world"), Terminal->GetActorLocation(), FVector(850.f, 60.f, 100.f));
		TestTrue(TEXT("door follows D (fixed)"), Zone.DoorCD->GetAttachParentActor() == Zone.D);
	});

	// LF-MOV-009: 物理小物は移動中 Physics を止めて追従し、到着後に再開
	It(TEXT("PausesPhysicsPropsDuringMove"), [this]()
	{
		AStaticMeshActor* Prop = SpawnCube(TestWorld->Get(), FVector(850.f, 420.f, 40.f));
		Prop->Tags.Add(TEXT("LF_Prop"));
		UStaticMeshComponent* Body = Prop->GetStaticMeshComponent();
		Body->SetEnableGravity(false);
		Body->SetSimulatePhysics(true);
		TestTrue(TEXT("simulating before"), Body->IsSimulatingPhysics());

		Zone.Manager->RequestApplyLayout(Zone.P1);
		TestTrue(TEXT("moving"), TestWorld->TickUntil([this]() { return Zone.Manager->GetChangeStep() == EFloorChangeStep::Moving; }, 2.f));
		TestFalse(TEXT("physics paused"), Body->IsSimulatingPhysics());
		TestTrue(TEXT("attached to C"), Prop->GetAttachParentActor() == Zone.C);

		TestTrue(TEXT("finished"), WaitIdle());
		TestTrue(TEXT("physics resumed"), Body->IsSimulatingPhysics());
		TestTrue(TEXT("detached"), Prop->GetAttachParentActor() == nullptr);
		TestTrue(*FString::Printf(TEXT("carried with C (Y=%.1f)"), Prop->GetActorLocation().Y), FMath::IsNearlyEqual(Prop->GetActorLocation().Y, 20.f, 5.f));
	});

	// 未登録の物理Actorは追従させない（LF-MOV-008）
	It(TEXT("IgnoresUnregisteredPhysicsActors"), [this]()
	{
		AStaticMeshActor* Loose = SpawnCube(TestWorld->Get(), FVector(850.f, 420.f, 40.f));
		Loose->GetStaticMeshComponent()->SetEnableGravity(false);
		Loose->GetStaticMeshComponent()->SetSimulatePhysics(true);
		Zone.Manager->RequestApplyLayout(Zone.P1);
		TestWorld->TickUntil([this]() { return Zone.Manager->GetChangeStep() == EFloorChangeStep::Moving; }, 2.f);
		TestTrue(TEXT("still simulating"), Loose->GetStaticMeshComponent()->IsSimulatingPhysics());
		TestTrue(TEXT("not attached"), Loose->GetAttachParentActor() == nullptr);
		WaitIdle();
	});
}
