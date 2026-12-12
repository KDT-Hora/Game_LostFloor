// LOST FLOOR - 自動テスト用のワールドと初期パズル A01P01 の組み立て

#include "Fixtures/FloorTestZone.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorConnectorComponent.h"
#include "Structure/FloorLayoutData.h"
#include "Power/FloorPowerNodeComponent.h"
#include "Facility/FloorDoor.h"

const FName FFloorA01P01Zone::ZoneId(TEXT("A01P01"));
const FName FFloorA01P01Zone::IdA(TEXT("A01P01_A_START"));
const FName FFloorA01P01Zone::IdB(TEXT("A01P01_B_CORRIDOR"));
const FName FFloorA01P01Zone::IdC(TEXT("A01P01_C_POWER"));
const FName FFloorA01P01Zone::IdD(TEXT("A01P01_D_CONTROL"));

FFloorTestWorld::FFloorTestWorld()
{
	World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("LostFloorTestWorld"));
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	World->SetBegunPlay(true);
	CachedFrameCounter = GFrameCounter;
}

FFloorTestWorld::~FFloorTestWorld()
{
	if (World)
	{
		World->BeginTearingDown();
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		World = nullptr;
		GFrameCounter = CachedFrameCounter;
	}
}

void FFloorTestWorld::Tick(float Seconds, float Step)
{
	for (float T = 0.f; T < Seconds; T += Step)
	{
		World->Tick(LEVELTICK_All, Step);
		++GFrameCounter; // ティック関数は同一フレームで再実行されないため、ゲーム同様にフレームを進める（AutomationCommon と同じ）
	}
}

bool FFloorTestWorld::TickUntil(TFunctionRef<bool()> Condition, float MaxSeconds, float Step)
{
	for (float T = 0.f; T < MaxSeconds; T += Step)
	{
		if (Condition())
		{
			return true;
		}
		World->Tick(LEVELTICK_All, Step);
		++GFrameCounter; // ティック関数は同一フレームで再実行されないため、ゲーム同様にフレームを進める（AutomationCommon と同じ）
	}
	return Condition();
}

namespace FloorTestBuild
{
	AFloorModule* SpawnModule(UWorld* World, FName ZoneId, FName ModuleId, const FIntVector& Slot, bool bMovable, TArray<FIntVector> AllowedSlots)
	{
		const FVector Location(Slot.X * 400.f, Slot.Y * 400.f, Slot.Z * 450.f);
		AFloorModule* Module = World->SpawnActor<AFloorModule>(Location, FRotator::ZeroRotator);
		Module->ModuleId = ModuleId;
		Module->ZoneId = ZoneId;
		Module->bIsMovable = bMovable;
		Module->AllowedSlots = MoveTemp(AllowedSlots);
		return Module;
	}

	UFloorConnectorComponent* AddConnector(AFloorModule* Module, FName ConnectorId, const FVector& LocalLocation, float LocalYaw)
	{
		UFloorConnectorComponent* Connector = NewObject<UFloorConnectorComponent>(Module, MakeUniqueObjectName(Module, UFloorConnectorComponent::StaticClass(), *FString::Printf(TEXT("Connector_%s"), *ConnectorId.ToString())));
		Connector->ConnectorId = ConnectorId;
		Connector->SetupAttachment(Module->GetRootComponent());
		Connector->SetRelativeLocationAndRotation(LocalLocation, FRotator(0.f, LocalYaw, 0.f));
		Module->AddInstanceComponent(Connector);
		Connector->RegisterComponent();
		return Connector;
	}

	UFloorPowerNodeComponent* AddPowerNode(AActor* Owner, FName NodeId, EFloorPowerNodeType Type, bool bInitiallyOn, TArray<FName> Links, FName BoundConnectorId)
	{
		UFloorPowerNodeComponent* Node = NewObject<UFloorPowerNodeComponent>(Owner, MakeUniqueObjectName(Owner, UFloorPowerNodeComponent::StaticClass(), *FString::Printf(TEXT("Power_%s"), *NodeId.ToString())));
		Node->NodeId = NodeId;
		Node->NodeType = Type;
		Node->bInitiallyOn = bInitiallyOn;
		Node->InternalLinks = MoveTemp(Links);
		Node->BoundConnectorId = BoundConnectorId;
		Node->SetupAttachment(Owner->GetRootComponent());
		Owner->AddInstanceComponent(Node);
		Node->RegisterComponent();
		return Node;
	}

	UFloorLayoutData* MakeLayout(FName LayoutId, FName ZoneId, TArray<TPair<FName, FIntVector>> Targets,
		TArray<FName> Required, TArray<FName> ExpectedBlocked, TArray<FName> AllowedIsolated)
	{
		UFloorLayoutData* Layout = NewObject<UFloorLayoutData>(GetTransientPackage(), LayoutId);
		Layout->LayoutId = LayoutId;
		Layout->ZoneId = ZoneId;
		for (const TPair<FName, FIntVector>& Target : Targets)
		{
			FFloorModulePlacement& Placement = Layout->Placements.AddDefaulted_GetRef();
			Placement.ModuleId = Target.Key;
			Placement.TargetSlot = Target.Value;
		}
		Layout->RequiredDestinations = MoveTemp(Required);
		Layout->ExpectedBlockedDestinations = MoveTemp(ExpectedBlocked);
		for (const FName& Id : AllowedIsolated)
		{
			Layout->AllowedIsolatedModules.Add(Id, TEXT("テスト"));
		}
		return Layout;
	}
}

FFloorA01P01Zone FFloorA01P01Zone::Spawn(UWorld* World)
{
	using namespace FloorTestBuild;
	FFloorA01P01Zone Zone;

	const TArray<FIntVector> CSlots = { FIntVector(2, 0, 0), FIntVector(2, 1, 0), FIntVector(2, 2, 0) };
	Zone.A = SpawnModule(World, ZoneId, IdA, FIntVector(0, 0, 0), false);
	Zone.B = SpawnModule(World, ZoneId, IdB, FIntVector(1, 0, 0), true, { FIntVector(1, 0, 0) });
	Zone.C = SpawnModule(World, ZoneId, IdC, FIntVector(2, 1, 0), true, CSlots);
	Zone.D = SpawnModule(World, ZoneId, IdD, FIntVector(3, 0, 0), false);

	const FVector East(200.f, 0.f, 0.f);
	const FVector West(-200.f, 0.f, 0.f);
	AddConnector(Zone.A, TEXT("E"), East, 0.f);
	AddConnector(Zone.B, TEXT("W"), West, 180.f);
	AddConnector(Zone.B, TEXT("E"), East, 0.f);
	AddConnector(Zone.C, TEXT("W"), West, 180.f);
	AddConnector(Zone.C, TEXT("E"), East, 0.f);
	AddConnector(Zone.D, TEXT("W"), West, 180.f);

	// 電力（決定書 §2.1）
	AddPowerNode(Zone.C, TEXT("PS_C"), EFloorPowerNodeType::Source, false, { TEXT("PC_C_E") });
	AddPowerNode(Zone.C, TEXT("PC_C_E"), EFloorPowerNodeType::Connector, false, {}, TEXT("E"));
	AddPowerNode(Zone.D, TEXT("PC_D_W"), EFloorPowerNodeType::Connector, false, { TEXT("CONS_DOOR_CD") }, TEXT("W"));

	// 電動扉 DOOR_CD（D 所有, Q-10）。Consumer は扉Actorに付ける
	Zone.DoorCD = World->SpawnActor<AFloorDoor>(FVector::ZeroVector, FRotator::ZeroRotator);
	Zone.DoorCD->DoorId = TEXT("DOOR_CD");
	Zone.DoorCD->DoorType = EFloorDoorType::Powered;
	Zone.DoorCD->ConnectorId = TEXT("W");
	Zone.DoorCD->PowerConsumerNodeId = TEXT("CONS_DOOR_CD");
	Zone.DoorCD->AttachToActor(Zone.D, FAttachmentTransformRules::KeepRelativeTransform);
	Zone.DoorCD->SetActorRelativeLocation(West);
	Zone.DoorCD->SetActorRelativeRotation(FRotator(0.f, 180.f, 0.f));
	AddPowerNode(Zone.DoorCD, TEXT("CONS_DOOR_CD"), EFloorPowerNodeType::Consumer, false, {});

	// Layout（03 §4）
	Zone.P0 = MakeLayout(TEXT("A01P01_P0_CURRENT"), ZoneId, { { IdB, FIntVector(1, 0, 0) }, { IdC, FIntVector(2, 1, 0) } }, { IdD }, {}, { IdC, IdD });
	Zone.P1 = MakeLayout(TEXT("A01P01_P1_ROUTE_OPEN"), ZoneId, { { IdB, FIntVector(1, 0, 0) }, { IdC, FIntVector(2, 0, 0) } }, { IdD }, { IdD });
	Zone.P2 = MakeLayout(TEXT("A01P01_P2_ROUTE_CLOSED"), ZoneId, { { IdB, FIntVector(1, 0, 0) }, { IdC, FIntVector(2, 2, 0) } }, { IdD }, {}, { IdC, IdD });

	// Manager は最後に生成する（BeginPlay で区画を登録するため）
	FActorSpawnParameters Params;
	Params.bDeferConstruction = true;
	Zone.Manager = World->SpawnActor<AFloorStructureManager>(AFloorStructureManager::StaticClass(), FTransform::Identity, Params);
	Zone.Manager->ZoneId = ZoneId;
	Zone.Manager->AvailableLayouts = { Zone.P0, Zone.P1, Zone.P2 };
	Zone.Manager->PlayerFootLocationOverride = FVector(-100.f, 0.f, 0.f);
	Zone.Manager->FinishSpawning(FTransform::Identity);
	return Zone;
}
