// LOST FLOOR - AREA01 MAINTENANCE の自動テスト（P3-08, 08 AREA01 詳細設計 §9）
// マップ（Lvl_A01_Maintenance）と同じ組み立て関数 FloorArea01::Build でテストワールドに置いて確かめる。
// ・全区画のデータ検証が 0 件、区画間ゲートの位置が揃っている（05 Q-30）
// ・解法検証（LF-TST-018）: P02 / P03 が意図した手順で解け、詰みがない
// ・期待状態: 導入の分断イベント、P03 の電力ロック、P04 の待避付き自動構造変更
// ・通し: SHAFT から LOBBY まで、進行フラグ・目的文・チェックポイント・記録が順に進む（lf.Debug.Sequence の代わり, 05 Q-35）

#include "Misc/AutomationTest.h"
#include "Fixtures/FloorTestZone.h"
#include "FloorArea01Builder.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorStructureEvent.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorConnectorComponent.h"
#include "Structure/FloorLayoutData.h"
#include "Gameplay/FloorPuzzleAudit.h"
#include "Gameplay/FloorProgress.h"
#include "Gameplay/FloorCheckpoint.h"
#include "Gameplay/FloorTerminals.h"
#include "Save/FloorSaveSubsystem.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace FloorArea01Test
{
	FName Id(FName Zone, const TCHAR* Name)
	{
		return FName(*FString::Printf(TEXT("%s_%s"), *Zone.ToString(), Name));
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

BEGIN_DEFINE_SPEC(FFloorArea01Spec, "LostFloor.Area01",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	TUniquePtr<FFloorTestWorld> TestWorld;
	TMap<FName, AFloorStructureManager*> Managers;

	AFloorStructureManager* Mgr(FName Zone) const { return Managers.FindRef(Zone); }

	UFloorSaveSubsystem* Save() const { return TestWorld->Get()->GetSubsystem<UFloorSaveSubsystem>(); }

	/** プレイヤーの足元を全区画で同じ位置にする（テストワールドにはプレイヤーがいない） */
	void PlaceAt(FName Zone, const TCHAR* Module, const FVector& Offset = FVector::ZeroVector)
	{
		const AFloorModule* M = Mgr(Zone) ? Mgr(Zone)->FindModule(FloorArea01Test::Id(Zone, Module)) : nullptr;
		if (!M)
		{
			AddError(FString::Printf(TEXT("module %s_%s not found"), *Zone.ToString(), Module));
			return;
		}
		for (const TPair<FName, AFloorStructureManager*>& Pair : Managers)
		{
			Pair.Value->PlayerFootLocationOverride = M->GetActorLocation() + Offset;
		}
	}

	AFloorStructureEvent* FindEvent(FName EventId) const
	{
		for (TActorIterator<AFloorStructureEvent> It(TestWorld->Get()); It; ++It)
		{
			if (It->EventId == EventId)
			{
				return *It;
			}
		}
		return nullptr;
	}

	const UFloorLayoutData* FindLayout(FName Zone, FName LayoutId) const
	{
		for (const TObjectPtr<UFloorLayoutData>& Layout : Mgr(Zone)->AvailableLayouts)
		{
			if (Layout && Layout->LayoutId == LayoutId)
			{
				return Layout;
			}
		}
		return nullptr;
	}

	/** Layout を適用して確定まで進める */
	bool Apply(FName Zone, const TCHAR* LayoutId)
	{
		const UFloorLayoutData* Layout = FindLayout(Zone, LayoutId);
		if (!Layout)
		{
			AddError(FString::Printf(TEXT("layout %s not found"), LayoutId));
			return false;
		}
		if (!Mgr(Zone)->RequestApplyLayout(Layout).IsExecutable())
		{
			AddError(FString::Printf(TEXT("layout %s rejected"), LayoutId));
			return false;
		}
		return TestWorld->TickUntil([this, Zone]() { return !Mgr(Zone)->IsStructureChanging(); }, 15.f);
	}

	FString Objective() const
	{
		const AFloorAreaSettings* Area = AFloorAreaSettings::Find(TestWorld->Get());
		return Area ? Area->GetCurrentObjective().ToString() : FString();
	}
END_DEFINE_SPEC(FFloorArea01Spec)

void FFloorArea01Spec::Define()
{
	using namespace FloorArea01Test;
	using namespace FloorArea01;

	BeforeEach([this]()
	{
		TestWorld = MakeUnique<FFloorTestWorld>();
		Build(TestWorld->Get(), false);
		Managers.Reset();
		for (TActorIterator<AFloorStructureManager> It(TestWorld->Get()); It; ++It)
		{
			Managers.Add(It->ZoneId, *It);
		}
		PlaceAt(ZoneEntry, TEXT("SHAFT"));
	});
	AfterEach([this]()
	{
		Managers.Reset();
		TestWorld.Reset();
	});

	Describe(TEXT("Data"), [this]()
	{
		// 6 区画・モジュール数（08 §1）
		It(TEXT("AllZonesExist"), [this]()
		{
			const TMap<FName, int32> Expected = { { ZoneEntry, 3 }, { ZoneP01, 5 }, { ZoneP02, 4 }, { ZoneP03, 5 }, { ZoneP04, 5 }, { ZoneGate, 1 } };
			TestEqual(TEXT("zones"), Managers.Num(), Expected.Num());
			for (const TPair<FName, int32>& Pair : Expected)
			{
				if (TestNotNull(*Pair.Key.ToString(), Mgr(Pair.Key)))
				{
					TestEqual(*FString::Printf(TEXT("%s modules"), *Pair.Key.ToString()), Mgr(Pair.Key)->GetModules().Num(), Pair.Value);
				}
			}
		});

		// 全区画のデータ検証が 0 件（LF-TST-001 / LF-DEV-005）
		It(TEXT("NoDataIssues"), [this]()
		{
			for (const TPair<FName, AFloorStructureManager*>& Pair : Managers)
			{
				for (const FFloorDataIssueEntry& Issue : Pair.Value->CollectZoneIssues())
				{
					AddError(FString::Printf(TEXT("%s: %s"), *Pair.Key.ToString(), *Issue.Message));
				}
			}
		});

		// ゲートは別区画のゲートと同じ位置で向かい合う（05 Q-30）。出入口は 10 個 = 5 本の通路
		It(TEXT("ZoneGatesAreAligned"), [this]()
		{
			TArray<const UFloorConnectorComponent*> Gates;
			for (TObjectIterator<UFloorConnectorComponent> It; It; ++It)
			{
				if (It->GetWorld() == TestWorld->Get() && It->bZoneGate)
				{
					Gates.Add(*It);
				}
			}
			TestEqual(TEXT("gates"), Gates.Num(), 10);
			for (const UFloorConnectorComponent* Gate : Gates)
			{
				const AFloorModule* Owner = CastChecked<AFloorModule>(Gate->GetOwner());
				const UFloorConnectorComponent* const* Partner = Gates.FindByPredicate([&](const UFloorConnectorComponent* Other)
				{
					return Other != Gate && CastChecked<AFloorModule>(Other->GetOwner())->ZoneId != Owner->ZoneId
						&& FVector::Dist(Other->GetComponentLocation(), Gate->GetComponentLocation()) < 1.f;
				});
				TestNotNull(*FString::Printf(TEXT("partner of %s.%s"), *Owner->ModuleId.ToString(), *Gate->ConnectorId.ToString()), Partner);
			}
		});

		// 進入口の分断イベント・出口リフトのイベント・記録 2 件・チェックポイント 5 件（08 §8）
		It(TEXT("ContentPieces"), [this]()
		{
			TestNotNull(TEXT("sever event"), FindEvent(TEXT("EV_A01_ENTRY_SEVER")));
			TestNotNull(TEXT("lift event"), FindEvent(TEXT("EV_A01_P04_EXIT_LINK")));
			int32 Records = 0, Checkpoints = 0, Hints = 0;
			for (TActorIterator<AFloorRecordPickup> It(TestWorld->Get()); It; ++It) { ++Records; TestFalse(TEXT("record text"), It->RecordText.IsEmpty()); }
			for (TActorIterator<AFloorCheckpoint> It(TestWorld->Get()); It; ++It) { ++Checkpoints; }
			for (TActorIterator<AFloorHint> It(TestWorld->Get()); It; ++It) { ++Hints; TestFalse(TEXT("hint text"), It->Text.IsEmpty()); }
			TestEqual(TEXT("records"), Records, 2);
			TestEqual(TEXT("checkpoints"), Checkpoints, 5);
			TestEqual(TEXT("hints"), Hints, 8);
			const AFloorAreaSettings* Area = AFloorAreaSettings::Find(TestWorld->Get());
			if (TestNotNull(TEXT("area settings"), Area))
			{
				TestEqual(TEXT("area id"), Area->AreaId, FName(TEXT("AREA01")));
				TestEqual(TEXT("intro"), Area->IntroLines.Num(), 2);
				TestEqual(TEXT("save area"), Save()->CurrentAreaId, FName(TEXT("AREA01")));
			}
		});
	});

	// 解法検証（LF-TST-018）。区画の開始状態から
	Describe(TEXT("Solver"), [this]()
	{
		It(TEXT("P01ReachRelayWithoutChanges"), [this]()
		{
			const FFloorPuzzleSolveResult Result = FloorPuzzleAudit::Audit(Mgr(ZoneP01), Id(ZoneP01, TEXT("JUNCTION")), Id(ZoneP01, TEXT("RELAY")));
			TestTrue(TEXT("sound"), Result.IsSound());
			TestEqual(TEXT("no steps"), Result.Solution.Num(), 0);
		});

		It(TEXT("P02RouteOpenThenPower"), [this]()
		{
			const FFloorPuzzleSolveResult Result = FloorPuzzleAudit::Audit(Mgr(ZoneP02), Id(ZoneP02, TEXT("A_START")), Id(ZoneP02, TEXT("D_CONTROL")));
			AddInfo(Result.Summary());
			TestTrue(TEXT("sound"), Result.IsSound());
			TestEqual(TEXT("solution"), FString::Join(StepStrings(Result), TEXT(" > ")),
				FString(TEXT("Layout:A01_P02_P1_ROUTE_OPEN@A01_P02_A_START > Power:PS_C=ON@A01_P02_C_POWER")));
		});

		// 08 §5.5: 起動 → P1 の 2 手。逆順は配電室へ戻れる（P0）ので詰まない
		It(TEXT("P03GeneratorThenFeeder"), [this]()
		{
			const FFloorPuzzleSolveResult Result = FloorPuzzleAudit::Audit(Mgr(ZoneP03), Id(ZoneP03, TEXT("START")), Id(ZoneP03, TEXT("LOCK")));
			AddInfo(Result.Summary());
			TestTrue(TEXT("sound"), Result.IsSound());
			TestEqual(TEXT("solution"), FString::Join(StepStrings(Result), TEXT(" > ")),
				FString(TEXT("Power:PS_GEN=ON@A01_P03_BRKR > Layout:A01_P03_P1_FEEDER@A01_P03_START")));
		});
	});

	// 導入: 前室に入ると 4 秒の予兆の後に搬入通路が南へずれ、戻れなくなる（08 §2）
	Describe(TEXT("Entry"), [this]()
	{
		It(TEXT("SeverAfterEnteringHall"), [this]()
		{
			AFloorStructureManager* M = Mgr(ZoneEntry);
			TestTrue(TEXT("shaft to hall at start"), M->IsModuleReachable(Id(ZoneEntry, TEXT("SHAFT")), Id(ZoneEntry, TEXT("HALL"))));
			TestTrue(TEXT("first objective"), Objective().Contains(TEXT("進入口")));
			TestWorld->Tick(1.f);
			TestEqual(TEXT("not triggered in shaft"), FindEvent(TEXT("EV_A01_ENTRY_SEVER"))->GetState(), EFloorEventState::Idle);

			PlaceAt(ZoneEntry, TEXT("HALL"));
			TestTrue(TEXT("severed"), TestWorld->TickUntil([this]() { return Save()->HasFlag(TEXT("A01_EntrySevered")); }, 20.f));
			TestFalse(TEXT("way back is gone"), M->IsModuleReachable(Id(ZoneEntry, TEXT("HALL")), Id(ZoneEntry, TEXT("SHAFT"))));
			TestEqual(TEXT("layout"), M->GetCurrentLayoutId(), FName(TEXT("A01_ENTRY_E1_SEVERED")));
			TestTrue(TEXT("signal objective"), Objective().Contains(TEXT("異常信号")));
			// 完了後はパズル初期化でも分断のまま（05 Q-31）
			M->ResetPuzzle();
			TestFalse(TEXT("still severed after reset"), M->IsModuleReachable(Id(ZoneEntry, TEXT("HALL")), Id(ZoneEntry, TEXT("SHAFT"))));
		});

		// 予兆中に戻ろうとしてシャフトにいると延期される（Unsafe SHAFT, LF-STR-008）
		It(TEXT("DeferredWhileInShaft"), [this]()
		{
			PlaceAt(ZoneEntry, TEXT("HALL"));
			AFloorStructureEvent* Event = FindEvent(TEXT("EV_A01_ENTRY_SEVER"));
			TestTrue(TEXT("warning"), TestWorld->TickUntil([Event]() { return Event->GetState() == EFloorEventState::Warning; }, 2.f));
			PlaceAt(ZoneEntry, TEXT("SHAFT"));
			TestWorld->Tick(6.f);
			TestNotEqual(TEXT("not completed while in shaft"), Event->GetState(), EFloorEventState::Completed);
			PlaceAt(ZoneEntry, TEXT("HALL"));
			TestTrue(TEXT("completes after leaving"), TestWorld->TickUntil([Event]() { return Event->GetState() == EFloorEventState::Completed; }, 20.f));
		});
	});

	// P03 期待状態（08 §5.4）
	Describe(TEXT("P03"), [this]()
	{
		It(TEXT("PowerLockStates"), [this]()
		{
			AFloorStructureManager* M = Mgr(ZoneP03);
			const FName Start = Id(ZoneP03, TEXT("START")), Lock = Id(ZoneP03, TEXT("LOCK")), Brkr = Id(ZoneP03, TEXT("BRKR"));
			PlaceAt(ZoneP03, TEXT("START"));
			// S0: 保守経路。配電室へ行けるが隔壁室へは行けない
			TestTrue(TEXT("S0 brkr"), M->IsModuleReachable(Start, Brkr));
			TestFalse(TEXT("S0 lock"), M->IsModuleReachable(Start, Lock));
			// S1: 先に P1 にすると隔壁室の前まで繋がるが扉は電力ロック
			TestTrue(TEXT("apply P1"), Apply(ZoneP03, TEXT("A01_P03_P1_FEEDER")));
			TestTrue(TEXT("S1 physically connected"), M->IsModulePhysicallyConnected(Id(ZoneP03, TEXT("CONDUIT")), Lock));
			TestFalse(TEXT("S1 locked"), M->IsModuleReachable(Start, Lock));
			TestFalse(TEXT("S1 brkr cut"), M->IsModuleReachable(Start, Brkr));
			// S2: P0 に戻して配電室で起動
			TestTrue(TEXT("apply P0"), Apply(ZoneP03, TEXT("A01_P03_P0_SERVICE")));
			TestTrue(TEXT("S2 generator"), M->SetPowerNodeOn(TEXT("PS_GEN"), true));
			TestFalse(TEXT("S2 door still off"), M->IsPowerNodePowered(TEXT("CONS_DOOR_LOCK")));
			// S3: P1 で給電 → 扉が開く
			TestTrue(TEXT("apply P1 again"), Apply(ZoneP03, TEXT("A01_P03_P1_FEEDER")));
			TestTrue(TEXT("S3 door powered"), M->IsPowerNodePowered(TEXT("CONS_DOOR_LOCK")));
			TestTrue(TEXT("S3 lock reachable"), M->IsModuleReachable(Start, Lock));
		});
	});

	// P04 期待状態（08 §6.4）: 起動盤室にいる間は保留、待避室へ移ると実行。出口へ繋がり起動盤室は切り離される
	Describe(TEXT("P04"), [this]()
	{
		It(TEXT("ExitLinkWaitsForEvacuation"), [this]()
		{
			AFloorStructureManager* M = Mgr(ZoneP04);
			const FName Entry = Id(ZoneP04, TEXT("ENTRY")), Wait = Id(ZoneP04, TEXT("WAIT")), Console = Id(ZoneP04, TEXT("CONSOLE")), Exit = Id(ZoneP04, TEXT("EXIT"));
			TestFalse(TEXT("S0 exit"), M->IsModuleReachable(Entry, Exit));
			TestTrue(TEXT("S0 console"), M->IsModuleReachable(Entry, Console));

			PlaceAt(ZoneP04, TEXT("CONSOLE"));
			AFloorStructureEvent* Event = FindEvent(TEXT("EV_A01_P04_EXIT_LINK"));
			TestTrue(TEXT("started"), Event->Trigger());
			TestTrue(TEXT("lift flag"), Save()->HasFlag(TEXT("A01_P04_LiftStarted")));
			TestTrue(TEXT("evacuate objective"), Objective().Contains(TEXT("待避")));
			TestWorld->Tick(8.f);
			TestNotEqual(TEXT("S1 deferred while in console"), Event->GetState(), EFloorEventState::Completed);

			PlaceAt(ZoneP04, TEXT("WAIT"));
			TestTrue(TEXT("S2 completes"), TestWorld->TickUntil([Event]() { return Event->GetState() == EFloorEventState::Completed; }, 20.f));
			TestTrue(TEXT("S2 exit reachable"), M->IsModuleReachable(Wait, Exit));
			TestFalse(TEXT("S2 console cut off"), M->IsModuleReachable(Wait, Console));
			TestTrue(TEXT("exit objective"), Objective().Contains(TEXT("出口リフトへ")));
		});

		// 予兆中に延期が続くとヒント（08 §6.6, 20 秒）
		It(TEXT("HintWhenDeferred"), [this]()
		{
			PlaceAt(ZoneP04, TEXT("CONSOLE"));
			FindEvent(TEXT("EV_A01_P04_EXIT_LINK"))->Trigger();
			AFloorHint* First = nullptr;
			for (TActorIterator<AFloorHint> It(TestWorld->Get()); It; ++It)
			{
				if (It->Event && It->Seconds < 30.f)
				{
					First = *It;
				}
			}
			if (TestNotNull(TEXT("hint"), First))
			{
				TestWorld->Tick(15.f, 0.25f);
				TestFalse(TEXT("not yet"), First->WasShown());
				TestTrue(TEXT("shown"), TestWorld->TickUntil([First]() { return First->WasShown(); }, 20.f, 0.25f));
			}
		});
	});

	// 通し（08 §9.3 の代わり）: 進行フラグ・目的文・チェックポイント・記録が順に進む
	Describe(TEXT("Walkthrough"), [this]()
	{
		It(TEXT("ShaftToLobby"), [this]()
		{
			// 導入
			PlaceAt(ZoneEntry, TEXT("HALL"));
			TestTrue(TEXT("severed"), TestWorld->TickUntil([this]() { return Save()->HasFlag(TEXT("A01_EntrySevered")); }, 20.f));
			// P01: 分岐室 → ダクト室（記録）→ 中継室
			PlaceAt(ZoneP01, TEXT("JUNCTION"));
			TestWorld->Tick(0.5f);
			TestTrue(TEXT("P01 objective"), Objective().Contains(TEXT("構造解析装置")));
			for (TActorIterator<AFloorRecordPickup> It(TestWorld->Get()); It; ++It)
			{
				TestFalse(TEXT("record text returned"), It->Interact(nullptr).IsEmpty());
			}
			TestEqual(TEXT("records collected"), Save()->GetProgress().Records.Num(), 2);
			TestTrue(TEXT("P01 relay reachable"), Mgr(ZoneP01)->IsModuleReachable(Id(ZoneP01, TEXT("JUNCTION")), Id(ZoneP01, TEXT("RELAY"))));
			PlaceAt(ZoneP01, TEXT("RELAY"));
			TestWorld->Tick(0.5f);
			TestTrue(TEXT("P01 done"), Save()->HasFlag(TEXT("A01_P01_Done")));
			// P02
			PlaceAt(ZoneP02, TEXT("A_START"));
			TestTrue(TEXT("P02 P1"), Apply(ZoneP02, TEXT("A01_P02_P1_ROUTE_OPEN")));
			TestTrue(TEXT("P02 power"), Mgr(ZoneP02)->SetPowerNodeOn(TEXT("PS_C"), true));
			TestTrue(TEXT("P02 D reachable"), Mgr(ZoneP02)->IsModuleReachable(Id(ZoneP02, TEXT("A_START")), Id(ZoneP02, TEXT("D_CONTROL"))));
			PlaceAt(ZoneP02, TEXT("D_CONTROL"));
			TestWorld->Tick(0.5f);
			TestTrue(TEXT("P02 done"), Save()->HasFlag(TEXT("A01_P02_Done")));
			TestTrue(TEXT("P03 objective"), Objective().Contains(TEXT("隔壁室")));
			// P03
			PlaceAt(ZoneP03, TEXT("BRKR"));
			TestTrue(TEXT("P03 generator"), Mgr(ZoneP03)->SetPowerNodeOn(TEXT("PS_GEN"), true));
			PlaceAt(ZoneP03, TEXT("START"));
			TestTrue(TEXT("P03 P1"), Apply(ZoneP03, TEXT("A01_P03_P1_FEEDER")));
			PlaceAt(ZoneP03, TEXT("LOCK"));
			TestWorld->Tick(0.5f);
			TestTrue(TEXT("P03 done"), Save()->HasFlag(TEXT("A01_P03_Done")));
			TestTrue(TEXT("P04 objective"), Objective().Contains(TEXT("起動する")));
			// P04
			PlaceAt(ZoneP04, TEXT("CONSOLE"));
			AFloorStructureEvent* Lift = FindEvent(TEXT("EV_A01_P04_EXIT_LINK"));
			TestTrue(TEXT("P04 lift"), Lift->Trigger());
			PlaceAt(ZoneP04, TEXT("WAIT"));
			TestTrue(TEXT("P04 linked"), TestWorld->TickUntil([this]() { return Save()->HasFlag(TEXT("A01_P04_ExitLinked")); }, 20.f));
			PlaceAt(ZoneP04, TEXT("EXIT"));
			TestWorld->Tick(0.5f);
			// MAIN SHAFT 入口
			PlaceAt(ZoneGate, TEXT("LOBBY"));
			TestWorld->Tick(0.5f);
			TestTrue(TEXT("cleared"), Save()->HasFlag(TEXT("A01_Cleared")));
			TestTrue(TEXT("cleared objective"), Objective().Contains(TEXT("完了")));
		});

		// 条件付きチェックポイント: 分断前の CP_A01_ENTRY、出口連絡前の CP_A01_P04 は使わない（08 §8.1）
		It(TEXT("CheckpointsWaitForFlags"), [this]()
		{
			for (TActorIterator<AFloorCheckpoint> It(TestWorld->Get()); It; ++It)
			{
				if (It->CheckpointId == FName(TEXT("CP_A01_ENTRY")))
				{
					TestEqual(TEXT("entry cp flag"), It->RequiredFlag, FName(TEXT("A01_EntrySevered")));
				}
				if (It->CheckpointId == FName(TEXT("CP_A01_P04")))
				{
					TestEqual(TEXT("p04 cp flag"), It->RequiredFlag, FName(TEXT("A01_P04_ExitLinked")));
				}
			}
		});
	});
}
