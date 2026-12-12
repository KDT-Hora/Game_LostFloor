// LOST FLOOR - 接続口の状態・探索状態・スキャンのテスト（P2-03）
// 仕様: LF-SCN-001〜004, LF-UI-003、05_仕様確認事項 Q-22

#include "Misc/AutomationTest.h"
#include "Fixtures/FloorTestZone.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorLayoutData.h"
#include "Gameplay/FloorExplorationSubsystem.h"
#include "Gameplay/FloorScannerComponent.h"
#include "Gameplay/FloorPlayerMovementComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"

namespace
{
	const FFloorConnectorStatus* FindStatus(const TArray<FFloorConnectorStatus>& All, FName Module, FName Connector)
	{
		return All.FindByPredicate([&](const FFloorConnectorStatus& S) { return S.ModuleId == Module && S.ConnectorId == Connector; });
	}
}

BEGIN_DEFINE_SPEC(FFloorScannerSpec, "LostFloor.Gameplay.Scanner",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	TUniquePtr<FFloorTestWorld> TestWorld;
	FFloorA01P01Zone Zone;
	APlayerController* PC = nullptr;
	ACharacter* Character = nullptr;
	UFloorScannerComponent* Scanner = nullptr;
	UFloorPlayerMovementComponent* Movement = nullptr;

	UFloorExplorationSubsystem* Exploration() { return TestWorld->Get()->GetSubsystem<UFloorExplorationSubsystem>(); }

	void ApplyAndWait(UFloorLayoutData* Layout)
	{
		Zone.Manager->RequestApplyLayout(Layout);
		TestWorld->TickUntil([this]() { return !Zone.Manager->IsStructureChanging(); }, 10.f);
		TestWorld->Tick(1.f);
	}

	/** プレイヤー（判定用の足元と Pawn）を動かす */
	void MovePlayer(const FVector& Foot)
	{
		Zone.Manager->PlayerFootLocationOverride = Foot;
		Character->SetActorLocation(Foot + FVector(0.f, 0.f, 100.f));
	}
END_DEFINE_SPEC(FFloorScannerSpec)

void FFloorScannerSpec::Define()
{
	BeforeEach([this]()
	{
		TestWorld = MakeUnique<FFloorTestWorld>();
		Zone = FFloorA01P01Zone::Spawn(TestWorld->Get());
		PC = TestWorld->Get()->SpawnActor<APlayerController>();
		Character = TestWorld->Get()->SpawnActor<ACharacter>(FVector(-100.f, 0.f, 100.f), FRotator::ZeroRotator);
		PC->Possess(Character);
		Movement = NewObject<UFloorPlayerMovementComponent>(PC);
		Movement->RegisterComponent();
		Scanner = NewObject<UFloorScannerComponent>(PC);
		Scanner->RegisterComponent();
	});

	AfterEach([this]()
	{
		TestWorld.Reset();
	});

	// LF-SCN-004 / LF-UI-004/005: 物理接続と通行状態を分けて、閉じている理由を出す
	Describe(TEXT("LinkStatus"), [this]()
	{
		It(TEXT("S0HasOnlyAToBOpen"), [this]()
		{
			const TArray<FFloorConnectorStatus> All = Zone.Manager->GetConnectorStatuses();
			const FFloorConnectorStatus* AE = FindStatus(All, FFloorA01P01Zone::IdA, TEXT("E"));
			const FFloorConnectorStatus* BE = FindStatus(All, FFloorA01P01Zone::IdB, TEXT("E"));
			if (TestNotNull(TEXT("A.E"), AE) && TestNotNull(TEXT("B.E"), BE))
			{
				TestEqual(TEXT("A.E open"), AE->State, EFloorLinkState::Open);
				TestEqual(TEXT("A.E partner"), AE->PartnerModule, FFloorA01P01Zone::IdB);
				TestEqual(TEXT("B.E disconnected"), BE->State, EFloorLinkState::Disconnected);
			}
		});

		It(TEXT("S1DoorIsLockedByPower"), [this]()
		{
			ApplyAndWait(Zone.P1);
			const TArray<FFloorConnectorStatus> All = Zone.Manager->GetConnectorStatuses();
			const FFloorConnectorStatus* CE = FindStatus(All, FFloorA01P01Zone::IdC, TEXT("E"));
			const FFloorConnectorStatus* DW = FindStatus(All, FFloorA01P01Zone::IdD, TEXT("W"));
			if (TestNotNull(TEXT("C.E"), CE) && TestNotNull(TEXT("D.W"), DW))
			{
				TestEqual(TEXT("C.E no power"), CE->State, EFloorLinkState::NoPower);
				TestEqual(TEXT("D.W no power"), DW->State, EFloorLinkState::NoPower);
				TestEqual(TEXT("door"), DW->DoorId, FName(TEXT("DOOR_CD")));
				TestTrue(TEXT("physical"), DW->IsPhysical());
				TestFalse(TEXT("not traversable"), DW->IsTraversable());
			}
			Zone.Manager->SetPowerNodeOn(TEXT("PS_C"), true);
			TestWorld->Tick(1.5f);
			const FFloorConnectorStatus* Opened = FindStatus(Zone.Manager->GetConnectorStatuses(), FFloorA01P01Zone::IdD, TEXT("W"));
			TestEqual(TEXT("open after power"), Opened ? Opened->State : EFloorLinkState::Disconnected, EFloorLinkState::Open);
		});
	});

	Describe(TEXT("Exploration"), [this]()
	{
		It(TEXT("EnteredAndScannedAreSeparate"), [this]()
		{
			UFloorExplorationSubsystem* Sub = Exploration();
			TestFalse(TEXT("undiscovered"), Sub->GetDiscovery(TEXT("X")).IsDiscovered());
			TestTrue(TEXT("scan changes"), Sub->MarkScanned(TEXT("X")));
			TestFalse(TEXT("scan twice"), Sub->MarkScanned(TEXT("X")));
			TestTrue(TEXT("scanned"), Sub->GetDiscovery(TEXT("X")).bScanned);
			TestFalse(TEXT("not entered"), Sub->GetDiscovery(TEXT("X")).bEntered);
			TestTrue(TEXT("enter changes"), Sub->MarkEntered(TEXT("X")));
			TestTrue(TEXT("both"), Sub->GetDiscovery(TEXT("X")).bEntered && Sub->GetDiscovery(TEXT("X")).bScanned);
		});

		// LF-UI-003: 進入した時点で発見済み、見ただけでは発見済みにしない
		It(TEXT("EnteringMarksOnlyCurrentModule"), [this]()
		{
			TestWorld->Tick(0.1f);
			TestTrue(TEXT("A entered"), Exploration()->GetDiscovery(FFloorA01P01Zone::IdA).bEntered);
			TestFalse(TEXT("B not entered"), Exploration()->GetDiscovery(FFloorA01P01Zone::IdB).IsDiscovered());
			MovePlayer(FVector(400.f, 0.f, 0.f));
			TestWorld->Tick(0.1f);
			TestTrue(TEXT("B entered"), Exploration()->GetDiscovery(FFloorA01P01Zone::IdB).bEntered);
			TestFalse(TEXT("B not scanned"), Exploration()->GetDiscovery(FFloorA01P01Zone::IdB).bScanned);
		});

		It(TEXT("PuzzleResetKeepsDiscovery"), [this]()
		{
			TestWorld->Tick(0.1f);
			Scanner->CompleteScanNow();
			Zone.Manager->ResetPuzzle();
			TestTrue(TEXT("still scanned"), Exploration()->GetDiscovery(FFloorA01P01Zone::IdB).bScanned);
		});
	});

	// LF-SCN-001/002, Q-22: 今いるモジュールと物理接続した範囲内のモジュールだけ
	Describe(TEXT("Scan"), [this]()
	{
		It(TEXT("ScansCurrentAndConnectedModules"), [this]()
		{
			TArray<FName> Targets = Scanner->FindScanTargets();
			Targets.Sort(FNameLexicalLess());
			TestEqual(TEXT("A and B at S0"), Targets, TArray<FName>({ FFloorA01P01Zone::IdA, FFloorA01P01Zone::IdB }));
			const TArray<FName> Scanned = Scanner->CompleteScanNow();
			TestEqual(TEXT("scanned count"), Scanned.Num(), 2);
			TestTrue(TEXT("B scanned"), Exploration()->GetDiscovery(FFloorA01P01Zone::IdB).bScanned);
			TestFalse(TEXT("C not scanned"), Exploration()->GetDiscovery(FFloorA01P01Zone::IdC).bScanned);
		});

		It(TEXT("ReachesFurtherAfterStructureChange"), [this]()
		{
			ApplyAndWait(Zone.P1);
			MovePlayer(FVector(400.f, 0.f, 0.f));
			TArray<FName> Targets = Scanner->FindScanTargets();
			TestTrue(TEXT("C connected to B"), Targets.Contains(FFloorA01P01Zone::IdC));
			TestFalse(TEXT("D is not directly connected to B"), Targets.Contains(FFloorA01P01Zone::IdD));
		});

		It(TEXT("NothingOutsideModules"), [this]()
		{
			MovePlayer(FVector(-2000.f, 0.f, 0.f));
			TestEqual(TEXT("no targets"), Scanner->FindScanTargets().Num(), 0);
		});

		It(TEXT("SlowsDownWhileScanning"), [this]()
		{
			const float Walk = Movement->GetTargetSpeed();
			TestTrue(TEXT("started"), Scanner->StartScan());
			TestFalse(TEXT("cannot start twice"), Scanner->StartScan());
			TestEqual(TEXT("slowed"), Movement->GetTargetSpeed(), Walk * Scanner->ScanSpeedMultiplier);
			TestWorld->Tick(Scanner->ScanDuration + 0.2f);
			TestFalse(TEXT("finished"), Scanner->IsScanning());
			TestEqual(TEXT("speed restored"), Movement->GetTargetSpeed(), Walk);
			TestTrue(TEXT("result shown"), Scanner->IsShowingResult());
			TestFalse(TEXT("result text"), Scanner->GetResultText().IsEmpty());
		});

		It(TEXT("RefusedWhileStructureChanging"), [this]()
		{
			Zone.Manager->RequestApplyLayout(Zone.P1);
			TestTrue(TEXT("changing"), Zone.Manager->IsStructureChanging());
			TestFalse(TEXT("refused"), Scanner->StartScan());
		});

		// LF-SCN-003: ID・用途・接続口・稼働状態・移動可否
		It(TEXT("DescribesModule"), [this]()
		{
			const FFloorModuleScanInfo C = Scanner->DescribeModule(FFloorA01P01Zone::IdC);
			TestTrue(TEXT("C movable"), C.bMovable);
			TestEqual(TEXT("C power nodes"), C.PowerNodes, 2);
			TestEqual(TEXT("C unpowered"), C.PoweredNodes, 0);
			TestEqual(TEXT("C connectors"), C.Connectors.Num(), 2);
			const FFloorModuleScanInfo A = Scanner->DescribeModule(FFloorA01P01Zone::IdA);
			TestFalse(TEXT("A fixed"), A.bMovable);
			TestEqual(TEXT("A no power"), A.PowerNodes, 0);
		});
	});
}
