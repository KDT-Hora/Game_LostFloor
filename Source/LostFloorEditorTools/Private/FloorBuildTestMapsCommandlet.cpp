// LOST FLOOR - テストマップと Layout アセットを生成するコマンドレット（T14, LF-DEV-010）
// 04_Phase1_実装計画 §3 のマップを Content/Levels/Test/ に、Layout を Content/Data/Layouts/ に作る（既存は上書き）。
//
//   UnrealEditor-Cmd.exe LostFloor.uproject -run=FloorBuildTestMaps -unattended -nopause
//
// 配置は全て決定書の座標規約（+X=東, +Y=北, 1スロット400cm, 段450cm）。A01P01 は 03_初期パズル詳細設計と同じ。

#include "FloorBuildTestMapsCommandlet.h"
#include "FloorArea01Builder.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorConnectorComponent.h"
#include "Structure/FloorLayoutData.h"
#include "Power/FloorPowerNodeComponent.h"
#include "Facility/FloorDoor.h"
#include "Gameplay/FloorTerminals.h"
#include "Gameplay/FloorCheckpoint.h"
#include "Gameplay/FloorText.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/PlayerStart.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/PackageName.h"
#include "HAL/FileManager.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogFloorBuildMaps, Log, All);

namespace
{
	const FVector East(200.f, 0.f, 0.f);
	const FVector West(-200.f, 0.f, 0.f);
	const FVector North(0.f, 200.f, 0.f);
	const FVector South(0.f, -200.f, 0.f);

	FVector SlotLocation(const FIntVector& Slot)
	{
		return FVector(Slot.X * 400.f, Slot.Y * 400.f, Slot.Z * 450.f);
	}

	bool SaveAsset(UPackage* Package, UObject* Asset, const FString& Extension)
	{
		Package->MarkPackageDirty();
		FAssetRegistryModule::AssetCreated(Asset);
		const FString FileName = FPackageName::LongPackageNameToFilename(Package->GetName(), Extension);
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bOk = UPackage::SavePackage(Package, Asset, *FileName, Args);
		UE_LOG(LogFloorBuildMaps, Display, TEXT("Save %s -> %s"), *FileName, bOk ? TEXT("OK") : TEXT("FAILED"));
		return bOk;
	}

	/** 既存ファイルを消してから空のパッケージを作る（作り直し。既存を読み込むと名前が衝突する） */
	UPackage* CreateFreshPackage(const FString& PackageName, const FString& Extension)
	{
		IFileManager::Get().Delete(*FPackageName::LongPackageNameToFilename(PackageName, Extension), false, true, true);
		return CreatePackage(*PackageName);
	}

	/** 1枚のマップを組み立てる */
	class FMapBuilder
	{
	public:
		FMapBuilder(const FString& InMapName, const TCHAR* Folder = TEXT("/Game/Levels/Test"))
			: MapName(InMapName)
		{
			Package = CreateFreshPackage(FString::Printf(TEXT("%s/%s"), Folder, *MapName), FPackageName::GetMapPackageExtension());
			World = UWorld::CreateWorld(EWorldType::Editor, false, FName(*MapName), Package, true);
			World->SetFlags(RF_Public | RF_Standalone);
			AddEnvironment();
		}

		~FMapBuilder()
		{
			if (World)
			{
				World->DestroyWorld(false);
				World->RemoveFromRoot();
			}
		}

		bool Save() { return SaveAsset(Package, World, FPackageName::GetMapPackageExtension()); }

		template <typename T>
		T* Spawn(const FVector& Location, const FRotator& Rotation = FRotator::ZeroRotator, const TCHAR* Label = nullptr)
		{
			T* Actor = World->SpawnActor<T>(Location, Rotation);
			if (Actor && Label)
			{
				Actor->SetActorLabel(Label);
			}
			return Actor;
		}

		AFloorModule* Module(FName ZoneId, const TCHAR* Id, const FIntVector& Slot, bool bMovable, TArray<FIntVector> Allowed = {})
		{
			AFloorModule* M = Spawn<AFloorModule>(SlotLocation(Slot), FRotator::ZeroRotator, Id);
			M->ModuleId = Id;
			M->ZoneId = ZoneId;
			M->bIsMovable = bMovable;
			M->AllowedSlots = MoveTemp(Allowed);
			return M;
		}

		template <typename T>
		T* AddComponent(AActor* Owner, const FString& Name)
		{
			T* Comp = NewObject<T>(Owner, MakeUniqueObjectName(Owner, T::StaticClass(), FName(*Name)), RF_Transactional);
			Comp->CreationMethod = EComponentCreationMethod::Instance;
			Comp->SetupAttachment(Owner->GetRootComponent());
			Owner->AddInstanceComponent(Comp);
			Comp->RegisterComponent();
			return Comp;
		}

		UFloorConnectorComponent* Connector(AFloorModule* M, const TCHAR* Id, const FVector& Local)
		{
			UFloorConnectorComponent* C = AddComponent<UFloorConnectorComponent>(M, FString(TEXT("Connector_")) + Id);
			C->ConnectorId = Id;
			C->SetRelativeLocationAndRotation(Local, Local.Rotation());
			return C;
		}

		UFloorPowerNodeComponent* Power(AActor* Owner, const TCHAR* Id, EFloorPowerNodeType Type, bool bOn, TArray<FName> Links, FName Bound = NAME_None)
		{
			UFloorPowerNodeComponent* N = AddComponent<UFloorPowerNodeComponent>(Owner, FString(TEXT("Power_")) + Id);
			N->NodeId = Id;
			N->NodeType = Type;
			N->bInitiallyOn = bOn;
			N->InternalLinks = MoveTemp(Links);
			N->BoundConnectorId = Bound;
			return N;
		}

		/** 電動扉（接続口の所有側モジュールに付ける, Q-10） */
		AFloorDoor* PoweredDoor(AFloorModule* M, const TCHAR* DoorId, const TCHAR* ConnectorId, const FVector& Local, EFloorDoorFailState FailState)
		{
			AFloorDoor* Door = Spawn<AFloorDoor>(M->GetActorLocation() + Local, Local.Rotation(), DoorId);
			Door->DoorId = DoorId;
			Door->DoorType = EFloorDoorType::Powered;
			Door->ConnectorId = ConnectorId;
			Door->PowerConsumerNodeId = FName(FString(TEXT("CONS_")) + DoorId);
			Door->FailState = FailState;
			Door->AttachToActor(M, FAttachmentTransformRules::KeepWorldTransform);
			Power(Door, *Door->PowerConsumerNodeId.ToString(), EFloorPowerNodeType::Consumer, false, {});
			return Door;
		}

		/** モジュール内の床に置く端末（Local はモジュール中心から, Yaw は操作面の向き） */
		template <typename T>
		T* Terminal(AFloorModule* M, FName ZoneId, const TCHAR* TextKey, const FVector& Local, float Yaw)
		{
			T* Term = Spawn<T>(M->GetActorLocation() + Local, FRotator(0.f, Yaw, 0.f), TextKey);
			Term->ZoneId = ZoneId;
			Term->DisplayName = FloorText::Get(TextKey);
			Term->AttachToActor(M, FAttachmentTransformRules::KeepWorldTransform);
			return Term;
		}

		AFloorStructureManager* Manager(FName ZoneId, TArray<UFloorLayoutData*> Layouts)
		{
			AFloorStructureManager* Mgr = Spawn<AFloorStructureManager>(FVector(0.f, 0.f, 600.f), FRotator::ZeroRotator, *FString::Printf(TEXT("Manager_%s"), *ZoneId.ToString()));
			Mgr->ZoneId = ZoneId;
			for (UFloorLayoutData* Layout : Layouts)
			{
				Mgr->AvailableLayouts.Add(Layout);
			}
			return Mgr;
		}

		/** 開始位置（モジュール中心からのオフセット、足元 z=0） */
		void PlayerStart(const FVector& Location, float Yaw)
		{
			Spawn<APlayerStart>(Location + FVector(0.f, 0.f, 100.f), FRotator(0.f, Yaw, 0.f), TEXT("PlayerStart"));
		}

		/** LF_Prop タグ付きの物理小物（Actor追従の確認, LF-TST-022） */
		void PhysicsProp(const FVector& Location, const TCHAR* Label)
		{
			AStaticMeshActor* Prop = Spawn<AStaticMeshActor>(Location, FRotator::ZeroRotator, Label);
			UStaticMeshComponent* Mesh = Prop->GetStaticMeshComponent();
			Mesh->SetMobility(EComponentMobility::Movable);
			Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Mesh->SetWorldScale3D(FVector(0.4f));
			Mesh->SetSimulatePhysics(true);
			Prop->Tags.Add(TEXT("LF_Prop"));
		}

		UWorld* World = nullptr;

	private:
		void AddEnvironment()
		{
			ADirectionalLight* Sun = Spawn<ADirectionalLight>(FVector(0.f, 0.f, 1000.f), FRotator(-50.f, -30.f, 0.f), TEXT("Sun"));
			Sun->GetComponent()->SetMobility(EComponentMobility::Movable);
			Sun->GetComponent()->SetIntensity(6.f);
			if (UDirectionalLightComponent* Dir = Cast<UDirectionalLightComponent>(Sun->GetComponent()))
			{
				Dir->SetAtmosphereSunLight(true);
			}
			ASkyLight* Sky = Spawn<ASkyLight>(FVector(0.f, 0.f, 1200.f), FRotator::ZeroRotator, TEXT("SkyLight"));
			Sky->GetLightComponent()->SetMobility(EComponentMobility::Movable);
			Sky->GetLightComponent()->bRealTimeCapture = true;
			Spawn<ASkyAtmosphere>(FVector::ZeroVector, FRotator::ZeroRotator, TEXT("SkyAtmosphere"));
			Spawn<AExponentialHeightFog>(FVector(0.f, 0.f, -500.f), FRotator::ZeroRotator, TEXT("HeightFog"));

			// 施設の下の地面（見た目のみ）
			AStaticMeshActor* Ground = Spawn<AStaticMeshActor>(FVector(800.f, 400.f, -400.f), FRotator::ZeroRotator, TEXT("Ground"));
			Ground->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Ground->SetActorScale3D(FVector(60.f, 60.f, 1.f));
		}

		FString MapName;
		UPackage* Package = nullptr;
	};

	/** Layout アセット（DA_Layout_<ZoneId>_<P番号>, 決定書 §3） */
	struct FLayoutSpec
	{
		FName ModuleId;
		FIntVector Slot;
		int32 Phase = 0;
		TArray<FIntVector> Waypoints;
	};

	UFloorLayoutData* MakeLayoutAsset(const TCHAR* AssetName, const TCHAR* LayoutId, FName ZoneId, const TCHAR* TextKey, TArray<FLayoutSpec> Placements,
		TArray<FName> Required = {}, TArray<FName> ExpectedBlocked = {}, TMap<FName, FString> AllowedIsolated = {})
	{
		UPackage* Package = CreateFreshPackage(FString::Printf(TEXT("/Game/Data/Layouts/%s"), AssetName), FPackageName::GetAssetPackageExtension());
		UFloorLayoutData* Layout = NewObject<UFloorLayoutData>(Package, AssetName, RF_Public | RF_Standalone);
		Layout->LayoutId = LayoutId;
		Layout->ZoneId = ZoneId;
		Layout->DisplayName = FloorText::Get(TextKey);
		for (const FLayoutSpec& Spec : Placements)
		{
			FFloorModulePlacement& P = Layout->Placements.AddDefaulted_GetRef();
			P.ModuleId = Spec.ModuleId;
			P.TargetSlot = Spec.Slot;
			P.MovePhase = Spec.Phase;
			P.WaypointSlots = Spec.Waypoints;
		}
		Layout->RequiredDestinations = MoveTemp(Required);
		Layout->ExpectedBlockedDestinations = MoveTemp(ExpectedBlocked);
		Layout->AllowedIsolatedModules = MoveTemp(AllowedIsolated);
		SaveAsset(Package, Layout, FPackageName::GetAssetPackageExtension());
		return Layout;
	}

	/** テストマップ用: 区画の移動・遠方モジュールは孤立してよい（ハブから見て繋がらない配置を試すため, LF-CON-012） */
	TMap<FName, FString> TestIsolated(const TArray<FName>& Ids)
	{
		TMap<FName, FString> Map;
		for (const FName& Id : Ids)
		{
			Map.Add(Id, TEXT("テストマップ: 孤立する配置を確認するため"));
		}
		return Map;
	}

	// ------------------------------------------------------------ Lvl_Test_Core4（初期パズル A01P01）
	bool BuildCore4()
	{
		const FName Zone(TEXT("A01P01"));
		const FName A(TEXT("A01P01_A_START")), B(TEXT("A01P01_B_CORRIDOR")), C(TEXT("A01P01_C_POWER")), D(TEXT("A01P01_D_CONTROL"));
		const TMap<FName, FString> IsoCD = { { C, TEXT("C が北/中央にある間は D まで繋がらない（03 §4）") }, { D, TEXT("同上") } };

		UFloorLayoutData* P0 = MakeLayoutAsset(TEXT("DA_Layout_A01P01_P0"), TEXT("A01P01_P0_CURRENT"), Zone, TEXT("LAYOUT_A01P01_P0"),
			{ { B, FIntVector(1, 0, 0) }, { C, FIntVector(2, 1, 0) } }, { D }, {}, IsoCD);
		UFloorLayoutData* P1 = MakeLayoutAsset(TEXT("DA_Layout_A01P01_P1"), TEXT("A01P01_P1_ROUTE_OPEN"), Zone, TEXT("LAYOUT_A01P01_P1"),
			{ { B, FIntVector(1, 0, 0) }, { C, FIntVector(2, 0, 0) } }, { D }, { D });
		UFloorLayoutData* P2 = MakeLayoutAsset(TEXT("DA_Layout_A01P01_P2"), TEXT("A01P01_P2_ROUTE_CLOSED"), Zone, TEXT("LAYOUT_A01P01_P2"),
			{ { B, FIntVector(1, 0, 0) }, { C, FIntVector(2, 2, 0) } }, { D }, {}, IsoCD);

		FMapBuilder Map(TEXT("Lvl_Test_Core4"));
		AFloorModule* MA = Map.Module(Zone, *A.ToString(), FIntVector(0, 0, 0), false);
		AFloorModule* MB = Map.Module(Zone, *B.ToString(), FIntVector(1, 0, 0), true, { FIntVector(1, 0, 0) });
		AFloorModule* MC = Map.Module(Zone, *C.ToString(), FIntVector(2, 1, 0), true, { FIntVector(2, 0, 0), FIntVector(2, 1, 0), FIntVector(2, 2, 0) });
		AFloorModule* MD = Map.Module(Zone, *D.ToString(), FIntVector(3, 0, 0), false);
		MA->Purpose = FloorText::Get(TEXT("PURPOSE_Start")); // LF-SCN-003
		MB->Purpose = FloorText::Get(TEXT("PURPOSE_Corridor"));
		MC->Purpose = FloorText::Get(TEXT("PURPOSE_Power"));
		MD->Purpose = FloorText::Get(TEXT("PURPOSE_Control"));
		Map.Connector(MA, TEXT("E"), East);
		Map.Connector(MB, TEXT("W"), West);
		Map.Connector(MB, TEXT("E"), East);
		Map.Connector(MC, TEXT("W"), West);
		Map.Connector(MC, TEXT("E"), East);
		Map.Connector(MD, TEXT("W"), West);

		// 電力（決定書 §2.1）と DOOR_CD（D 所有, FailState=Hold）
		Map.Power(MC, TEXT("PS_C"), EFloorPowerNodeType::Source, false, { TEXT("PC_C_E") });
		Map.Power(MC, TEXT("PC_C_E"), EFloorPowerNodeType::Connector, false, {}, TEXT("E"));
		Map.Power(MD, TEXT("PC_D_W"), EFloorPowerNodeType::Connector, false, { TEXT("CONS_DOOR_CD") }, TEXT("W"));
		Map.PoweredDoor(MD, TEXT("DOOR_CD"), TEXT("W"), West, EFloorDoorFailState::Hold);

		// 端末（03 §3）: TERM_A_STRUCT は A の入口側（西）壁面、TERM_C_POWER は C の電源盤（北壁）
		Map.Terminal<AFloorStructureTerminal>(MA, Zone, TEXT("TERM_A01P01_STRUCT"), FVector(-150.f, 120.f, 0.f), 0.f);
		AFloorPowerTerminal* PowerTerm = Map.Terminal<AFloorPowerTerminal>(MC, Zone, TEXT("TERM_A01P01_POWER"), FVector(0.f, 150.f, 0.f), -90.f);
		PowerTerm->NodeId = TEXT("PS_C");

		AFloorGoal* Goal = Map.Spawn<AFloorGoal>(MD->GetActorLocation() + FVector(60.f, 0.f, 150.f), FRotator::ZeroRotator, TEXT("GOAL_D_CONTROL"));
		Goal->ZoneId = Zone;
		Goal->ObjectiveText = FloorText::Get(TEXT("OBJ_A01P01"));
		Goal->AttachToActor(MD, FAttachmentTransformRules::KeepWorldTransform);

		Map.PhysicsProp(MC->GetActorLocation() + FVector(-80.f, -80.f, 40.f), TEXT("PROP_C_Crate"));
		Map.PlayerStart(FVector(-100.f, 0.f, 0.f), 0.f);
		Map.Manager(Zone, { P0, P1, P2 });
		return Map.Save();
	}

	// ------------------------------------------------------------ Lvl_Test_Anchor（構造固定）
	bool BuildAnchor()
	{
		const FName Zone(TEXT("TANC"));
		const FName H(TEXT("TANC_HUB")), M1(TEXT("TANC_M1")), M2(TEXT("TANC_M2")), M3(TEXT("TANC_M3"));
		// M1 は x=1 の縦レーン、M2 は y=1 の横レーンで (1,1) を共有する。M3 は y=0 の横レーン
		UFloorLayoutData* LA = MakeLayoutAsset(TEXT("DA_Layout_TANC_A"), TEXT("TANC_A_M1_NORTH"), Zone, TEXT("LAYOUT_TANC_A"),
			{ { M1, FIntVector(1, 1, 0), 1 }, { M2, FIntVector(2, 1, 0) }, { M3, FIntVector(3, 0, 0) } }, {}, {}, TestIsolated({ M1, M2, M3 }));
		UFloorLayoutData* LB = MakeLayoutAsset(TEXT("DA_Layout_TANC_B"), TEXT("TANC_B_M2_WEST"), Zone, TEXT("LAYOUT_TANC_B"),
			{ { M1, FIntVector(1, 0, 0) }, { M2, FIntVector(1, 1, 0), 1 }, { M3, FIntVector(2, 0, 0) } }, {}, {}, TestIsolated({ M1, M2, M3 }));

		FMapBuilder Map(TEXT("Lvl_Test_Anchor"));
		AFloorModule* MH = Map.Module(Zone, *H.ToString(), FIntVector(0, 0, 0), false);
		AFloorModule* MM1 = Map.Module(Zone, *M1.ToString(), FIntVector(1, 0, 0), true, { FIntVector(1, 0, 0), FIntVector(1, 1, 0) });
		AFloorModule* MM2 = Map.Module(Zone, *M2.ToString(), FIntVector(2, 1, 0), true, { FIntVector(1, 1, 0), FIntVector(2, 1, 0) });
		AFloorModule* MM3 = Map.Module(Zone, *M3.ToString(), FIntVector(2, 0, 0), true, { FIntVector(2, 0, 0), FIntVector(3, 0, 0) });
		MM1->bHasAnchorPoint = true; // 固定ポイント付き（LF-ANC-002）
		MM1->BlockoutColor = FLinearColor(0.7f, 0.45f, 0.1f);
		MM3->bHasAnchorPoint = true; // 2つ目の固定で上限を確認する（LF-TST-007）
		MM3->BlockoutColor = FLinearColor(0.7f, 0.45f, 0.1f);
		Map.Connector(MH, TEXT("E"), East);
		Map.Connector(MM1, TEXT("W"), West);
		Map.Connector(MM1, TEXT("E"), East);
		Map.Connector(MM2, TEXT("W"), West);
		Map.Connector(MM3, TEXT("W"), West);

		Map.Terminal<AFloorStructureTerminal>(MH, Zone, TEXT("TEST_Terminal"), FVector(-150.f, 120.f, 0.f), 0.f);
		AFloorAnchorTerminal* Anchor1 = Map.Terminal<AFloorAnchorTerminal>(MH, Zone, TEXT("TEST_AnchorM1"), FVector(-150.f, -120.f, 0.f), 0.f);
		Anchor1->ModuleId = M1;
		AFloorAnchorTerminal* Anchor3 = Map.Terminal<AFloorAnchorTerminal>(MH, Zone, TEXT("TEST_AnchorM3"), FVector(0.f, -150.f, 0.f), 90.f);
		Anchor3->ModuleId = M3;
		Map.PlayerStart(FVector(-60.f, 0.f, 0.f), 0.f);
		Map.Manager(Zone, { LA, LB });
		return Map.Save();
	}

	// ------------------------------------------------------------ Lvl_Test_Sweep（掃引衝突・移動順序）
	bool BuildSweep()
	{
		const FName Zone(TEXT("TSWP"));
		const FName H(TEXT("TSWP_HUB")), S1(TEXT("TSWP_S1")), S2(TEXT("TSWP_S2")), F(TEXT("TSWP_FIXED"));
		// S1 は x=1 を南北に、S2 は y=1 を東西に動き、どちらも (1,1) を通る。F は S2 の延長上の静止モジュール
		UFloorLayoutData* LSame = MakeLayoutAsset(TEXT("DA_Layout_TSWP_Same"), TEXT("TSWP_CROSS_SAME_PHASE"), Zone, TEXT("LAYOUT_TSWP_Same"),
			{ { S1, FIntVector(1, 2, 0) }, { S2, FIntVector(2, 1, 0) } }, {}, {}, TestIsolated({ S1, S2, F }));
		UFloorLayoutData* LPhased = MakeLayoutAsset(TEXT("DA_Layout_TSWP_Phased"), TEXT("TSWP_CROSS_PHASED"), Zone, TEXT("LAYOUT_TSWP_Phased"),
			{ { S1, FIntVector(1, 2, 0) }, { S2, FIntVector(2, 1, 0), 1 } }, {}, {}, TestIsolated({ S1, S2, F }));
		UFloorLayoutData* LBack = MakeLayoutAsset(TEXT("DA_Layout_TSWP_Back"), TEXT("TSWP_BACK"), Zone, TEXT("LAYOUT_TSWP_Back"),
			{ { S1, FIntVector(1, 0, 0) }, { S2, FIntVector(0, 1, 0), 1 } }, {}, {}, TestIsolated({ S1, S2, F }));
		UFloorLayoutData* LStatic = MakeLayoutAsset(TEXT("DA_Layout_TSWP_Static"), TEXT("TSWP_THROUGH_FIXED"), Zone, TEXT("LAYOUT_TSWP_Static"),
			{ { S1, FIntVector(1, 0, 0) }, { S2, FIntVector(4, 1, 0) } }, {}, {}, TestIsolated({ S1, S2, F }));

		FMapBuilder Map(TEXT("Lvl_Test_Sweep"));
		AFloorModule* MH = Map.Module(Zone, *H.ToString(), FIntVector(0, 0, 0), false);
		AFloorModule* MS1 = Map.Module(Zone, *S1.ToString(), FIntVector(1, 0, 0), true, { FIntVector(1, 0, 0), FIntVector(1, 2, 0) });
		Map.Module(Zone, *S2.ToString(), FIntVector(0, 1, 0), true, { FIntVector(0, 1, 0), FIntVector(2, 1, 0), FIntVector(4, 1, 0) });
		Map.Module(Zone, *F.ToString(), FIntVector(3, 1, 0), false);
		Map.Connector(MH, TEXT("E"), East);
		Map.Connector(MS1, TEXT("W"), West);

		Map.Terminal<AFloorStructureTerminal>(MH, Zone, TEXT("TEST_Terminal"), FVector(-150.f, 120.f, 0.f), 0.f);
		Map.PlayerStart(FVector(-60.f, -60.f, 0.f), 45.f);
		AFloorStructureManager* Mgr = Map.Manager(Zone, { LSame, LPhased, LBack, LStatic });
		Mgr->bValidateOnBeginPlay = false; // CROSS_SAME_PHASE / THROUGH_FIXED は拒否を確認するための故意の不正 Layout
		return Map.Save();
	}

	// ------------------------------------------------------------ Lvl_Test_Power（電力伝播・FailState）
	bool BuildPower()
	{
		const FName Zone(TEXT("TPWR"));
		const FName R1(TEXT("TPWR_R1")), M(TEXT("TPWR_LINK")), R2(TEXT("TPWR_R2")), R3(TEXT("TPWR_R3"));
		UFloorLayoutData* LOn = MakeLayoutAsset(TEXT("DA_Layout_TPWR_Connect"), TEXT("TPWR_CONNECT"), Zone, TEXT("LAYOUT_TPWR_Connect"),
			{ { M, FIntVector(1, 0, 0) } }, {}, {}, TestIsolated({ M, R2, R3 }));
		UFloorLayoutData* LOff = MakeLayoutAsset(TEXT("DA_Layout_TPWR_Disconnect"), TEXT("TPWR_DISCONNECT"), Zone, TEXT("LAYOUT_TPWR_Disconnect"),
			{ { M, FIntVector(1, 1, 0) } }, {}, {}, TestIsolated({ M, R2, R3 }));

		FMapBuilder Map(TEXT("Lvl_Test_Power"));
		AFloorModule* MR1 = Map.Module(Zone, *R1.ToString(), FIntVector(0, 0, 0), false);
		AFloorModule* MM = Map.Module(Zone, *M.ToString(), FIntVector(1, 0, 0), true, { FIntVector(1, 0, 0), FIntVector(1, 1, 0) });
		AFloorModule* MR2 = Map.Module(Zone, *R2.ToString(), FIntVector(2, 0, 0), false);
		AFloorModule* MR3 = Map.Module(Zone, *R3.ToString(), FIntVector(3, 0, 0), false);
		Map.Connector(MR1, TEXT("E"), East);
		Map.Connector(MM, TEXT("W"), West);
		Map.Connector(MM, TEXT("E"), East);
		Map.Connector(MR2, TEXT("W"), West);
		Map.Connector(MR2, TEXT("E"), East);
		Map.Connector(MR3, TEXT("W"), West);

		// Source → Switch → Connector ⇄ (LINK 内で中継) ⇄ R2 の Connector → 扉2つの Consumer
		Map.Power(MR1, TEXT("PS_R1"), EFloorPowerNodeType::Source, true, { TEXT("SW_R1") });
		Map.Power(MR1, TEXT("SW_R1"), EFloorPowerNodeType::Switch, false, { TEXT("PC_R1_E") });
		Map.Power(MR1, TEXT("PC_R1_E"), EFloorPowerNodeType::Connector, false, {}, TEXT("E"));
		Map.Power(MM, TEXT("PC_LINK_W"), EFloorPowerNodeType::Connector, false, { TEXT("PC_LINK_E") }, TEXT("W"));
		Map.Power(MM, TEXT("PC_LINK_E"), EFloorPowerNodeType::Connector, false, {}, TEXT("E"));
		Map.Power(MR2, TEXT("PC_R2_W"), EFloorPowerNodeType::Connector, false, { TEXT("CONS_DOOR_R2_W"), TEXT("CONS_DOOR_R2_E") }, TEXT("W"));
		// 閉じた DOOR_R2_W 越しでも電力は伝わる（GR-02）。給電停止時: W は Hold、E は Close
		Map.PoweredDoor(MR2, TEXT("DOOR_R2_W"), TEXT("W"), West, EFloorDoorFailState::Hold);
		Map.PoweredDoor(MR2, TEXT("DOOR_R2_E"), TEXT("E"), East, EFloorDoorFailState::Close);

		AFloorPowerTerminal* Source = Map.Terminal<AFloorPowerTerminal>(MR1, Zone, TEXT("TEST_Source"), FVector(-150.f, 120.f, 0.f), 0.f);
		Source->NodeId = TEXT("PS_R1");
		AFloorPowerTerminal* Switch = Map.Terminal<AFloorPowerTerminal>(MR1, Zone, TEXT("TEST_Switch"), FVector(-150.f, -120.f, 0.f), 0.f);
		Switch->NodeId = TEXT("SW_R1");
		Map.Terminal<AFloorStructureTerminal>(MR1, Zone, TEXT("TEST_Terminal"), FVector(0.f, 150.f, 0.f), -90.f);
		Map.PlayerStart(FVector(-60.f, 0.f, 0.f), 0.f);
		Map.Manager(Zone, { LOn, LOff });
		return Map.Save();
	}

	// ------------------------------------------------------------ Lvl_Test_MapUI（2 階層の構造マップ確認, P2-08）
	bool BuildMapUI()
	{
		const FName Zone(TEXT("TMAP"));
		const FName Hub(TEXT("TMAP_HUB")), Hall(TEXT("TMAP_HALL")), Lift(TEXT("TMAP_LIFT")), Annex(TEXT("TMAP_ANNEX")), Upper(TEXT("TMAP_UPPER")), Store(TEXT("TMAP_STORE"));
		// 1F: HUB - HALL - LIFT - ANNEX。2F: UPPER（HALL の真上）- [LIFT 上昇時] - STORE
		const TMap<FName, FString> Iso = TestIsolated({ Lift, Annex, Upper, Store });
		UFloorLayoutData* Down = MakeLayoutAsset(TEXT("DA_Layout_TMAP_Down"), TEXT("TMAP_LIFT_DOWN"), Zone, TEXT("LAYOUT_TMAP_Down"),
			{ { Lift, FIntVector(2, 0, 0) } }, {}, {}, Iso);
		UFloorLayoutData* Up = MakeLayoutAsset(TEXT("DA_Layout_TMAP_Up"), TEXT("TMAP_LIFT_UP"), Zone, TEXT("LAYOUT_TMAP_Up"),
			{ { Lift, FIntVector(2, 0, 1) } }, {}, {}, Iso);

		FMapBuilder Map(TEXT("Lvl_Test_MapUI"));
		AFloorModule* MHub = Map.Module(Zone, *Hub.ToString(), FIntVector(0, 0, 0), false);
		AFloorModule* MHall = Map.Module(Zone, *Hall.ToString(), FIntVector(1, 0, 0), false);
		AFloorModule* MLift = Map.Module(Zone, *Lift.ToString(), FIntVector(2, 0, 0), true, { FIntVector(2, 0, 0), FIntVector(2, 0, 1) });
		AFloorModule* MAnnex = Map.Module(Zone, *Annex.ToString(), FIntVector(3, 0, 0), false);
		AFloorModule* MUpper = Map.Module(Zone, *Upper.ToString(), FIntVector(1, 0, 1), false);
		AFloorModule* MStore = Map.Module(Zone, *Store.ToString(), FIntVector(3, 0, 1), false);
		// 用途（LF-SCN-003）
		MHub->Purpose = FloorText::Get(TEXT("PURPOSE_Start"));
		MHall->Purpose = FloorText::Get(TEXT("PURPOSE_Corridor"));
		MLift->Purpose = FloorText::Get(TEXT("PURPOSE_Lift"));
		MAnnex->Purpose = FloorText::Get(TEXT("PURPOSE_Annex"));
		MUpper->Purpose = FloorText::Get(TEXT("PURPOSE_Observation"));
		MStore->Purpose = FloorText::Get(TEXT("PURPOSE_Storage"));
		MLift->BlockoutColor = FLinearColor(0.7f, 0.45f, 0.1f);

		Map.Connector(MHub, TEXT("E"), East);
		Map.Connector(MHall, TEXT("W"), West);
		Map.Connector(MHall, TEXT("E"), East);
		Map.Connector(MLift, TEXT("W"), West);
		Map.Connector(MLift, TEXT("E"), East);
		Map.Connector(MAnnex, TEXT("W"), West);
		// 2F: UPPER.E は片方向（出るだけ）で凡例の矢印を確認する（LF-UI-005）
		Map.Connector(MUpper, TEXT("E"), East)->TraversalDirection = EFloorTraversalDirection::OutgoingOnly;
		Map.Connector(MStore, TEXT("W"), West);

		// 階段室（K-10 / LF-PLY-006）: HUB の北。1F の北半分に階段（西端の踊り場から東へ上る）、2F の南半分が床。2F の東側から UPPER の北へ出る
		AFloorModule* MStair = Map.Module(Zone, TEXT("TMAP_STAIR"), FIntVector(0, 1, 0), false);
		MStair->FootprintCells = { FIntVector(0, 0, 0), FIntVector(1, 0, 0), FIntVector(0, 0, 1), FIntVector(1, 0, 1) };
		MStair->Purpose = FloorText::Get(TEXT("PURPOSE_Stair"));
		FFloorStairDesc& Stair = MStair->Stairs.AddDefaulted_GetRef();
		Stair.Start = FVector(-50.f, 85.f, 0.f);    // 西側に 1F の踊り場（120cm）を残す
		Stair.DirectionYawSteps = 0;                 // 東へ上る
		Stair.Length = 620.f;                        // 東の壁の内側まで（15 段, 踏面 41cm, 蹴上げ 30cm）
		Stair.Width = 170.f;                         // 北の壁の内側まで
		Map.Connector(MHub, TEXT("N"), North);
		Map.Connector(MStair, TEXT("S"), South);
		Map.Connector(MStair, TEXT("S2"), FVector(400.f, -200.f, 450.f))->SetRelativeRotation(South.Rotation());
		Map.Connector(MUpper, TEXT("N"), North);
		MStair->RebuildBlockout();

		// 電力ロック: LIFT の電源（初期 OFF）→ LIFT.E ⇄ ANNEX.W → ANNEX の電動扉（LF-UI-005 の電力ロック表示）
		Map.Power(MLift, TEXT("PS_LIFT"), EFloorPowerNodeType::Source, false, { TEXT("PC_LIFT_E") });
		Map.Power(MLift, TEXT("PC_LIFT_E"), EFloorPowerNodeType::Connector, false, {}, TEXT("E"));
		Map.Power(MAnnex, TEXT("PC_ANNEX_W"), EFloorPowerNodeType::Connector, false, { TEXT("CONS_DOOR_ANNEX") }, TEXT("W"));
		Map.PoweredDoor(MAnnex, TEXT("DOOR_ANNEX"), TEXT("W"), West, EFloorDoorFailState::Close);
		// 権限ロック: STORE.W は権限 9 が必要（プレイヤーは 0, LF-DR-005）
		AFloorDoor* StoreDoor = Map.Spawn<AFloorDoor>(MStore->GetActorLocation() + West, West.Rotation(), TEXT("DOOR_STORE"));
		StoreDoor->DoorId = TEXT("DOOR_STORE");
		StoreDoor->DoorType = EFloorDoorType::AccessLocked;
		StoreDoor->ConnectorId = TEXT("W");
		StoreDoor->RequiredAccessLevel = 9;
		StoreDoor->AttachToActor(MStore, FAttachmentTransformRules::KeepWorldTransform);

		Map.Terminal<AFloorStructureTerminal>(MHub, Zone, TEXT("TEST_Terminal"), FVector(-150.f, 120.f, 0.f), 0.f);
		AFloorPowerTerminal* LiftPower = Map.Terminal<AFloorPowerTerminal>(MLift, Zone, TEXT("TEST_LiftPower"), FVector(0.f, 150.f, 0.f), -90.f);
		LiftPower->NodeId = TEXT("PS_LIFT");
		AFloorCheckpoint* Checkpoint = Map.Spawn<AFloorCheckpoint>(MHall->GetActorLocation(), FRotator(0.f, 0.f, 0.f), TEXT("CP_TMAP_HALL"));
		Checkpoint->CheckpointId = TEXT("CP_TMAP_HALL");
		Checkpoint->AttachToActor(MHall, FAttachmentTransformRules::KeepWorldTransform);
		Map.PlayerStart(FVector(-60.f, 0.f, 0.f), 0.f);
		Map.Manager(Zone, { Down, Up });
		return Map.Save();
	}
}

namespace
{
	// ------------------------------------------------------------ Lvl_A01_Maintenance（AREA01 縦切り, P3-08 / 08 AREA01 詳細設計）
	bool BuildArea01()
	{
		FMapBuilder Map(TEXT("Lvl_A01_Maintenance"), TEXT("/Game/Levels/AREA01"));
		FloorArea01::Build(Map.World, true);
		return Map.Save();
	}
}

int32 UFloorBuildTestMapsCommandlet::Main(const FString& Params)
{
	bool bOk = true;
	bOk &= BuildCore4();
	bOk &= BuildAnchor();
	bOk &= BuildSweep();
	bOk &= BuildPower();
	bOk &= BuildMapUI();
	bOk &= BuildArea01();
	UE_LOG(LogFloorBuildMaps, Display, TEXT("FloorBuildTestMaps: %s"), bOk ? TEXT("done") : TEXT("FAILED"));
	return bOk ? 0 : 1;
}
