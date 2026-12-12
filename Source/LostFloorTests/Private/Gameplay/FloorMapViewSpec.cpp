// LOST FLOOR - 構造マップの表示モデルのテスト（P2-05）
// 仕様: LF-UI-002/003/004/005/007/012/013/014, LF-SCN-001, LF-TST-024

#include "Misc/AutomationTest.h"
#include "Fixtures/FloorTestZone.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorModule.h"
#include "Gameplay/FloorMapView.h"
#include "Gameplay/FloorMapComponent.h"
#include "Gameplay/FloorInteractionComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"

namespace
{
	/** 2 階層の手組みの状態: A(0,0,0) B(1,0,0) が 1F、U(0,0,1) が 2F。A-B は電力ロック、A.N は未接続 */
	FFloorMapState MakeTwoFloorState()
	{
		FFloorMapState State;
		auto Add = [&State](const TCHAR* Id, FIntVector Slot, bool bMovable)
		{
			FFloorMapModule& M = State.Modules.AddDefaulted_GetRef();
			M.ModuleId = Id;
			M.Slot = Slot;
			M.Cells = { Slot };
			M.bMovable = bMovable;
		};
		Add(TEXT("A"), FIntVector(0, 0, 0), false);
		Add(TEXT("B"), FIntVector(1, 0, 0), true);
		Add(TEXT("U"), FIntVector(0, 0, 1), false);
		State.Modules[1].bAnchored = true;

		FFloorMapLink& Link = State.Links.AddDefaulted_GetRef();
		Link.ModuleA = TEXT("A");
		Link.ConnectorA = TEXT("E");
		Link.ModuleB = TEXT("B");
		Link.ConnectorB = TEXT("W");
		Link.State = EFloorLinkState::NoPower;
		Link.Location = FVector(200.f, 0.f, 0.f);

		FFloorConnectorStatus& End = State.OpenEnds.AddDefaulted_GetRef();
		End.ModuleId = TEXT("A");
		End.ConnectorId = TEXT("N");
		End.Location = FVector(0.f, 200.f, 0.f);
		return State;
	}
}

BEGIN_DEFINE_SPEC(FFloorMapViewSpec, "LostFloor.Gameplay.MapView",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	TMap<FName, FFloorModuleDiscovery> Known;

	FFloorMapViewScene BuildScene(const FFloorMapState& State, const FFloorMapFilter& Filter = FFloorMapFilter())
	{
		return FFloorMapPresenter::Build(State, [this](FName Id) { const FFloorModuleDiscovery* D = Known.Find(Id); return D ? *D : FFloorModuleDiscovery(); }, Filter);
	}
END_DEFINE_SPEC(FFloorMapViewSpec)

void FFloorMapViewSpec::Define()
{
	BeforeEach([this]() { Known.Reset(); });

	// LF-UI-002 / LF-UI-012: 回転・パン・ズーム・北向き
	Describe(TEXT("Projection"), [this]()
	{
		It(TEXT("NorthIsUpAndEastIsRight"), [this]()
		{
			FFloorMapCamera Camera;
			const FVector2D View(800.f, 600.f);
			const FVector2D Center = Camera.Project(FVector::ZeroVector, View);
			TestEqual(TEXT("focus at center"), Center, View * 0.5f);
			TestTrue(TEXT("north is up"), Camera.Project(FVector(0, 400, 0), View).Y < Center.Y);
			TestTrue(TEXT("east is right"), Camera.Project(FVector(400, 0, 0), View).X > Center.X);
			TestTrue(TEXT("upper floor is drawn higher"), Camera.Project(FVector(0, 0, 450), View).Y < Center.Y);
		});

		It(TEXT("RotateZoomAndResetNorth"), [this]()
		{
			FFloorMapCamera Camera;
			const FVector2D View(800.f, 600.f);
			Camera.Rotate(90.f, 0.f);
			// 右に 90 度回すと、東が画面上に来る
			TestTrue(TEXT("east is up after rotate"), Camera.Project(FVector(400, 0, 0), View).Y < View.Y * 0.5f - 1.f);
			const float Before = FVector2D::Distance(Camera.Project(FVector(400, 0, 0), View), View * 0.5f);
			Camera.ZoomBy(2.f);
			const float After = FVector2D::Distance(Camera.Project(FVector(400, 0, 0), View), View * 0.5f);
			TestEqual(TEXT("zoom doubles distance"), After, Before * 2.f, 0.01f);
			Camera.ZoomBy(1000.f);
			TestEqual(TEXT("zoom clamped"), Camera.Zoom, FFloorMapCamera::MaxZoom);
			Camera.Rotate(0.f, -500.f);
			TestEqual(TEXT("pitch clamped"), Camera.Pitch, FFloorMapCamera::MinPitch);
			Camera.ResetNorth();
			TestEqual(TEXT("yaw reset"), Camera.Yaw, 0.f);
			TestEqual(TEXT("pitch reset"), Camera.Pitch, FFloorMapCamera().Pitch);
			TestEqual(TEXT("zoom kept"), Camera.Zoom, FFloorMapCamera::MaxZoom);
		});

		It(TEXT("PanMovesContentWithDrag"), [this]()
		{
			for (const float Yaw : { 0.f, 45.f, 200.f })
			{
				FFloorMapCamera Camera;
				Camera.Yaw = Yaw;
				const FVector2D View(800.f, 600.f);
				const FVector Point(300.f, -100.f, 0.f);
				const FVector2D Before = Camera.Project(Point, View);
				Camera.PanByScreen(FVector2D(40.f, -25.f));
				const FVector2D After = Camera.Project(Point, View);
				TestTrue(*FString::Printf(TEXT("dragged point follows (yaw %.0f)"), Yaw), (After - Before).Equals(FVector2D(40.f, -25.f), 0.05f));
			}
		});

		It(TEXT("SeparationSpreadsFloors"), [this]()
		{
			FFloorMapCamera Camera;
			const FVector2D View(800.f, 600.f);
			const float Normal = Camera.Project(FVector(0, 0, 450), View).Y;
			Camera.FloorSeparation = 500.f;
			Camera.SeparationPivotFloor = 0;
			TestTrue(TEXT("upper floor further up"), Camera.Project(FVector(0, 0, 450), View).Y < Normal - 1.f);
			TestEqual(TEXT("pivot floor unchanged"), Camera.Project(FVector::ZeroVector, View), View * 0.5f);
		});
	});

	// LF-UI-003 / LF-SCN-001: 未発見は出さない。進入済みは輪郭、スキャン済みは詳細
	Describe(TEXT("Discovery"), [this]()
	{
		It(TEXT("UndiscoveredIsHidden"), [this]()
		{
			Known.Add(TEXT("A"), { true, false });
			const FFloorMapViewScene Scene = BuildScene(MakeTwoFloorState());
			TestEqual(TEXT("only A"), Scene.Modules.Num(), 1);
			TestEqual(TEXT("no links to unknown"), Scene.Links.Num(), 0);
			TestEqual(TEXT("open ends need scan"), Scene.OpenEnds.Num(), 0);
			TestEqual(TEXT("entered"), Scene.Modules[0].Knowledge, EFloorMapKnowledge::Entered);
		});

		It(TEXT("LinkStateNeedsScan"), [this]()
		{
			Known.Add(TEXT("A"), { true, false });
			Known.Add(TEXT("B"), { true, false });
			FFloorMapViewScene Scene = BuildScene(MakeTwoFloorState());
			if (TestEqual(TEXT("link"), Scene.Links.Num(), 1))
			{
				TestEqual(TEXT("physical only before scan"), Scene.Links[0].Style, EFloorMapLineStyle::PhysicalOnly);
				TestEqual(TEXT("no icon"), Scene.Links[0].Icon, EFloorMapIcon::None);
			}
			TestFalse(TEXT("anchor unknown before scan"), Scene.FindModule(TEXT("B"))->bAnchored);

			Known.Add(TEXT("B"), { true, true });
			Scene = BuildScene(MakeTwoFloorState());
			TestEqual(TEXT("power lock after scan"), Scene.Links[0].Style, EFloorMapLineStyle::Dotted);
			TestEqual(TEXT("power icon"), Scene.Links[0].Icon, EFloorMapIcon::Power);
			TestTrue(TEXT("anchor after scan"), Scene.FindModule(TEXT("B"))->bAnchored);
		});

		// LF-SCN-004: スキャン済み側からは、相手が未発見でも接続口の状態が分かる
		It(TEXT("HalfLinkFromScannedSide"), [this]()
		{
			Known.Add(TEXT("B"), { false, true });
			const FFloorMapViewScene Scene = BuildScene(MakeTwoFloorState());
			if (TestEqual(TEXT("half link"), Scene.Links.Num(), 1))
			{
				TestEqual(TEXT("known side first"), Scene.Links[0].ModuleA, FName(TEXT("B")));
				TestTrue(TEXT("other end unknown"), Scene.Links[0].bOtherEndUnknown);
				TestEqual(TEXT("state known"), Scene.Links[0].Icon, EFloorMapIcon::Power);
			}
			TestNull(TEXT("A still hidden"), Scene.FindModule(TEXT("A")));
		});

		It(TEXT("RevealAllShowsEverything"), [this]()
		{
			FFloorMapFilter Filter;
			Filter.bRevealAll = true;
			const FFloorMapViewScene Scene = BuildScene(MakeTwoFloorState(), Filter);
			TestEqual(TEXT("modules"), Scene.Modules.Num(), 3);
			TestEqual(TEXT("open ends"), Scene.OpenEnds.Num(), 1);
			TestEqual(TEXT("floors"), Scene.Floors, TArray<int32>({ 0, 1 }));
		});
	});

	// LF-UI-005 / LF-UI-014: 状態ごとに線種かアイコンが違う（色に頼らない）
	It(TEXT("EveryLinkStateIsDistinctWithoutColor"), [this]()
	{
		TSet<TPair<uint8, uint8>> Seen;
		for (const EFloorLinkState State : { EFloorLinkState::Open, EFloorLinkState::OneWay, EFloorLinkState::DoorClosed,
			EFloorLinkState::NoPower, EFloorLinkState::AccessLocked, EFloorLinkState::Disconnected })
		{
			EFloorMapLineStyle Style;
			EFloorMapIcon Icon;
			FFloorMapPresenter::StyleOf(State, Style, Icon);
			bool bAlready = false;
			Seen.Add(TPair<uint8, uint8>((uint8)Style, (uint8)Icon), &bAlready);
			TestFalse(*FString::Printf(TEXT("state %d unique"), (int32)State), bAlready);
		}
		// 物理接続のみ（スキャン前）も他と区別できる
		TestFalse(TEXT("physical-only unique"), Seen.Contains(TPair<uint8, uint8>((uint8)EFloorMapLineStyle::PhysicalOnly, (uint8)EFloorMapIcon::None)));
	});

	// LF-UI-013: 選択階層を強調し、他は半透明か非表示。全階層に戻せる
	Describe(TEXT("Floors"), [this]()
	{
		It(TEXT("FilterEmphasis"), [this]()
		{
			FFloorMapFilter Filter;
			Filter.bRevealAll = true;
			Filter.SelectedFloor = 1;
			FFloorMapViewScene Scene = BuildScene(MakeTwoFloorState(), Filter);
			TestEqual(TEXT("U normal"), Scene.FindModule(TEXT("U"))->Emphasis, EFloorMapEmphasis::Normal);
			TestEqual(TEXT("A faded"), Scene.FindModule(TEXT("A"))->Emphasis, EFloorMapEmphasis::Faded);
			TestEqual(TEXT("1F link faded"), Scene.Links[0].Emphasis, EFloorMapEmphasis::Faded);
			Filter.bHideOtherFloors = true;
			Scene = BuildScene(MakeTwoFloorState(), Filter);
			TestEqual(TEXT("A hidden"), Scene.FindModule(TEXT("A"))->Emphasis, EFloorMapEmphasis::Hidden);
			Filter.SelectedFloor = INDEX_NONE;
			Scene = BuildScene(MakeTwoFloorState(), Filter);
			TestEqual(TEXT("all floors normal"), Scene.FindModule(TEXT("A"))->Emphasis, EFloorMapEmphasis::Normal);
		});

		It(TEXT("CycleIncludesAllFloors"), [this]()
		{
			const TArray<int32> Floors = { 0, 1 };
			TestEqual(TEXT("all -> 1F"), FFloorMapPresenter::CycleFloor(Floors, INDEX_NONE, 1), 0);
			TestEqual(TEXT("1F -> 2F"), FFloorMapPresenter::CycleFloor(Floors, 0, 1), 1);
			TestEqual(TEXT("2F -> all"), FFloorMapPresenter::CycleFloor(Floors, 1, 1), (int32)INDEX_NONE);
			TestEqual(TEXT("all -> 2F (down)"), FFloorMapPresenter::CycleFloor(Floors, INDEX_NONE, -1), 1);
			TestEqual(TEXT("no floors"), FFloorMapPresenter::CycleFloor({}, INDEX_NONE, 1), (int32)INDEX_NONE);
		});
	});

	// コンポーネント: 開くと移動・視点入力が止まり、閉じると戻る。端末操作中は開かない（LF-PLY-008）
	Describe(TEXT("Component"), [this]()
	{
		It(TEXT("OpenLocksInputAndShowsDiscovered"), [this]()
		{
			FFloorTestWorld TestWorld;
			FFloorA01P01Zone Zone = FFloorA01P01Zone::Spawn(TestWorld.Get());
			APlayerController* PC = TestWorld.Get()->SpawnActor<APlayerController>();
			ACharacter* Character = TestWorld.Get()->SpawnActor<ACharacter>(FVector(-100.f, 0.f, 100.f), FRotator::ZeroRotator);
			PC->Possess(Character);
			UFloorMapComponent* Map = NewObject<UFloorMapComponent>(PC);
			Map->RegisterComponent();
			TestWorld.Get()->GetSubsystem<UFloorExplorationSubsystem>()->MarkEntered(FFloorA01P01Zone::IdA);

			Map->OpenMap();
			TestTrue(TEXT("open"), Map->IsMapOpen());
			TestTrue(TEXT("move ignored"), PC->IsMoveInputIgnored());
			TestTrue(TEXT("look ignored"), PC->IsLookInputIgnored());
			TestEqual(TEXT("only entered module"), Map->GetScene().Modules.Num(), 1);
			TestTrue(TEXT("player marker"), Map->GetScene().PlayerLocation.IsSet());
			TestTrue(TEXT("player module flagged"), Map->GetScene().Modules[0].bPlayerHere);
			Map->CycleFloor(1);
			TestEqual(TEXT("selected 1F"), Map->GetFilter().SelectedFloor, 0);
			TestFalse(TEXT("header text"), Map->GetHeaderText().IsEmpty());
			Map->CloseMap();
			TestFalse(TEXT("move restored"), PC->IsMoveInputIgnored());
			TestFalse(TEXT("look restored"), PC->IsLookInputIgnored());
		});
	});
}
