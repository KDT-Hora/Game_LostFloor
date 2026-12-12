// LOST FLOOR - 構造管理マネージャ

#include "Structure/FloorStructureManager.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorLayoutData.h"
#include "Structure/FloorPlacementValidator.h"
#include "Structure/FloorConnectorComponent.h"
#include "Power/FloorPowerNodeComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "EngineUtils.h"

DEFINE_LOG_CATEGORY(LogFloorStructure);

AFloorStructureManager::AFloorStructureManager()
{
	PrimaryActorTick.bCanEverTick = false;
}

void AFloorStructureManager::BeginPlay()
{
	Super::BeginPlay();
	RegisterModules();
	ValidateModules();
	RecomputeGraphs();
}

void AFloorStructureManager::RegisterModules()
{
	Modules.Reset();
	PowerNodes.Reset();
	for (TActorIterator<AFloorModule> It(GetWorld()); It; ++It)
	{
		AFloorModule* Module = *It;
		if (Module->ZoneId != ZoneId || Module->ModuleId.IsNone())
		{
			continue; // 他区画 / ID未設定（ValidateModules で報告）
		}
		if (Modules.Contains(Module->ModuleId))
		{
			continue;
		}
		Modules.Add(Module->ModuleId, Module);

		for (UFloorPowerNodeComponent* Node : Module->GetComponentsInModule<UFloorPowerNodeComponent>())
		{
			if (!Node->NodeId.IsNone() && !PowerNodes.Contains(Node->NodeId))
			{
				PowerNodes.Add(Node->NodeId, Node);
			}
		}
	}
	UE_LOG(LogFloorStructure, Log, TEXT("Zone=%s RegisteredModules=%d PowerNodes=%d"), *ZoneId.ToString(), Modules.Num(), PowerNodes.Num());
}

int32 AFloorStructureManager::ValidateModules() const
{
	int32 ErrorCount = 0;
	TMap<FName, const AFloorModule*> Seen;

	// ID重複は区画をまたいで全モジュールで検査する（LF-MOD-001）
	for (TActorIterator<AFloorModule> It(GetWorld()); It; ++It)
	{
		const AFloorModule* Module = *It;
		if (Module->ModuleId.IsNone())
		{
			UE_LOG(LogFloorStructure, Error, TEXT("[Validate] Module has no ModuleId: %s"), *Module->GetName());
			++ErrorCount;
			continue;
		}
		if (const AFloorModule* const* Existing = Seen.Find(Module->ModuleId))
		{
			UE_LOG(LogFloorStructure, Error, TEXT("[Validate] Duplicate ModuleId '%s': %s / %s"),
				*Module->ModuleId.ToString(), *(*Existing)->GetName(), *Module->GetName());
			++ErrorCount;
			continue;
		}
		Seen.Add(Module->ModuleId, Module);
	}
	return ErrorCount;
}

AFloorModule* AFloorStructureManager::FindModule(FName ModuleId) const
{
	const TObjectPtr<AFloorModule>* Found = Modules.Find(ModuleId);
	return Found ? Found->Get() : nullptr;
}

FVector AFloorStructureManager::SlotToWorld(const FIntVector& Slot) const
{
	return GridOrigin + FVector(Slot.X * HorizontalSlotSize, Slot.Y * HorizontalSlotSize, Slot.Z * VerticalSlotPitch);
}

FIntVector AFloorStructureManager::WorldToSlot(const FVector& WorldLocation) const
{
	const FVector Local = WorldLocation - GridOrigin;
	return FIntVector(
		FMath::RoundToInt(Local.X / HorizontalSlotSize),
		FMath::RoundToInt(Local.Y / HorizontalSlotSize),
		FMath::RoundToInt(Local.Z / VerticalSlotPitch));
}

void AFloorStructureManager::GetCurrentPlacement(const AFloorModule* Module, FIntVector& OutSlot, int32& OutYawSteps) const
{
	check(Module);
	OutSlot = WorldToSlot(Module->GetActorLocation());
	OutYawSteps = ((FMath::RoundToInt(Module->GetActorRotation().Yaw / 90.f) % 4) + 4) % 4;
}

TArray<FFloorModulePlacementDesc> AFloorStructureManager::MakePlacementDescs() const
{
	TArray<FFloorModulePlacementDesc> Descs;
	Descs.Reserve(Modules.Num());
	for (const TPair<FName, TObjectPtr<AFloorModule>>& Pair : Modules)
	{
		const AFloorModule* Module = Pair.Value;
		FFloorModulePlacementDesc& Desc = Descs.AddDefaulted_GetRef();
		Desc.ModuleId = Pair.Key;
		Desc.bIsMovable = Module->bIsMovable;
		Desc.bHasAnchorPoint = Module->bHasAnchorPoint;
		Desc.bIsLarge = Module->bIsLarge;
		Desc.FootprintCells = Module->FootprintCells;
		Desc.AllowedSlots = Module->AllowedSlots;
		Desc.AllowedYawSteps = Module->AllowedYawSteps;
		GetCurrentPlacement(Module, Desc.CurrentSlot, Desc.CurrentYawSteps);
		Desc.bAnchored = IsAnchored(Pair.Key);
	}
	return Descs;
}

FTransform AFloorStructureManager::MakeModuleTransform(const FIntVector& Slot, int32 YawSteps) const
{
	return FTransform(FRotator(0.f, YawSteps * 90.f, 0.f), SlotToWorld(Slot));
}

FFloorZoneSimInput AFloorStructureManager::GatherSimInput(const TMap<FName, TPair<FIntVector, int32>>* FinalPlacements) const
{
	FFloorZoneSimInput Input;
	Input.PositionTolerance = ConnectorTolerance;
	Input.HeightTolerance = ConnectorTolerance;

	for (const TPair<FName, TObjectPtr<AFloorModule>>& Pair : Modules)
	{
		const AFloorModule* Module = Pair.Value;
		// 現在Transform → 変更後Transform への変換（プレビュー時のみ）
		const FTransform Current = Module->GetActorTransform();
		const TPair<FIntVector, int32>* Final = FinalPlacements ? FinalPlacements->Find(Pair.Key) : nullptr;
		const FTransform Target = Final ? MakeModuleTransform(Final->Key, Final->Value) : Current;
		auto ToTargetPoint = [&](const FVector& P) { return Target.TransformPosition(Current.InverseTransformPosition(P)); };
		auto ToTargetVector = [&](const FVector& V) { return Target.TransformVectorNoScale(Current.InverseTransformVectorNoScale(V)); };

		for (const UFloorConnectorComponent* Connector : Module->GetConnectors())
		{
			FFloorConnectorDesc Desc = Connector->MakeDesc();
			Desc.Location = ToTargetPoint(Desc.Location);
			Desc.Normal = ToTargetVector(Desc.Normal);
			Input.Connectors.Add(Desc);
		}
		for (const UFloorPowerNodeComponent* Node : Module->GetComponentsInModule<UFloorPowerNodeComponent>())
		{
			FFloorPowerNodeDesc Desc = Node->MakeDesc();
			Desc.Location = ToTargetPoint(Desc.Location);
			Desc.Normal = ToTargetVector(Desc.Normal);
			Input.PowerNodes.Add(Desc);
		}
	}
	return Input;
}

void AFloorStructureManager::RecomputeGraphs()
{
	FFloorZoneSimulator::Simulate(GatherSimInput(nullptr), CurrentState);

	for (const TPair<FName, TObjectPtr<UFloorPowerNodeComponent>>& Pair : PowerNodes)
	{
		if (UFloorPowerNodeComponent* Node = Pair.Value)
		{
			Node->SetPoweredInternal(CurrentState.Power.IsPowered(Pair.Key));
		}
	}
	UE_LOG(LogFloorPower, Log, TEXT("Zone=%s Recompute Connections=%d PoweredNodes=%d"),
		*ZoneId.ToString(), CurrentState.Physical.GetConnections().Num(), CurrentState.Power.GetPoweredNodes().Num());
}

bool AFloorStructureManager::SetPowerNodeOn(FName NodeId, bool bOn)
{
	UFloorPowerNodeComponent* Node = FindPowerNode(NodeId);
	if (!Node || bStructureChanging ||
		(Node->NodeType != EFloorPowerNodeType::Source && Node->NodeType != EFloorPowerNodeType::Switch))
	{
		return false;
	}
	Node->SetOnInternal(bOn);
	UE_LOG(LogFloorPower, Log, TEXT("Zone=%s Node=%s On=%d"), *ZoneId.ToString(), *NodeId.ToString(), bOn ? 1 : 0);
	RecomputeGraphs();
	return true;
}

bool AFloorStructureManager::IsPowerNodePowered(FName NodeId) const
{
	return CurrentState.Power.IsPowered(NodeId);
}

UFloorPowerNodeComponent* AFloorStructureManager::FindPowerNode(FName NodeId) const
{
	const TObjectPtr<UFloorPowerNodeComponent>* Found = PowerNodes.Find(NodeId);
	return Found ? Found->Get() : nullptr;
}

bool AFloorStructureManager::IsModuleReachable(FName From, FName To) const
{
	return From == To || CurrentState.Traversal.IsReachable(From, To);
}

bool AFloorStructureManager::IsModulePhysicallyConnected(FName A, FName B) const
{
	return CurrentState.Physical.IsPhysicallyConnected(A, B);
}

FName AFloorStructureManager::GetPlayerModule() const
{
	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		return NAME_None;
	}
	const FIntVector Cell = WorldToSlot(Pawn->GetActorLocation());
	for (const TPair<FName, TObjectPtr<AFloorModule>>& Pair : Modules)
	{
		FIntVector Slot;
		int32 Yaw = 0;
		GetCurrentPlacement(Pair.Value, Slot, Yaw);
		if (Pair.Value->GetOccupiedCells(Slot, Yaw).Contains(Cell))
		{
			return Pair.Key;
		}
	}
	return NAME_None;
}

FFloorValidationResult AFloorStructureManager::PreviewLayout(const UFloorLayoutData* Layout) const
{
	FFloorValidationResult Out;

	if (bStructureChanging)
	{
		Out.Reasons.Add(EFloorRejectReason::AlreadyMoving);
		return Out;
	}
	if (!Layout || (!Layout->ZoneId.IsNone() && Layout->ZoneId != ZoneId))
	{
		Out.Reasons.Add(EFloorRejectReason::InvalidData);
		return Out;
	}

	// 1・3・4: Layout 妥当性 / 最終配置 / 掃引セル（FFloorPlacementValidator, LF-LAY-007）
	const FFloorPlacementCheck Check = FFloorPlacementValidator::Validate(MakePlacementDescs(), Layout->Placements);
	Out.Reasons = Check.Reasons;
	Out.OffendingModules = Check.OffendingModules;

	// TODO(Phase1 T07): 6・7 占有確認

	if (Out.Reasons.Num() > 0)
	{
		Out.Result = EFloorPreviewResult::NotExecutable;
		return Out;
	}

	// 9: 変更後配置で接続・電力・扉・通行をシミュレートして到達性を分類（LF-LAY-006 / LF-LAY-015）
	FFloorZoneSimResult Sim;
	FFloorZoneSimulator::Simulate(GatherSimInput(&Check.FinalPlacements), Sim);

	TArray<FName> AllModules;
	Modules.GetKeys(AllModules);
	TSet<FName> AllowedIsolated;
	for (const TPair<FName, FString>& Pair : Layout->AllowedIsolatedModules)
	{
		AllowedIsolated.Add(Pair.Key);
	}
	const FFloorReachability Reach = FFloorZoneSimulator::Classify(Sim, GetPlayerModule(),
		Layout->RequiredDestinations, Layout->ExpectedBlockedDestinations, AllowedIsolated, AllModules);

	Out.Result = Reach.Result;
	Out.UnreachableDestinations = Reach.UnreachableDestinations;
	Out.LockedDestinations = Reach.LockedDestinations;
	Out.IsolatedModules = Reach.UnexpectedIsolatedModules;
	if (Reach.UnexpectedIsolatedModules.Num() > 0)
	{
		UE_LOG(LogFloorStructure, Warning, TEXT("Zone=%s Layout=%s UnexpectedIsolated=%s"), *ZoneId.ToString(),
			*Layout->LayoutId.ToString(), *FString::JoinBy(Reach.UnexpectedIsolatedModules, TEXT(","), [](const FName& N) { return N.ToString(); }));
	}
	return Out;
}

FFloorValidationResult AFloorStructureManager::RequestApplyLayout(const UFloorLayoutData* Layout)
{
	FFloorValidationResult Result = PreviewLayout(Layout);
	if (!Result.IsExecutable())
	{
		UE_LOG(LogFloorStructure, Warning, TEXT("Layout '%s' rejected (%d reasons)."),
			Layout ? *Layout->LayoutId.ToString() : TEXT("None"), Result.Reasons.Num());
		return Result;
	}

	bStructureChanging = true;

	// TODO(Phase1): MovePhase順の補間移動・Actor追従・失敗時ロールバック (LF-MOD-009/010, LF-LAY-008)
	for (const FFloorModulePlacement& Placement : Layout->Placements)
	{
		if (IsAnchored(Placement.ModuleId))
		{
			continue;
		}
		if (AFloorModule* Module = FindModule(Placement.ModuleId))
		{
			const FRotator Rotation(0.f, Placement.TargetYawSteps * 90.f, 0.f);
			Module->SetActorLocationAndRotation(SlotToWorld(Placement.TargetSlot), Rotation);
		}
	}

	RecomputeGraphs();
	bStructureChanging = false;
	UE_LOG(LogFloorStructure, Log, TEXT("Layout '%s' applied."), *Layout->LayoutId.ToString());
	OnLayoutApplied.Broadcast(Layout);
	return Result;
}

bool AFloorStructureManager::AnchorModule(FName ModuleId)
{
	const AFloorModule* Module = FindModule(ModuleId);
	if (!Module)
	{
		return false;
	}
	FFloorModulePlacementDesc Desc;
	Desc.ModuleId = ModuleId;
	Desc.bIsMovable = Module->bIsMovable;
	Desc.bHasAnchorPoint = Module->bHasAnchorPoint;
	Desc.bIsLarge = Module->bIsLarge;
	Desc.bAnchored = IsAnchored(ModuleId);
	if (!FFloorPlacementValidator::CanAnchor(Desc, AnchoredModules.Num(), MaxAnchorCount))
	{
		return false; // LF-TST-007
	}
	AnchoredModules.Add(ModuleId);
	return true;
}

bool AFloorStructureManager::ReleaseAnchor(FName ModuleId)
{
	return AnchoredModules.Remove(ModuleId) > 0;
}
