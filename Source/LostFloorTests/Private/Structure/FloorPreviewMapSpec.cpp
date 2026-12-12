// LOST FLOOR - 構造マップの現在 / 変更後プレビュー状態のテスト（P2-04）
// 仕様: LF-UI-006（プレビュー表示と実行後の構造が一致・固定上書き後の配置を反映）、LF-UI-004/005/007

#include "Misc/AutomationTest.h"
#include "Fixtures/FloorTestZone.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorLayoutData.h"

BEGIN_DEFINE_SPEC(FFloorPreviewMapSpec, "LostFloor.Structure.PreviewMap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	TUniquePtr<FFloorTestWorld> TestWorld;
	FFloorA01P01Zone Zone;

	void ApplyAndWait(UFloorLayoutData* Layout)
	{
		Zone.Manager->RequestApplyLayout(Layout);
		TestWorld->TickUntil([this]() { return !Zone.Manager->IsStructureChanging(); }, 10.f);
		TestWorld->Tick(1.f);
	}

	/** 2 つのマップ状態で、配置と接続（状態込み）が同じか */
	void ExpectSameStructure(const FFloorMapState& Preview, const FFloorMapState& Actual)
	{
		TestEqual(TEXT("module count"), Preview.Modules.Num(), Actual.Modules.Num());
		for (const FFloorMapModule& M : Actual.Modules)
		{
			const FFloorMapModule* P = Preview.FindModule(M.ModuleId);
			if (TestNotNull(*FString::Printf(TEXT("preview has %s"), *M.ModuleId.ToString()), P))
			{
				TestEqual(*FString::Printf(TEXT("%s slot"), *M.ModuleId.ToString()), P->Slot, M.Slot);
				TestEqual(*FString::Printf(TEXT("%s yaw"), *M.ModuleId.ToString()), P->YawSteps, M.YawSteps);
			}
		}
		TestEqual(TEXT("link count"), Preview.Links.Num(), Actual.Links.Num());
		for (const FFloorMapLink& L : Actual.Links)
		{
			const FFloorMapLink* P = Preview.FindLink(L.ModuleA, L.ModuleB);
			if (TestNotNull(*FString::Printf(TEXT("preview link %s-%s"), *L.ModuleA.ToString(), *L.ModuleB.ToString()), P))
			{
				TestEqual(TEXT("link state"), P->State, L.State);
			}
		}
	}
END_DEFINE_SPEC(FFloorPreviewMapSpec)

void FFloorPreviewMapSpec::Define()
{
	BeforeEach([this]()
	{
		TestWorld = MakeUnique<FFloorTestWorld>();
		Zone = FFloorA01P01Zone::Spawn(TestWorld->Get());
	});

	AfterEach([this]()
	{
		TestWorld.Reset();
	});

	It(TEXT("CurrentStateAtS0"), [this]()
	{
		const FFloorMapState State = Zone.Manager->GetMapState();
		TestEqual(TEXT("modules"), State.Modules.Num(), 4);
		TestEqual(TEXT("links"), State.Links.Num(), 1);
		const FFloorMapLink* AB = State.FindLink(FFloorA01P01Zone::IdA, FFloorA01P01Zone::IdB);
		TestTrue(TEXT("A-B open"), AB && AB->State == EFloorLinkState::Open);
		TestEqual(TEXT("open ends"), State.OpenEnds.Num(), 4); // B.E, C.W, C.E, D.W
	});

	// LF-UI-006: 移動対象・物理接続・通行可能・電力ロックを変更後の配置で出す
	It(TEXT("PreviewP1ShowsMoveAndPowerLock"), [this]()
	{
		FFloorValidationResult Result;
		const FFloorMapState Preview = Zone.Manager->GetPreviewMapState(Zone.P1, &Result);
		TestEqual(TEXT("classification"), Result.Result, EFloorPreviewResult::ConnectedButLocked);
		const FFloorMapModule* C = Preview.FindModule(FFloorA01P01Zone::IdC);
		const FFloorMapModule* B = Preview.FindModule(FFloorA01P01Zone::IdB);
		if (TestNotNull(TEXT("C"), C) && TestNotNull(TEXT("B"), B))
		{
			TestEqual(TEXT("C target"), C->Slot, FIntVector(2, 0, 0));
			TestTrue(TEXT("C moves"), C->bMoves);
			TestFalse(TEXT("B stays"), B->bMoves);
		}
		const FFloorMapLink* BC = Preview.FindLink(FFloorA01P01Zone::IdB, FFloorA01P01Zone::IdC);
		const FFloorMapLink* CD = Preview.FindLink(FFloorA01P01Zone::IdC, FFloorA01P01Zone::IdD);
		TestTrue(TEXT("B-C open"), BC && BC->State == EFloorLinkState::Open);
		TestTrue(TEXT("C-D power locked"), CD && CD->State == EFloorLinkState::NoPower);
		// プレビューでは実際には動かない
		FIntVector Slot;
		int32 Yaw = 0;
		Zone.Manager->GetCurrentPlacement(Zone.C, Slot, Yaw);
		TestEqual(TEXT("C not moved"), Slot, FIntVector(2, 1, 0));
	});

	It(TEXT("PreviewMatchesResultAfterApply"), [this]()
	{
		const FFloorMapState Preview = Zone.Manager->GetPreviewMapState(Zone.P1);
		ApplyAndWait(Zone.P1);
		ExpectSameStructure(Preview, Zone.Manager->GetMapState());
	});

	It(TEXT("PreviewMatchesFromPoweredState"), [this]()
	{
		ApplyAndWait(Zone.P1);
		Zone.Manager->SetPowerNodeOn(TEXT("PS_C"), true);
		TestWorld->Tick(1.5f);
		const FFloorMapState Preview = Zone.Manager->GetPreviewMapState(Zone.P2);
		TestNull(TEXT("C-D cut in preview"), Preview.FindLink(FFloorA01P01Zone::IdC, FFloorA01P01Zone::IdD));
		ApplyAndWait(Zone.P2);
		ExpectSameStructure(Preview, Zone.Manager->GetMapState());
		const FFloorMapState Back = Zone.Manager->GetPreviewMapState(Zone.P1);
		const FFloorMapLink* CD = Back.FindLink(FFloorA01P01Zone::IdC, FFloorA01P01Zone::IdD);
		TestTrue(TEXT("back to P1 is open (power kept, Q-13)"), CD && CD->State == EFloorLinkState::Open);
	});

	// LF-UI-006 / LF-UI-007: 固定上書き後の実際の配置をプレビューに反映し、固定対象を示す
	It(TEXT("PreviewRespectsAnchor"), [this]()
	{
		Zone.C->bHasAnchorPoint = true;
		TestTrue(TEXT("anchored"), Zone.Manager->AnchorModule(FFloorA01P01Zone::IdC));
		const FFloorMapState Preview = Zone.Manager->GetPreviewMapState(Zone.P1);
		const FFloorMapModule* C = Preview.FindModule(FFloorA01P01Zone::IdC);
		if (TestNotNull(TEXT("C"), C))
		{
			TestTrue(TEXT("anchored flag"), C->bAnchored);
			TestFalse(TEXT("does not move"), C->bMoves);
			TestEqual(TEXT("stays"), C->Slot, FIntVector(2, 1, 0));
		}
	});
}
