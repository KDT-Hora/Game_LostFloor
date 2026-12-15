// LOST FLOOR - テストマップの内容確認（T14 / Issue #13）
// 仕様: LF-DEV-010、04_Phase1_実装計画 §3
// マップを読み込み、区画データの検証（ValidateZone と同じ）で不備が無いこと・必要な Actor が揃っていることを確かめる。
// マップは FloorBuildTestMaps コマンドレットで生成する。

#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "UObject/Package.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorConnectorComponent.h"
#include "Gameplay/FloorTerminals.h"
#include "Gameplay/FloorCheckpoint.h"
#include "Facility/FloorDoor.h"
#include "Structure/FloorStructureEvent.h"
#include "Structure/FloorLayoutData.h"
#include "Gameplay/FloorProgress.h"

namespace
{
	/** マップを編集用ワールドとして読み込む（PIE なし） */
	struct FLoadedMap
	{
		UWorld* World = nullptr;
		bool bOwnsWorld = false;

		explicit FLoadedMap(const TCHAR* PackageName)
		{
			UPackage* Package = LoadPackage(nullptr, PackageName, LOAD_None);
			World = Package ? UWorld::FindWorldInPackage(Package) : nullptr;
			if (!World)
			{
				return;
			}
			if (World->bIsWorldInitialized)
			{
				return; // エディタが既に初期化済み（読み込み済みのマップ）
			}
			bOwnsWorld = true;
			World->AddToRoot();
			World->WorldType = EWorldType::Editor;
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Editor);
			Context.SetCurrentWorld(World);
			World->InitWorld(UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false));
			World->UpdateWorldComponents(true, false);
		}

		~FLoadedMap()
		{
			if (World && bOwnsWorld)
			{
				GEngine->DestroyWorldContext(World);
				World->DestroyWorld(false);
				World->RemoveFromRoot();
			}
		}

		template <typename T>
		int32 Count() const
		{
			int32 N = 0;
			for (TActorIterator<T> It(World); It; ++It)
			{
				++N;
			}
			return N;
		}

		AFloorStructureManager* Manager() const
		{
			TActorIterator<AFloorStructureManager> It(World);
			return It ? *It : nullptr;
		}
	};
}

BEGIN_DEFINE_SPEC(FFloorTestMapsSpec, "LostFloor.Maps",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

	void CheckZone(const FLoadedMap& Map, int32 ExpectedModules, int32 ExpectedLayouts, bool bExpectNoIssues)
	{
		AFloorStructureManager* Manager = Map.Manager();
		if (!TestNotNull(TEXT("manager"), Manager))
		{
			return;
		}
		TestEqual(TEXT("modules"), Map.Count<AFloorModule>(), ExpectedModules);
		TestEqual(TEXT("layouts"), Manager->AvailableLayouts.Num(), ExpectedLayouts);
		TestEqual(TEXT("player start"), Map.Count<APlayerStart>(), 1);
		TestTrue(TEXT("structure terminal"), Map.Count<AFloorStructureTerminal>() >= 1);
		const TArray<FFloorDataIssueEntry> Issues = Manager->CollectZoneIssues();
		for (const FFloorDataIssueEntry& Issue : Issues)
		{
			AddInfo(FString::Printf(TEXT("%s %s %s"), *StaticEnum<EFloorDataIssue>()->GetNameStringByValue((int64)Issue.Code), *Issue.Subject.ToString(), *Issue.Message));
		}
		if (bExpectNoIssues)
		{
			TestEqual(TEXT("issues"), Issues.Num(), 0);
		}
	}
END_DEFINE_SPEC(FFloorTestMapsSpec)

void FFloorTestMapsSpec::Define()
{
	// 初期パズル A01P01（03_初期パズル詳細設計と同じ配置）
	It(TEXT("Core4"), [this]()
	{
		FLoadedMap Map(TEXT("/Game/Levels/Test/Lvl_Test_Core4"));
		if (!TestNotNull(TEXT("world"), Map.World))
		{
			return;
		}
		CheckZone(Map, 4, 3, true);
		TestEqual(TEXT("power terminal"), Map.Count<AFloorPowerTerminal>(), 1);
		TestEqual(TEXT("goal"), Map.Count<AFloorGoal>(), 1);
		TestEqual(TEXT("door"), Map.Count<AFloorDoor>(), 1);
		AFloorStructureManager* Manager = Map.Manager();
		TestNotNull(TEXT("DOOR_CD"), Manager->FindDoor(TEXT("DOOR_CD")));
		TestNotNull(TEXT("PS_C"), Manager->FindPowerNode(TEXT("PS_C")));
		// C は (2,1,0) から始まる
		FIntVector Slot;
		int32 Yaw = 0;
		Manager->GetCurrentPlacement(Manager->FindModule(TEXT("A01P01_C_POWER")), Slot, Yaw);
		TestEqual(TEXT("C slot"), Slot, FIntVector(2, 1, 0));
	});

	It(TEXT("Anchor"), [this]()
	{
		FLoadedMap Map(TEXT("/Game/Levels/Test/Lvl_Test_Anchor"));
		if (!TestNotNull(TEXT("world"), Map.World))
		{
			return;
		}
		CheckZone(Map, 4, 2, true);
		TestEqual(TEXT("anchor terminals"), Map.Count<AFloorAnchorTerminal>(), 2);
	});

	// 故意に拒否される Layout を含むので、不備は「その2つの衝突だけ」であることを確かめる
	It(TEXT("Sweep"), [this]()
	{
		FLoadedMap Map(TEXT("/Game/Levels/Test/Lvl_Test_Sweep"));
		if (!TestNotNull(TEXT("world"), Map.World))
		{
			return;
		}
		CheckZone(Map, 4, 4, false);
		AFloorStructureManager* Manager = Map.Manager();
		TestFalse(TEXT("validate on begin play disabled"), Manager->bValidateOnBeginPlay);
		for (const FFloorDataIssueEntry& Issue : Manager->CollectZoneIssues())
		{
			TestEqual(TEXT("only layout conflicts"), Issue.Code, EFloorDataIssue::LayoutPlacementConflict);
			TestTrue(TEXT("only the intentional layouts"), Issue.Subject == FName(TEXT("TSWP_CROSS_SAME_PHASE")) || Issue.Subject == FName(TEXT("TSWP_THROUGH_FIXED")));
		}
	});

	It(TEXT("Power"), [this]()
	{
		FLoadedMap Map(TEXT("/Game/Levels/Test/Lvl_Test_Power"));
		if (!TestNotNull(TEXT("world"), Map.World))
		{
			return;
		}
		CheckZone(Map, 4, 2, true);
		TestEqual(TEXT("doors"), Map.Count<AFloorDoor>(), 2);
		TestEqual(TEXT("power terminals"), Map.Count<AFloorPowerTerminal>(), 2);
	});

	// P2-08: 2 階層の構造マップ確認用（LF-TST-024 / LF-UI-013）
	It(TEXT("MapUI"), [this]()
	{
		FLoadedMap Map(TEXT("/Game/Levels/Test/Lvl_Test_MapUI"));
		if (!TestNotNull(TEXT("world"), Map.World))
		{
			return;
		}
		CheckZone(Map, 7, 2, true); // P3-09 で階段室 TMAP_STAIR を追加（K-10）
		TestEqual(TEXT("doors"), Map.Count<AFloorDoor>(), 2);
		TestEqual(TEXT("checkpoints"), Map.Count<AFloorCheckpoint>(), 1);
		TSet<int32> Floors;
		int32 WithPurpose = 0;
		for (TActorIterator<AFloorModule> It(Map.World); It; ++It)
		{
			Floors.Add(FMath::RoundToInt(It->GetActorLocation().Z / 450.f));
			WithPurpose += It->Purpose.IsEmpty() ? 0 : 1;
		}
		TestEqual(TEXT("two floors"), Floors.Num(), 2);
		TestEqual(TEXT("every module has a purpose (LF-SCN-003)"), WithPurpose, 7);
		// K-10: 1F の HUB.N ⇄ 階段室 S、階段室 2F の S2 ⇄ UPPER.N が同じ位置で向かい合う（歩いて 2F へ行ける）
		auto ConnectorLocation = [&Map](const TCHAR* ModuleId, const TCHAR* ConnectorId)
		{
			for (TActorIterator<AFloorModule> It(Map.World); It; ++It)
			{
				if (It->ModuleId == ModuleId)
				{
					for (const UFloorConnectorComponent* Connector : It->GetConnectors())
					{
						if (Connector->ConnectorId == ConnectorId)
						{
							return Connector->GetComponentLocation();
						}
					}
				}
			}
			return FVector(1.e6f);
		};
		TestTrue(TEXT("HUB.N meets STAIR.S"), ConnectorLocation(TEXT("TMAP_HUB"), TEXT("N")).Equals(ConnectorLocation(TEXT("TMAP_STAIR"), TEXT("S")), 1.f));
		TestTrue(TEXT("STAIR.S2 meets UPPER.N"), ConnectorLocation(TEXT("TMAP_STAIR"), TEXT("S2")).Equals(ConnectorLocation(TEXT("TMAP_UPPER"), TEXT("N")), 1.f));
	});

	// P3-08: AREA01 縦切り（08 AREA01 詳細設計）。内容はテストワールド版 LostFloor.Area01 で確かめ、ここでは保存されたマップの中身だけ見る
	It(TEXT("Area01"), [this]()
	{
		FLoadedMap Map(TEXT("/Game/Levels/AREA01/Lvl_A01_Maintenance"));
		if (!TestNotNull(TEXT("world"), Map.World))
		{
			return;
		}
		TestEqual(TEXT("managers"), Map.Count<AFloorStructureManager>(), 6);
		TestEqual(TEXT("modules"), Map.Count<AFloorModule>(), 23);
		TestEqual(TEXT("events"), Map.Count<AFloorStructureEvent>(), 2);
		TestEqual(TEXT("checkpoints"), Map.Count<AFloorCheckpoint>(), 5);
		TestEqual(TEXT("player start"), Map.Count<APlayerStart>(), 1);
		TestEqual(TEXT("area settings"), Map.Count<AFloorAreaSettings>(), 1);
		// Layout はアセットとして保存されている（一時オブジェクトではない）
		for (TActorIterator<AFloorStructureManager> It(Map.World); It; ++It)
		{
			for (const TObjectPtr<UFloorLayoutData>& Layout : It->AvailableLayouts)
			{
				TestTrue(TEXT("layout asset"), Layout && Layout->GetPathName().StartsWith(TEXT("/Game/Data/Layouts/AREA01/")));
			}
		}
		for (TActorIterator<AFloorStructureEvent> It(Map.World); It; ++It)
		{
			TestTrue(TEXT("event layout asset"), It->Layout && It->Layout->GetPathName().StartsWith(TEXT("/Game/Data/Layouts/AREA01/")));
		}
	});
}
