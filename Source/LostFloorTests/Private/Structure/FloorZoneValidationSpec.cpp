// LOST FLOOR - ValidateZone のテスト（T13 / Issue #12）
// 仕様: LF-DEV-005 / LF-TEC-014 / LF-MOD-012 / LF-TST-001 / LF-TST-002
// 完了条件: 故意に壊したデータで全種類のエラーが出る（04_Phase1_実装計画 T13）

#include "Misc/AutomationTest.h"
#include "Fixtures/FloorTestZone.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorConnectorComponent.h"
#include "Structure/FloorLayoutData.h"
#include "Power/FloorPowerNodeComponent.h"
#include "Facility/FloorDoor.h"
#include "GameFramework/PlayerStart.h"

BEGIN_DEFINE_SPEC(FFloorZoneValidationSpec, "LostFloor.Structure.ZoneValidation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	TUniquePtr<FFloorTestWorld> TestWorld;
	FFloorA01P01Zone Zone;

	bool HasIssue(EFloorDataIssue Code, FName Subject = NAME_None)
	{
		for (const FFloorDataIssueEntry& Issue : Zone.Manager->CollectZoneIssues())
		{
			if (Issue.Code == Code && (Subject.IsNone() || Issue.Subject == Subject))
			{
				return true;
			}
		}
		return false;
	}

	void ExpectIssue(EFloorDataIssue Code, FName Subject = NAME_None)
	{
		TestTrue(*FString::Printf(TEXT("issue %s (%s)"), *StaticEnum<EFloorDataIssue>()->GetNameStringByValue((int64)Code), *Subject.ToString()), HasIssue(Code, Subject));
	}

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
END_DEFINE_SPEC(FFloorZoneValidationSpec)

void FFloorZoneValidationSpec::Define()
{
	using namespace FloorTestBuild;

	BeforeEach([this]()
	{
		TestWorld = MakeUnique<FFloorTestWorld>();
		Zone = FFloorA01P01Zone::Spawn(TestWorld->Get());
		TestWorld->Get()->SpawnActor<APlayerStart>(FVector(-100.f, 0.f, 90.f), FRotator::ZeroRotator);
	});

	AfterEach([this]()
	{
		TestWorld.Reset();
	});

	It(TEXT("InitialPuzzleHasNoIssues"), [this]()
	{
		const TArray<FFloorDataIssueEntry> Issues = Zone.Manager->CollectZoneIssues();
		for (const FFloorDataIssueEntry& Issue : Issues)
		{
			AddInfo(FString::Printf(TEXT("%s %s %s"), *StaticEnum<EFloorDataIssue>()->GetNameStringByValue((int64)Issue.Code), *Issue.Subject.ToString(), *Issue.Message));
		}
		TestEqual(TEXT("issues"), Issues.Num(), 0);
	});

	// LF-TST-001
	It(TEXT("ModuleIds"), [this]()
	{
		SpawnModule(TestWorld->Get(), FFloorA01P01Zone::ZoneId, FFloorA01P01Zone::IdA, FIntVector(0, 5, 0), false);
		SpawnModule(TestWorld->Get(), FFloorA01P01Zone::ZoneId, NAME_None, FIntVector(0, 6, 0), false);
		ExpectIssue(EFloorDataIssue::DuplicateModuleId, FFloorA01P01Zone::IdA);
		ExpectIssue(EFloorDataIssue::MissingModuleId);
	});

	It(TEXT("ConnectorIds"), [this]()
	{
		AddConnector(Zone.A, TEXT("E"), FVector(0.f, 200.f, 0.f), 90.f);
		AddConnector(Zone.A, NAME_None, FVector(0.f, -200.f, 0.f), -90.f);
		ExpectIssue(EFloorDataIssue::DuplicateConnectorId, FFloorA01P01Zone::IdA);
		ExpectIssue(EFloorDataIssue::MissingConnectorId, FFloorA01P01Zone::IdA);
	});

	// LF-TST-002 / 決定書 §6
	It(TEXT("Placement"), [this]()
	{
		Zone.D->SetActorLocation(Zone.D->GetActorLocation() + FVector(5.f, 0.f, 0.f));
		ExpectIssue(EFloorDataIssue::OffGridPlacement, FFloorA01P01Zone::IdD);
		Zone.D->SetActorLocation(FVector(1200.f, 0.f, 0.f));

		Zone.C->SetActorLocation(FVector(800.f, -400.f, 0.f)); // (2,-1,0) は許可スロット外
		ExpectIssue(EFloorDataIssue::DisallowedPlacement, FFloorA01P01Zone::IdC);

		Zone.C->SetActorLocation(FVector(1200.f, 0.f, 0.f)); // D と同じセル
		ExpectIssue(EFloorDataIssue::InitialOverlap);
	});

	It(TEXT("Layouts"), [this]()
	{
		UFloorLayoutData* Bad = MakeLayout(TEXT("A01P01_BAD"), FFloorA01P01Zone::ZoneId, { { FFloorA01P01Zone::IdB, FIntVector(1, 0, 0) }, { FFloorA01P01Zone::IdC, FIntVector(2, 5, 0) } });
		UFloorLayoutData* Dup = MakeLayout(TEXT("A01P01_P1_ROUTE_OPEN"), FFloorA01P01Zone::ZoneId, { { FFloorA01P01Zone::IdB, FIntVector(1, 0, 0) }, { FFloorA01P01Zone::IdC, FIntVector(2, 0, 0) } });
		UFloorLayoutData* Refs = MakeLayout(TEXT("A01P01_REFS"), FFloorA01P01Zone::ZoneId, { { FFloorA01P01Zone::IdB, FIntVector(1, 0, 0) }, { FFloorA01P01Zone::IdC, FIntVector(2, 1, 0) } }, { TEXT("NO_SUCH_MODULE") });
		Zone.Manager->AvailableLayouts.Append({ Bad, Dup, Refs });
		ExpectIssue(EFloorDataIssue::InvalidLayout, TEXT("A01P01_BAD"));
		ExpectIssue(EFloorDataIssue::DuplicateLayoutId, TEXT("A01P01_P1_ROUTE_OPEN"));
		ExpectIssue(EFloorDataIssue::UnknownModuleReference, TEXT("A01P01_REFS"));
	});

	// LF-MOV-004/007: 別の Layout の結果から切り替えると衝突する
	It(TEXT("LayoutConflictFromAnotherLayout"), [this]()
	{
		// B を (1,1,0) にも置けるようにし、C を (2,1,0)→(1,1,0) 経由で動かす Layout と、B を (1,1,0) へ動かす Layout を用意
		Zone.B->AllowedSlots.Add(FIntVector(1, 1, 0));
		Zone.C->AllowedSlots.Add(FIntVector(1, 2, 0));
		UFloorLayoutData* MoveB = MakeLayout(TEXT("A01P01_MOVE_B"), FFloorA01P01Zone::ZoneId, { { FFloorA01P01Zone::IdB, FIntVector(1, 1, 0) }, { FFloorA01P01Zone::IdC, FIntVector(2, 1, 0) } });
		UFloorLayoutData* CWest = MakeLayout(TEXT("A01P01_C_WEST"), FFloorA01P01Zone::ZoneId, { { FFloorA01P01Zone::IdB, FIntVector(1, 0, 0) }, { FFloorA01P01Zone::IdC, FIntVector(1, 2, 0) } });
		CWest->Placements[1].WaypointSlots = { FIntVector(1, 1, 0) };
		Zone.Manager->AvailableLayouts = { Zone.P0, MoveB, CWest };
		// 初期配置からは C の軌道 (1,1) が空いているので成立するが、MOVE_B の後だと B が (1,1) にいて衝突する
		ExpectIssue(EFloorDataIssue::LayoutPlacementConflict, TEXT("A01P01_C_WEST"));
	});

	It(TEXT("UnreachableDestination"), [this]()
	{
		// P2 の孤立許可を外すと、必須目的地 D が到達不能として報告される
		Zone.P2->AllowedIsolatedModules.Reset();
		ExpectIssue(EFloorDataIssue::UnreachableDestination, TEXT("A01P01_P2_ROUTE_CLOSED"));
	});

	It(TEXT("Doors"), [this]()
	{
		Zone.DoorCD->ConnectorId = TEXT("NO_SUCH_CONNECTOR");
		Zone.DoorCD->PowerConsumerNodeId = TEXT("NO_SUCH_NODE");
		AFloorDoor* Second = TestWorld->Get()->SpawnActor<AFloorDoor>();
		Second->DoorId = TEXT("DOOR_CD");
		Second->ConnectorId = TEXT("W");
		Second->AttachToActor(Zone.D, FAttachmentTransformRules::KeepRelativeTransform);
		ExpectIssue(EFloorDataIssue::DoorConnectorMissing, TEXT("DOOR_CD"));
		ExpectIssue(EFloorDataIssue::DoorConsumerMissing, TEXT("DOOR_CD"));
		ExpectIssue(EFloorDataIssue::DuplicateDoorId, TEXT("DOOR_CD"));
	});

	It(TEXT("PowerData"), [this]()
	{
		AddExpectedError(TEXT("[Power]"), EAutomationExpectedErrorFlags::Contains, 0); // グラフ構築時の不正データログ
		UFloorPowerNodeComponent* PCDW = Zone.Manager->FindPowerNode(TEXT("PC_D_W"));
		PCDW->BoundConnectorId = TEXT("NO_SUCH_CONNECTOR");
		AddPowerNode(Zone.D, TEXT("PS_C"), EFloorPowerNodeType::Source, false, {});        // ID重複
		AddPowerNode(Zone.A, TEXT("SW_A"), EFloorPowerNodeType::Switch, true, { TEXT("PS_C") }); // 別モジュールへの内部配線
		ExpectIssue(EFloorDataIssue::PowerConnectorMissing, TEXT("PC_D_W"));
		ExpectIssue(EFloorDataIssue::PowerDataError, TEXT("PS_C"));
		ExpectIssue(EFloorDataIssue::PowerDataError, TEXT("SW_A"));
	});

	// Power Graph 断線
	It(TEXT("PowerConsumerNeverPowered"), [this]()
	{
		Zone.Manager->FindPowerNode(TEXT("PS_C"))->InternalLinks.Reset();
		ExpectIssue(EFloorDataIssue::PowerConsumerNeverPowered, TEXT("CONS_DOOR_CD"));
	});

	It(TEXT("ValidateZoneLogsAndCounts"), [this]()
	{
		Zone.DoorCD->ConnectorId = TEXT("NO_SUCH_CONNECTOR");
		AddExpectedError(TEXT("[Validate]"), EAutomationExpectedErrorFlags::Contains, 0);
		TestTrue(TEXT("count"), Zone.Manager->ValidateZone() >= 1);
	});
}
