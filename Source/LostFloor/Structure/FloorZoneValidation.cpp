// LOST FLOOR - 区画データの一括検証（AFloorStructureManager::ValidateZone）
// 参照仕様: LF-DEV-005 / LF-TEC-014 / LF-MOD-012 / LF-TST-001 / LF-TST-002、技術設計書 §7

#include "Structure/FloorStructureManager.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorConnectorComponent.h"
#include "Structure/FloorLayoutData.h"
#include "Structure/FloorOccupancy.h"
#include "Power/FloorPowerNodeComponent.h"
#include "Facility/FloorDoor.h"
#include "GameFramework/PlayerStart.h"
#include "EngineUtils.h"

namespace
{
	struct FIssueCollector
	{
		TArray<FFloorDataIssueEntry> Issues;

		void Add(EFloorDataIssue Code, FName Subject, const FString& Message)
		{
			FFloorDataIssueEntry& Entry = Issues.AddDefaulted_GetRef();
			Entry.Code = Code;
			Entry.Subject = Subject;
			Entry.Message = Message;
		}
	};

	FString PlacementsToString(const TMap<FName, TPair<FIntVector, int32>>& Placements)
	{
		TArray<FString> Parts;
		for (const TPair<FName, TPair<FIntVector, int32>>& Pair : Placements)
		{
			Parts.Add(FString::Printf(TEXT("%s=(%d,%d,%d)/%d"), *Pair.Key.ToString(), Pair.Value.Key.X, Pair.Value.Key.Y, Pair.Value.Key.Z, Pair.Value.Value));
		}
		return FString::Join(Parts, TEXT(" "));
	}
}

int32 AFloorStructureManager::ValidateZone()
{
	const TArray<FFloorDataIssueEntry> Issues = CollectZoneIssues();
	for (const FFloorDataIssueEntry& Issue : Issues)
	{
		UE_LOG(LogFloorStructure, Error, TEXT("[Validate] Zone=%s Issue=%s Subject=%s %s"), *ZoneId.ToString(),
			*StaticEnum<EFloorDataIssue>()->GetNameStringByValue((int64)Issue.Code), *Issue.Subject.ToString(), *Issue.Message);
	}
	UE_LOG(LogFloorStructure, Log, TEXT("[Validate] Zone=%s Issues=%d"), *ZoneId.ToString(), Issues.Num());
	return Issues.Num();
}

TArray<FFloorDataIssueEntry> AFloorStructureManager::CollectZoneIssues()
{
	FIssueCollector Out;
	UWorld* World = GetWorld();
	if (!World)
	{
		return Out.Issues;
	}
	if (!World->IsGameWorld() && !bStructureChanging)
	{
		RegisterModules(); // エディタでは BeginPlay 前なので、ここで区画を集める
	}

	// --- モジュールID（区画をまたいで全モジュールで一意, LF-MOD-001 / LF-TST-001）
	TMap<FName, const AFloorModule*> SeenIds;
	for (TActorIterator<AFloorModule> It(World); It; ++It)
	{
		const AFloorModule* Module = *It;
		if (Module->ModuleId.IsNone())
		{
			if (Module->ZoneId == ZoneId || Module->ZoneId.IsNone())
			{
				Out.Add(EFloorDataIssue::MissingModuleId, FName(*Module->GetName()), TEXT("ModuleId is not set"));
			}
			continue;
		}
		if (const AFloorModule* const* Existing = SeenIds.Find(Module->ModuleId))
		{
			Out.Add(EFloorDataIssue::DuplicateModuleId, Module->ModuleId,
				FString::Printf(TEXT("Actors=%s,%s"), *(*Existing)->GetName(), *Module->GetName()));
			continue;
		}
		SeenIds.Add(Module->ModuleId, Module);
	}

	// --- 接続口・配置（LF-MOD-004/005/006, 決定書 §6）
	TMap<FIntVector, FName> InitialCells;
	for (const TPair<FName, TObjectPtr<AFloorModule>>& Pair : Modules)
	{
		const AFloorModule* Module = Pair.Value;
		TSet<FName> ConnectorIds;
		for (const UFloorConnectorComponent* Connector : Module->GetConnectors())
		{
			if (Connector->ConnectorId.IsNone())
			{
				Out.Add(EFloorDataIssue::MissingConnectorId, Pair.Key, FString::Printf(TEXT("Component=%s"), *Connector->GetName()));
			}
			else if (ConnectorIds.Contains(Connector->ConnectorId))
			{
				Out.Add(EFloorDataIssue::DuplicateConnectorId, Pair.Key, FString::Printf(TEXT("Connector=%s"), *Connector->ConnectorId.ToString()));
			}
			ConnectorIds.Add(Connector->ConnectorId);
			if (Connector->bZoneGate && Pair.Value->bIsMovable)
			{
				Out.Add(EFloorDataIssue::ZoneGateOnMovable, Pair.Key, FString::Printf(TEXT("Connector=%s"), *Connector->ConnectorId.ToString())); // 05 Q-30
			}
		}

		FIntVector Slot;
		int32 Yaw = 0;
		GetCurrentPlacement(Module, Slot, Yaw);
		const FTransform Snapped = MakeModuleTransform(Slot, Yaw);
		if (!Module->GetActorLocation().Equals(Snapped.GetLocation(), 1.f) ||
			!Module->GetActorQuat().Equals(Snapped.GetRotation(), 0.001f))
		{
			Out.Add(EFloorDataIssue::OffGridPlacement, Pair.Key, FString::Printf(TEXT("Location=%s Rotation=%s"),
				*Module->GetActorLocation().ToCompactString(), *Module->GetActorRotation().ToCompactString()));
		}
		if (Module->bIsMovable &&
			((Module->AllowedSlots.Num() > 0 && !Module->AllowedSlots.Contains(Slot)) || !Module->AllowedYawSteps.Contains(Yaw)))
		{
			Out.Add(EFloorDataIssue::DisallowedPlacement, Pair.Key, FString::Printf(TEXT("Slot=(%d,%d,%d) Yaw=%d"), Slot.X, Slot.Y, Slot.Z, Yaw));
		}
		for (const FIntVector& Cell : Module->GetOccupiedCells(Slot, Yaw))
		{
			if (const FName* Other = InitialCells.Find(Cell))
			{
				Out.Add(EFloorDataIssue::InitialOverlap, Pair.Key, FString::Printf(TEXT("Other=%s Cell=(%d,%d,%d)"), *Other->ToString(), Cell.X, Cell.Y, Cell.Z));
			}
			InitialCells.Add(Cell, Pair.Key);
		}
	}

	// --- 扉（未定義接続口・Consumer, LF-DR-004 / 決定書 §7）
	for (const TPair<FName, TObjectPtr<AFloorModule>>& Pair : Modules)
	{
		TArray<AActor*> Attached;
		Pair.Value->GetAttachedActors(Attached, true, true);
		TSet<FName> ConnectorIds;
		for (const UFloorConnectorComponent* Connector : Pair.Value->GetConnectors())
		{
			ConnectorIds.Add(Connector->ConnectorId);
		}
		for (const AActor* Actor : Attached)
		{
			const AFloorDoor* Door = Cast<AFloorDoor>(Actor);
			if (!Door || AFloorModule::FindOwningModule(Door) != Pair.Value)
			{
				continue;
			}
			const TObjectPtr<AFloorDoor>* Registered = Doors.Find(Door->DoorId);
			if (Door->DoorId.IsNone() || (Registered && Registered->Get() != Door))
			{
				Out.Add(EFloorDataIssue::DuplicateDoorId, Door->DoorId, FString::Printf(TEXT("Actor=%s"), *Door->GetName()));
			}
			if (!ConnectorIds.Contains(Door->ConnectorId))
			{
				Out.Add(EFloorDataIssue::DoorConnectorMissing, Door->DoorId, FString::Printf(TEXT("Module=%s Connector=%s"), *Pair.Key.ToString(), *Door->ConnectorId.ToString()));
			}
			if (Door->DoorType == EFloorDoorType::Powered)
			{
				const UFloorPowerNodeComponent* Consumer = FindPowerNode(Door->PowerConsumerNodeId);
				if (!Consumer || Consumer->NodeType != EFloorPowerNodeType::Consumer)
				{
					Out.Add(EFloorDataIssue::DoorConsumerMissing, Door->DoorId, FString::Printf(TEXT("Consumer=%s"), *Door->PowerConsumerNodeId.ToString()));
				}
			}
		}
	}

	// --- 電力ノード（ID重複・配線・コネクタの接続口, LF-PWR-001〜004）
	TSet<FName> SeenNodeIds;
	for (const TPair<FName, TObjectPtr<AFloorModule>>& Pair : Modules)
	{
		TSet<FName> ConnectorIds;
		for (const UFloorConnectorComponent* Connector : Pair.Value->GetConnectors())
		{
			ConnectorIds.Add(Connector->ConnectorId);
		}
		for (const UFloorPowerNodeComponent* Node : Pair.Value->GetComponentsInModule<UFloorPowerNodeComponent>())
		{
			if (Node->NodeId.IsNone() || SeenNodeIds.Contains(Node->NodeId))
			{
				Out.Add(EFloorDataIssue::PowerDataError, Node->NodeId, FString::Printf(TEXT("Invalid or duplicate NodeId (Module=%s)"), *Pair.Key.ToString()));
			}
			SeenNodeIds.Add(Node->NodeId);
			if (Node->NodeType == EFloorPowerNodeType::Connector && !Node->BoundConnectorId.IsNone() && !ConnectorIds.Contains(Node->BoundConnectorId))
			{
				Out.Add(EFloorDataIssue::PowerConnectorMissing, Node->NodeId, FString::Printf(TEXT("Module=%s Connector=%s"), *Pair.Key.ToString(), *Node->BoundConnectorId.ToString()));
			}
		}
	}
	{
		const FFloorZoneSimInput Input = GatherSimInput(nullptr);
		TMap<FName, FName> NodeModule;
		for (const FFloorPowerNodeDesc& Node : Input.PowerNodes)
		{
			NodeModule.FindOrAdd(Node.NodeId, Node.ModuleId);
		}
		for (const FFloorPowerNodeDesc& Node : Input.PowerNodes)
		{
			for (const FName& Link : Node.InternalLinks)
			{
				const FName* LinkModule = NodeModule.Find(Link);
				if (!LinkModule || *LinkModule != Node.ModuleId)
				{
					Out.Add(EFloorDataIssue::PowerDataError, Node.NodeId, FString::Printf(TEXT("Internal link to %s is undefined or crosses modules"), *Link.ToString()));
				}
			}
		}
	}

	// --- Layout（記載不正・全開始配置からの最終配置/掃引・ID参照・到達不能）
	const TArray<FFloorModulePlacementDesc> CurrentDescs = MakePlacementDescs();
	TArray<TPair<FString, TMap<FName, TPair<FIntVector, int32>>>> StartStates;
	{
		TMap<FName, TPair<FIntVector, int32>> Current;
		for (const FFloorModulePlacementDesc& Desc : CurrentDescs)
		{
			Current.Add(Desc.ModuleId, TPair<FIntVector, int32>(Desc.CurrentSlot, Desc.CurrentYawSteps));
		}
		StartStates.Emplace(TEXT("Initial"), MoveTemp(Current));
	}

	TSet<FName> LayoutIds;
	TArray<const UFloorLayoutData*> ValidLayouts;
	for (const UFloorLayoutData* Layout : AvailableLayouts)
	{
		if (!Layout)
		{
			Out.Add(EFloorDataIssue::InvalidLayout, NAME_None, TEXT("AvailableLayouts has an empty entry"));
			continue;
		}
		if (Layout->LayoutId.IsNone() || LayoutIds.Contains(Layout->LayoutId))
		{
			Out.Add(EFloorDataIssue::DuplicateLayoutId, Layout->LayoutId, FString::Printf(TEXT("Asset=%s"), *Layout->GetName()));
		}
		LayoutIds.Add(Layout->LayoutId);
		if (!Layout->ZoneId.IsNone() && Layout->ZoneId != ZoneId)
		{
			Out.Add(EFloorDataIssue::InvalidLayout, Layout->LayoutId, FString::Printf(TEXT("ZoneId=%s"), *Layout->ZoneId.ToString()));
			continue;
		}
		const FFloorPlacementCheck Check = FFloorPlacementValidator::Validate(CurrentDescs, Layout->Placements);
		if (Check.Reasons.Contains(EFloorRejectReason::InvalidData))
		{
			Out.Add(EFloorDataIssue::InvalidLayout, Layout->LayoutId, FString::Printf(TEXT("Modules=%s"),
				*FString::JoinBy(Check.OffendingModules, TEXT(","), [](const FName& N) { return N.ToString(); })));
			continue;
		}
		ValidLayouts.Add(Layout);

		auto CheckRefs = [&](const TArray<FName>& Ids, const TCHAR* Field)
		{
			for (const FName& Id : Ids)
			{
				if (!Modules.Contains(Id))
				{
					Out.Add(EFloorDataIssue::UnknownModuleReference, Layout->LayoutId, FString::Printf(TEXT("%s=%s"), Field, *Id.ToString()));
				}
			}
		};
		CheckRefs(Layout->RequiredDestinations, TEXT("RequiredDestinations"));
		CheckRefs(Layout->ExpectedBlockedDestinations, TEXT("ExpectedBlockedDestinations"));
		TArray<FName> Isolated;
		Layout->AllowedIsolatedModules.GetKeys(Isolated);
		CheckRefs(Isolated, TEXT("AllowedIsolatedModules"));
	}

	auto DescsFrom = [&CurrentDescs](const TMap<FName, TPair<FIntVector, int32>>& State)
	{
		TArray<FFloorModulePlacementDesc> Descs = CurrentDescs;
		for (FFloorModulePlacementDesc& Desc : Descs)
		{
			if (const TPair<FIntVector, int32>* Placement = State.Find(Desc.ModuleId))
			{
				Desc.CurrentSlot = Placement->Key;
				Desc.CurrentYawSteps = Placement->Value;
			}
		}
		return Descs;
	};

	// 実際に到達できる配置だけを開始配置にする（初期配置から、適用できる Layout を繰り返したどる）。
	// どの配置からも適用できない Layout の最終配置は起こり得ないので、そこからの切り替えは調べない
	TSet<FName> ReachedLayouts;
	for (bool bChanged = true; bChanged;)
	{
		bChanged = false;
		for (const UFloorLayoutData* Layout : ValidLayouts)
		{
			for (int32 i = 0; i < StartStates.Num() && !ReachedLayouts.Contains(Layout->LayoutId); ++i)
			{
				FFloorPlacementCheck Check = FFloorPlacementValidator::Validate(DescsFrom(StartStates[i].Value), Layout->Placements);
				if (Check.IsValid())
				{
					ReachedLayouts.Add(Layout->LayoutId);
					StartStates.Emplace(Layout->LayoutId.ToString(), MoveTemp(Check.FinalPlacements));
					bChanged = true;
				}
			}
		}
	}

	// 到達できるどの配置からでも別の Layout へ切り替えられること（最終配置重複・掃引衝突, LF-MOV-004/007）
	for (const UFloorLayoutData* Layout : ValidLayouts)
	{
		for (const TPair<FString, TMap<FName, TPair<FIntVector, int32>>>& Start : StartStates)
		{
			const FFloorPlacementCheck Check = FFloorPlacementValidator::Validate(DescsFrom(Start.Value), Layout->Placements);
			if (!Check.IsValid())
			{
				Out.Add(EFloorDataIssue::LayoutPlacementConflict, Layout->LayoutId, FString::Printf(TEXT("From=%s Reasons=%s Modules=%s"), *Start.Key,
					*FString::JoinBy(Check.Reasons, TEXT(","), [](EFloorRejectReason R) { return StaticEnum<EFloorRejectReason>()->GetNameStringByValue((int64)R); }),
					*FString::JoinBy(Check.OffendingModules, TEXT(","), [](const FName& N) { return N.ToString(); })));
			}
		}
	}

	// 到達不能: プレイヤー開始位置のあるモジュールから、各 Layout の必須目的地が物理的に繋がるか（孤立許可は除く）
	FName StartModule;
	for (TActorIterator<APlayerStart> It(World); It && StartModule.IsNone(); ++It)
	{
		for (const TPair<FName, TObjectPtr<AFloorModule>>& Pair : Modules)
		{
			FIntVector Slot;
			int32 Yaw = 0;
			GetCurrentPlacement(Pair.Value, Slot, Yaw);
			const FVector Foot = It->GetActorLocation() - FVector(0.f, 0.f, 90.f);
			if (FFloorOccupancy::IsInsideCells(Pair.Value->GetOccupiedCells(Slot, Yaw), Foot, GetGridSpec()))
			{
				StartModule = Pair.Key;
				break;
			}
		}
	}

	// Power Graph 断線: 全電源・スイッチを ON にして、どの配置でも給電されない Consumer
	TSet<FName> EverPowered;
	TArray<FName> AllModuleIds;
	Modules.GetKeys(AllModuleIds);
	for (const TPair<FString, TMap<FName, TPair<FIntVector, int32>>>& Start : StartStates)
	{
		FFloorZoneSimInput Input = GatherSimInput(&Start.Value);
		for (FFloorPowerNodeDesc& Node : Input.PowerNodes)
		{
			Node.bOn = true;
		}
		FFloorZoneSimResult Sim;
		FFloorZoneSimulator::Simulate(Input, Sim);
		EverPowered.Append(Sim.Power.GetPoweredNodes());

		const UFloorLayoutData* const* Layout = ValidLayouts.FindByPredicate([&Start](const UFloorLayoutData* L) { return L->LayoutId.ToString() == Start.Key; });
		if (Layout && !StartModule.IsNone())
		{
			TSet<FName> AllowedIsolated;
			for (const TPair<FName, FString>& Pair : (*Layout)->AllowedIsolatedModules)
			{
				AllowedIsolated.Add(Pair.Key);
			}
			const FFloorReachability Reach = FFloorZoneSimulator::Classify(Sim, StartModule, (*Layout)->RequiredDestinations,
				(*Layout)->ExpectedBlockedDestinations, AllowedIsolated, AllModuleIds);
			for (const FName& Destination : Reach.UnreachableDestinations)
			{
				if (!AllowedIsolated.Contains(Destination))
				{
					Out.Add(EFloorDataIssue::UnreachableDestination, (*Layout)->LayoutId, FString::Printf(TEXT("Destination=%s From=%s Placements=%s"),
						*Destination.ToString(), *StartModule.ToString(), *PlacementsToString(Start.Value)));
				}
			}
		}
	}
	for (const TPair<FName, TObjectPtr<UFloorPowerNodeComponent>>& Pair : PowerNodes)
	{
		if (Pair.Value && Pair.Value->NodeType == EFloorPowerNodeType::Consumer && !EverPowered.Contains(Pair.Key))
		{
			Out.Add(EFloorDataIssue::PowerConsumerNeverPowered, Pair.Key, TEXT("Not powered in any layout even with every source and switch ON"));
		}
	}

	return Out.Issues;
}
