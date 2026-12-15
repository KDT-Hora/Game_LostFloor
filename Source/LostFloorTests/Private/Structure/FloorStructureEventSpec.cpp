// LOST FLOOR - 自動構造変更（基本）のテスト（P3-05）
// 仕様: LF-AUT-001（トリガー）、002（予兆なしで実行しない）、003 / 013（占有・境界で延期）、004（理由・離れたら 1 回だけ実行）、
//       005（孤立する区画にいる間は保留）、009（発生履歴・ロード後に再発しない）、011（固定競合は Pending）、
//       LF-TST-010 / 011 / 025、05 Q-31（完了したイベントは区画の開始状態と記録中のチェックポイントに含める）
// 区画は初期パズル A01P01。イベントの Layout は P1（C を (2,0,0) へ）。座標は 03 §2（A=(0,0) B=(1,0) C=(2,1) D=(3,0)）。

#include "Misc/AutomationTest.h"
#include "Fixtures/FloorTestZone.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorStructureEvent.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorLayoutData.h"
#include "Power/FloorPowerNodeComponent.h"
#include "Gameplay/FloorTerminals.h"
#include "Gameplay/FloorRespawnComponent.h"
#include "Save/FloorSaveSubsystem.h"
#include "Save/LostFloorSaveGame.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"

namespace FloorStructureEventTest
{
	const FName EventId(TEXT("EV_TEST_MOVE_C"));
	const FVector InA(-100.f, 0.f, 0.f);
	const FVector InB(400.f, 0.f, 0.f);
	const FVector InC(800.f, 400.f, 0.f);
	/** B の東接続口（x=600）の境界安全領域（±120cm）の内側 */
	const FVector AtBoundaryBE(550.f, 0.f, 0.f);
}

BEGIN_DEFINE_SPEC(FFloorStructureEventSpec, "LostFloor.Structure.AutoEvent",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	TUniquePtr<FFloorTestWorld> TestWorld;
	FFloorA01P01Zone Zone;
	AFloorStructureEvent* Event = nullptr;

	AFloorStructureEvent* SpawnEvent(TFunctionRef<void(AFloorStructureEvent*)> Configure)
	{
		FActorSpawnParameters Params;
		Params.bDeferConstruction = true;
		AFloorStructureEvent* E = TestWorld->Get()->SpawnActor<AFloorStructureEvent>(AFloorStructureEvent::StaticClass(), FTransform::Identity, Params);
		E->EventId = FloorStructureEventTest::EventId;
		E->ZoneId = FFloorA01P01Zone::ZoneId;
		E->Layout = Zone.P1;
		E->WarningSeconds = 1.f;
		Configure(E);
		E->FinishSpawning(FTransform::Identity);
		return E;
	}

	void PutPlayer(const FVector& Foot) { Zone.Manager->PlayerFootLocationOverride = Foot; }

	FIntVector SlotOfC()
	{
		FIntVector Slot;
		int32 Yaw = 0;
		Zone.Manager->GetCurrentPlacement(Zone.C, Slot, Yaw);
		return Slot;
	}

	bool WaitCompleted(float Seconds = 10.f)
	{
		return TestWorld->TickUntil([this]() { return Event->GetState() == EFloorEventState::Completed; }, Seconds);
	}

	UFloorSaveSubsystem* Save() const { return TestWorld->Get()->GetSubsystem<UFloorSaveSubsystem>(); }
END_DEFINE_SPEC(FFloorStructureEventSpec)

void FFloorStructureEventSpec::Define()
{
	using namespace FloorStructureEventTest;

	BeforeEach([this]()
	{
		TestWorld = MakeUnique<FFloorTestWorld>();
		Zone = FFloorA01P01Zone::Spawn(TestWorld->Get());
		PutPlayer(InA);
		Event = SpawnEvent([](AFloorStructureEvent*) {});
	});

	AfterEach([this]()
	{
		TestWorld.Reset();
	});

	// LF-AUT-002: 予兆の間は動かない。予兆が終わってから実行して完了する
	It(TEXT("WarningComesBeforeExecution"), [this]()
	{
		TestEqual(TEXT("idle"), Event->GetState(), EFloorEventState::Idle);
		TestTrue(TEXT("trigger"), Event->Trigger());
		TestEqual(TEXT("warning"), Event->GetState(), EFloorEventState::Warning);
		TestTrue(TEXT("hud shows warning"), AFloorStructureEvent::FindDisplayed(TestWorld->Get()) == Event);
		TestWorld->Tick(0.8f);
		TestEqual(TEXT("still warning"), Event->GetState(), EFloorEventState::Warning);
		TestFalse(TEXT("not moving during warning"), Zone.Manager->IsStructureChanging());
		TestEqual(TEXT("C not moved during warning"), SlotOfC(), FIntVector(2, 1, 0));
		TestTrue(TEXT("completed"), WaitCompleted());
		TestEqual(TEXT("C moved"), SlotOfC(), FIntVector(2, 0, 0));
		TestNull(TEXT("hud cleared"), AFloorStructureEvent::FindDisplayed(TestWorld->Get()));
	});

	// LF-TST-010 / 011: 移動するモジュールの中にいる間は延期し、離れたら 1 回だけ実行する
	It(TEXT("DeferredWhilePlayerOnMovingModuleThenRunsOnce"), [this]()
	{
		PutPlayer(InC);
		Event->Trigger();
		TestWorld->Tick(1.2f);
		TestEqual(TEXT("deferred"), Event->GetState(), EFloorEventState::Deferred);
		TestEqual(TEXT("reason"), Event->GetBlockReason(), EFloorEventBlockReason::PlayerOnMovingModule);
		TestFalse(TEXT("reason shown"), Event->GetHudText().IsEmpty());
		TestWorld->Tick(3.f);
		TestEqual(TEXT("still deferred"), Event->GetState(), EFloorEventState::Deferred);
		TestEqual(TEXT("C not moved"), SlotOfC(), FIntVector(2, 1, 0));

		PutPlayer(InA);
		TestTrue(TEXT("completed after leaving"), WaitCompleted());
		TestEqual(TEXT("C moved"), SlotOfC(), FIntVector(2, 0, 0));
		TestFalse(TEXT("cannot trigger again"), Event->Trigger());
		TestWorld->Tick(3.f);
		TestEqual(TEXT("stays completed"), Event->GetState(), EFloorEventState::Completed);
		TestFalse(TEXT("no second run"), Zone.Manager->IsStructureChanging());
	});

	// LF-AUT-013: 接続口の境界安全領域にいる間は開始しない
	It(TEXT("DeferredWhilePlayerAtBoundary"), [this]()
	{
		PutPlayer(AtBoundaryBE);
		Event->Trigger();
		TestWorld->Tick(1.2f);
		TestEqual(TEXT("deferred"), Event->GetState(), EFloorEventState::Deferred);
		TestEqual(TEXT("reason"), Event->GetBlockReason(), EFloorEventBlockReason::PlayerAtBoundary);
		PutPlayer(InB);
		TestTrue(TEXT("completed"), WaitCompleted());
	});

	// LF-AUT-005 / 08 §9.3: 変更後に孤立する区画（UnsafeModules）にいる間は保留
	It(TEXT("DeferredWhilePlayerInUnsafeModule"), [this]()
	{
		AFloorStructureEvent* Unsafe = SpawnEvent([](AFloorStructureEvent* E)
		{
			E->EventId = TEXT("EV_TEST_UNSAFE");
			E->UnsafeModules = { FFloorA01P01Zone::IdB };
		});
		PutPlayer(InB);
		Unsafe->Trigger();
		TestWorld->Tick(1.2f);
		TestEqual(TEXT("deferred"), Unsafe->GetState(), EFloorEventState::Deferred);
		TestEqual(TEXT("reason"), Unsafe->GetBlockReason(), EFloorEventBlockReason::PlayerInUnsafeModule);
		PutPlayer(InA);
		TestTrue(TEXT("completed"), TestWorld->TickUntil([Unsafe]() { return Unsafe->GetState() == EFloorEventState::Completed; }, 10.f));
	});

	// LF-TST-025 / LF-AUT-011: 固定中のモジュールを動かすイベントは Pending。手動で解除した後にだけ実行する
	It(TEXT("PendingWhileAnchoredUntilReleased"), [this]()
	{
		Zone.C->bHasAnchorPoint = true;
		TestTrue(TEXT("anchor C"), Zone.Manager->AnchorModule(FFloorA01P01Zone::IdC));
		Event->Trigger();
		TestWorld->Tick(1.2f);
		TestEqual(TEXT("pending"), Event->GetState(), EFloorEventState::Pending);
		TestEqual(TEXT("reason"), Event->GetBlockReason(), EFloorEventBlockReason::AnchorConflict);
		TestWorld->Tick(3.f);
		TestTrue(TEXT("still anchored (no auto release)"), Zone.Manager->IsAnchored(FFloorA01P01Zone::IdC));
		TestEqual(TEXT("C not moved"), SlotOfC(), FIntVector(2, 1, 0));

		TestTrue(TEXT("release"), Zone.Manager->ReleaseAnchor(FFloorA01P01Zone::IdC));
		TestTrue(TEXT("completed after release"), WaitCompleted());
		TestEqual(TEXT("C moved"), SlotOfC(), FIntVector(2, 0, 0));
	});

	// LF-AUT-009 / Q-31: 完了は履歴に残り、区画の開始状態（パズル初期化の戻り先）に含まれる
	It(TEXT("CompletionUpdatesHistoryAndStartState"), [this]()
	{
		Event->Trigger();
		TestTrue(TEXT("completed"), WaitCompleted());
		TestTrue(TEXT("history"), Save()->IsEventCompleted(EventId));
		TestTrue(TEXT("layout id known for saves"), Zone.Manager->IsKnownLayoutId(Zone.P1->LayoutId));
		TestEqual(TEXT("start state layout"), Zone.Manager->GetInitialSnapshot().LayoutId, Zone.P1->LayoutId);

		Zone.Manager->SetPowerNodeOn(TEXT("PS_C"), true);
		TestTrue(TEXT("reset"), Zone.Manager->ResetPuzzle());
		TestEqual(TEXT("C stays where the event put it"), SlotOfC(), FIntVector(2, 0, 0));
		TestFalse(TEXT("power back to start"), Zone.Manager->FindPowerNode(TEXT("PS_C"))->IsOn());
	});

	// LF-SAV-005: 完了の履歴があるワールドではイベントは最初から完了扱いで、発生しない
	It(TEXT("HistoryPreventsSecondOccurrenceAfterLoad"), [this]()
	{
		Save()->MarkEventCompleted(TEXT("EV_TEST_DONE"));
		AFloorStructureEvent* Done = SpawnEvent([](AFloorStructureEvent* E) { E->EventId = TEXT("EV_TEST_DONE"); });
		TestEqual(TEXT("completed from history"), Done->GetState(), EFloorEventState::Completed);
		TestFalse(TEXT("cannot trigger"), Done->Trigger());
		TestEqual(TEXT("start state includes the event layout"), Zone.Manager->GetInitialSnapshot().Modules.FindRef(FFloorA01P01Zone::IdC).Slot, FIntVector(2, 0, 0));
		TestWorld->Tick(2.f);
		TestFalse(TEXT("nothing moves"), Zone.Manager->IsStructureChanging());
	});

	// LF-TST-011 / LF-SAV-005: 完了後に保存 → 新しいワールドへロードすると、イベントは完了扱いで再発しない
	It(TEXT("LoadedSaveDoesNotRefire"), [this]()
	{
		Event->Trigger();
		TestTrue(TEXT("completed"), WaitCompleted());
		ULostFloorSaveGame* Saved = Save()->CaptureSaveGame();
		Saved->AddToRoot();

		TestWorld = MakeUnique<FFloorTestWorld>();
		Zone = FFloorA01P01Zone::Spawn(TestWorld->Get());
		PutPlayer(InA);
		Event = SpawnEvent([](AFloorStructureEvent*) {});
		TestEqual(TEXT("fresh world: idle"), Event->GetState(), EFloorEventState::Idle);
		FFloorLoadReport Report;
		TestTrue(TEXT("apply"), Save()->ApplySaveGame(Saved, &Report));
		Saved->RemoveFromRoot();
		TestFalse(TEXT("event layout accepted by validation"), Report.bRecovered);
		TestEqual(TEXT("completed after load"), Event->GetState(), EFloorEventState::Completed);
		TestFalse(TEXT("cannot trigger"), Event->Trigger());
		TestEqual(TEXT("C at event position"), SlotOfC(), FIntVector(2, 0, 0));
	});

	// LF-AUT-001: 進入トリガー
	It(TEXT("EnterModuleTrigger"), [this]()
	{
		AFloorStructureEvent* Enter = SpawnEvent([](AFloorStructureEvent* E)
		{
			E->EventId = TEXT("EV_TEST_ENTER");
			E->TriggerType = EFloorEventTrigger::EnterModule;
			E->TriggerModule = FFloorA01P01Zone::IdB;
		});
		TestWorld->Tick(1.f);
		TestEqual(TEXT("idle while in A"), Enter->GetState(), EFloorEventState::Idle);
		PutPlayer(InB);
		TestWorld->Tick(0.1f);
		TestEqual(TEXT("warning after entering B"), Enter->GetState(), EFloorEventState::Warning);
	});

	// LF-AUT-001: 設備起動トリガー（起動盤）。2 回目は起動済み
	It(TEXT("DeviceTriggersOnce"), [this]()
	{
		AFloorEventDevice* Device = TestWorld->Get()->SpawnActor<AFloorEventDevice>(FVector::ZeroVector, FRotator::ZeroRotator);
		Device->ZoneId = FFloorA01P01Zone::ZoneId;
		Device->Event = Event;
		Device->Interact(nullptr);
		TestEqual(TEXT("warning"), Event->GetState(), EFloorEventState::Warning);
		TestFalse(TEXT("second press does not restart"), Event->Trigger());
		TestTrue(TEXT("completed"), WaitCompleted());
		Device->Interact(nullptr);
		TestEqual(TEXT("still completed"), Event->GetState(), EFloorEventState::Completed);
	});

	// Q-31: 記録中のチェックポイントにも含める（イベント後に落下してもイベント前に戻らない）
	It(TEXT("CheckpointSnapshotIncludesCompletedEvent"), [this]()
	{
		APlayerController* PC = TestWorld->Get()->SpawnActor<APlayerController>();
		ACharacter* Character = TestWorld->Get()->SpawnActor<ACharacter>(FVector(-100.f, 0.f, 100.f), FRotator::ZeroRotator);
		Character->SetActorLocation(FVector(-100.f, 0.f, Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
		PC->Possess(Character);
		UFloorRespawnComponent* Respawn = NewObject<UFloorRespawnComponent>(PC);
		Respawn->RegisterComponent();
		TestWorld->Tick(0.05f);
		TestTrue(TEXT("start checkpoint"), Respawn->HasCheckpoint());

		Event->Trigger();
		TestTrue(TEXT("completed"), WaitCompleted());
		TArray<FFloorZoneSnapshot> Snapshots;
		Respawn->GetCheckpointSnapshots(Snapshots);
		const FFloorZoneSnapshot* ZoneSnap = Snapshots.FindByPredicate([](const FFloorZoneSnapshot& S) { return S.ZoneId == FFloorA01P01Zone::ZoneId; });
		if (TestNotNull(TEXT("zone snapshot"), ZoneSnap))
		{
			TestEqual(TEXT("checkpoint has C at event position"), ZoneSnap->Modules.FindRef(FFloorA01P01Zone::IdC).Slot, FIntVector(2, 0, 0));
		}
	});
}
