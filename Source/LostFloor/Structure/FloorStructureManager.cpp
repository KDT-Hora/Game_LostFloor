// LOST FLOOR - 構造管理マネージャ

#include "Structure/FloorStructureManager.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorLayoutData.h"
#include "Structure/FloorPlacementValidator.h"
#include "Structure/FloorConnectorComponent.h"
#include "Power/FloorPowerNodeComponent.h"
#include "Facility/FloorDoor.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/Character.h"
#include "Components/CapsuleComponent.h"
#include "Structure/FloorOccupancy.h"
#include "Structure/FloorPuzzleSolver.h"
#include "Debug/FloorDebug.h"
#include "EngineUtils.h"

DEFINE_LOG_CATEGORY(LogFloorStructure);

AFloorStructureManager::AFloorStructureManager()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
}

void AFloorStructureManager::BeginPlay()
{
	Super::BeginPlay();
	RegisterModules();
	if (bValidateOnBeginPlay)
	{
		ValidateZone();
	}
	RecomputeGraphs(/*bImmediate*/ true);
	InitialSnapshot = CaptureSnapshot(); // パズル初期化の戻り先（LF-SAV-012）
}

void AFloorStructureManager::HandleDoorStateChanged(AFloorDoor* Door, EFloorDoorState NewState)
{
	// Manual 扉の開閉などで扉が落ち着いたら通行を更新する（Manager 自身の再計算中・構造変更中は除く）
	if (!bRecomputing && !bStructureChanging && (NewState == EFloorDoorState::Open || NewState == EFloorDoorState::Closed))
	{
		RecomputeGraphs();
	}
}

void AFloorStructureManager::RegisterModules()
{
	Modules.Reset();
	PowerNodes.Reset();
	Doors.Reset();
	for (TActorIterator<AFloorModule> It(GetWorld()); It; ++It)
	{
		AFloorModule* Module = *It;
		if (Module->ZoneId != ZoneId || Module->ModuleId.IsNone())
		{
			continue; // 他区画 / ID未設定（ValidateZone で報告）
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

		// 扉は所有モジュールに Attach して置く（決定書 §7）
		TArray<AActor*> Attached;
		Module->GetAttachedActors(Attached, true, true);
		for (AActor* Actor : Attached)
		{
			AFloorDoor* Door = Cast<AFloorDoor>(Actor);
			if (Door && !Door->DoorId.IsNone() && !Doors.Contains(Door->DoorId))
			{
				Doors.Add(Door->DoorId, Door);
				if (GetWorld()->IsGameWorld())
				{
					Door->OnDoorStateChanged.AddUniqueDynamic(this, &AFloorStructureManager::HandleDoorStateChanged);
				}
			}
		}
	}
	UE_LOG(LogFloorStructure, Log, TEXT("Zone=%s RegisteredModules=%d PowerNodes=%d Doors=%d"),
		*ZoneId.ToString(), Modules.Num(), PowerNodes.Num(), Doors.Num());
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
	for (const TPair<FName, TObjectPtr<AFloorDoor>>& Pair : Doors)
	{
		if (const AFloorDoor* Door = Pair.Value)
		{
			Input.Doors.Add(Door->MakeDesc(PlayerAccessLevel));
		}
	}
	return Input;
}

void AFloorStructureManager::RecomputeGraphs(bool bImmediate)
{
	TGuardValue<bool> Guard(bRecomputing, true);

	// 接続 → 電力 → 扉 → 通行（技術設計書 §5.3）
	FFloorZoneSimulator::Simulate(GatherSimInput(nullptr), CurrentState);

	for (const TPair<FName, TObjectPtr<UFloorPowerNodeComponent>>& Pair : PowerNodes)
	{
		if (UFloorPowerNodeComponent* Node = Pair.Value)
		{
			Node->SetPoweredInternal(CurrentState.Power.IsPowered(Pair.Key));
		}
	}
	for (const TPair<FName, TObjectPtr<AFloorDoor>>& Pair : Doors)
	{
		const EFloorDoorState* Target = CurrentState.DoorStates.Find(Pair.Key);
		if (Pair.Value && Target)
		{
			Pair.Value->SetTargetState(*Target, bImmediate);
		}
	}

	// 安全シャッター: 物理接続している接続口だけ開く（決定書 §7 / Q-09）。構造変更中は閉じたまま
	if (!bStructureChanging)
	{
		for (const TPair<FName, TObjectPtr<AFloorModule>>& Pair : Modules)
		{
			for (UFloorConnectorComponent* Connector : Pair.Value->GetConnectors())
			{
				// 区画間ゲートは常に開（05 Q-30）
				Connector->SetShutterOpen(Connector->bZoneGate || CurrentState.IsConnectorConnected(Pair.Key, Connector->ConnectorId), bImmediate);
			}
		}
	}

	UE_LOG(LogFloorPower, Log, TEXT("Zone=%s Recompute Connections=%d PoweredNodes=%d"),
		*ZoneId.ToString(), CurrentState.Physical.GetConnections().Num(), CurrentState.Power.GetPoweredNodes().Num());
	OnGraphsRecomputed.Broadcast();
}

AFloorDoor* AFloorStructureManager::FindDoor(FName DoorId) const
{
	const TObjectPtr<AFloorDoor>* Found = Doors.Find(DoorId);
	return Found ? Found->Get() : nullptr;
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
	FVector Foot;
	if (!GetPlayerFootLocation(Foot))
	{
		return NAME_None;
	}
	const FFloorGridSpec Grid = GetGridSpec();
	for (const TPair<FName, TObjectPtr<AFloorModule>>& Pair : Modules)
	{
		FIntVector Slot;
		int32 Yaw = 0;
		GetCurrentPlacement(Pair.Value, Slot, Yaw);
		if (FFloorOccupancy::IsInsideCells(Pair.Value->GetOccupiedCells(Slot, Yaw), Foot, Grid))
		{
			return Pair.Key;
		}
	}
	return NAME_None;
}

bool AFloorStructureManager::GetPlayerFootLocation(FVector& OutLocation) const
{
	if (PlayerFootLocationOverride.IsSet())
	{
		OutLocation = PlayerFootLocationOverride.GetValue();
		return true;
	}
	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		return false;
	}
	OutLocation = Pawn->GetActorLocation();
	if (const ACharacter* Character = Cast<ACharacter>(Pawn))
	{
		OutLocation.Z -= Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	}
	return true;
}

FFloorGridSpec AFloorStructureManager::GetGridSpec() const
{
	FFloorGridSpec Grid;
	Grid.Origin = GridOrigin;
	Grid.HorizontalSlotSize = HorizontalSlotSize;
	Grid.VerticalSlotPitch = VerticalSlotPitch;
	return Grid;
}

TSet<FFloorConnectorKey> AFloorStructureManager::CollectAffectedConnectors(const FFloorPlacementCheck& Check, const FFloorZoneSimResult& Target) const
{
	// 移動モジュールの接続口と、その現在の相手・変更後の相手（決定書 §7 / 03 §5.3）
	TSet<FName> Moving;
	for (const FFloorResolvedMove& Move : Check.Moves)
	{
		Moving.Add(Move.ModuleId);
	}
	TSet<FFloorConnectorKey> Keys;
	auto AddPartnersOfMoving = [&](const FFloorZoneSimResult& State)
	{
		for (int32 I = 0; I < State.Connectors.Num(); ++I)
		{
			if (!Moving.Contains(State.Connectors[I].ModuleId))
			{
				continue;
			}
			Keys.Add(FFloorConnectorKey(State.Connectors[I].ModuleId, State.Connectors[I].ConnectorId));
			const int32 Partner = State.Physical.GetConnectedPartner(I);
			if (Partner != INDEX_NONE)
			{
				Keys.Add(FFloorConnectorKey(State.Connectors[Partner].ModuleId, State.Connectors[Partner].ConnectorId));
			}
		}
	};
	AddPartnersOfMoving(CurrentState);
	AddPartnersOfMoving(Target);
	return Keys;
}

FFloorValidationResult AFloorStructureManager::PreviewLayout(const UFloorLayoutData* Layout) const
{
	return EvaluateLayout(Layout, nullptr, nullptr);
}

FFloorValidationResult AFloorStructureManager::EvaluateLayout(const UFloorLayoutData* Layout, FFloorPlacementCheck* OutCheck, TSet<FFloorConnectorKey>* OutAffected) const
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
	FFloorPlacementCheck Check = FFloorPlacementValidator::Validate(MakePlacementDescs(), Layout->Placements);
	Out.Reasons = Check.Reasons;
	Out.OffendingModules = Check.OffendingModules;

	// 変更後配置で接続・電力・扉・通行をシミュレートする（9 と、7 の「変更後の相手接続口」に使う）
	FFloorZoneSimResult Sim;
	FFloorZoneSimulator::Simulate(GatherSimInput(&Check.FinalPlacements), Sim);
	const TSet<FFloorConnectorKey> Affected = CollectAffectedConnectors(Check, Sim);

	// 6・7: プレイヤー占有（LF-MOV-001 / LF-MOV-002 / LF-TST-009 / LF-TST-021）
	FVector Foot;
	if (GetPlayerFootLocation(Foot))
	{
		const FFloorGridSpec Grid = GetGridSpec();
		for (const FFloorResolvedMove& Move : Check.Moves)
		{
			const AFloorModule* Module = FindModule(Move.ModuleId);
			if (Module && FFloorOccupancy::IsInsideCells(Module->GetOccupiedCells(Move.StartSlot, Move.StartYawSteps), Foot, Grid))
			{
				Out.Reasons.AddUnique(EFloorRejectReason::PlayerOccupied);
				Out.OffendingModules.AddUnique(Move.ModuleId);
			}
		}
		for (const FFloorConnectorDesc& Connector : CurrentState.Connectors)
		{
			if (Affected.Contains(FFloorConnectorKey(Connector.ModuleId, Connector.ConnectorId)) &&
				FFloorOccupancy::IsInsideBoundaryZone(Connector, Foot, BoundarySafeDistance, PlayerCapsuleRadius))
			{
				Out.Reasons.AddUnique(EFloorRejectReason::BoundaryOccupied);
				Out.OffendingModules.AddUnique(Connector.ModuleId);
			}
		}
	}
	// 8: 移送不可モジュール内の敵・重要Actor（NonTransportableOccupant）は敵の実装と合わせて Phase 4

	if (OutCheck)
	{
		*OutCheck = MoveTemp(Check);
	}
	if (OutAffected)
	{
		*OutAffected = Affected;
	}
	if (Out.Reasons.Num() > 0)
	{
		Out.Result = EFloorPreviewResult::NotExecutable;
		return Out;
	}

	// 9: 到達性の分類（LF-LAY-006 / LF-LAY-015）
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

namespace
{
	FString JoinReasons(const TArray<EFloorRejectReason>& Reasons)
	{
		return FString::JoinBy(Reasons, TEXT(","), [](EFloorRejectReason R) { return StaticEnum<EFloorRejectReason>()->GetNameStringByValue((int64)R); });
	}

	FString JoinNames(const TArray<FName>& Names)
	{
		return FString::JoinBy(Names, TEXT(","), [](const FName& N) { return N.ToString(); });
	}
}

FFloorValidationResult AFloorStructureManager::RequestApplyLayout(const UFloorLayoutData* Layout)
{
	// 1〜3: 受付・固定上書き・検証（技術設計書 §3）。変更中は AlreadyMoving (LF-LAY-009)
	FFloorPlacementCheck Plan;
	TSet<FFloorConnectorKey> Affected;
	FFloorValidationResult Result = EvaluateLayout(Layout, &Plan, &Affected);
	const int32 ChangeId = NextChangeId++;
	const FString LayoutName = Layout ? Layout->LayoutId.ToString() : TEXT("None");

	if (!Result.IsExecutable())
	{
		UE_LOG(LogFloorStructure, Warning, TEXT("ChangeId=%d Layout=%s Result=Rejected Reasons=%s Modules=%s"),
			ChangeId, *LayoutName, *JoinReasons(Result.Reasons), *JoinNames(Result.OffendingModules));
		return Result;
	}
	if (Result.Result == EFloorPreviewResult::DestinationUnreachable)
	{
		UE_LOG(LogFloorStructure, Warning, TEXT("ChangeId=%d Layout=%s Warning=DestinationUnreachable Destinations=%s"),
			ChangeId, *LayoutName, *JoinNames(Result.UnreachableDestinations)); // 警告付きで実行可（決定書 §2.3）
	}

	// 4. 準備: 旧配置の保存 → 入力ロック → 対象シャッター閉
	ActiveLayout = Layout;
	ActivePlan = MoveTemp(Plan);
	ActiveAffectedConnectors = MoveTemp(Affected);
	ActiveChangeId = ChangeId;
	bFailInjectedForActive = bFailNextMove;
	bFailNextMove = false;
	ActiveStartTransforms.Reset();
	ActivePhases.Reset();
	for (const FFloorResolvedMove& Move : ActivePlan.Moves)
	{
		if (AFloorModule* Module = FindModule(Move.ModuleId))
		{
			ActiveStartTransforms.Add(Move.ModuleId, Module->GetActorTransform());
		}
		ActivePhases.AddUnique(Move.MovePhase);
	}
	ActivePhases.Sort();

	bStructureChanging = true;
	SetPlayerInputLocked(true);
	for (const TPair<FName, TObjectPtr<AFloorModule>>& Pair : Modules)
	{
		for (UFloorConnectorComponent* Connector : Pair.Value->GetConnectors())
		{
			if (!Connector->bZoneGate && ActiveAffectedConnectors.Contains(FFloorConnectorKey(Pair.Key, Connector->ConnectorId)))
			{
				Connector->SetShutterOpen(false);
			}
		}
	}

	UE_LOG(LogFloorStructure, Log, TEXT("ChangeId=%d Layout=%s Result=Started Preview=%s Modules=%s"), ChangeId, *LayoutName,
		*StaticEnum<EFloorPreviewResult>()->GetNameStringByValue((int64)Result.Result),
		*FString::JoinBy(ActivePlan.Moves, TEXT(","), [](const FFloorResolvedMove& M) { return M.ModuleId.ToString(); }));
	OnStructureChangeStarted.Broadcast(Layout);

	ChangeStep = EFloorChangeStep::ClosingShutters;
	StepElapsed = 0.f;
	SetActorTickEnabled(true);
	TickClosingShutters(0.f); // 閉じる対象が無ければ即座に移動へ進む
	return Result;
}

void AFloorStructureManager::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	switch (ChangeStep)
	{
	case EFloorChangeStep::ClosingShutters: TickClosingShutters(DeltaSeconds); break;
	case EFloorChangeStep::Moving:          TickMoving(DeltaSeconds); break;
	default:                                UpdateTickEnabled(); break;
	}
#if !UE_BUILD_SHIPPING
	if (FloorDebug::AnyDrawEnabled())
	{
		DrawDebug();
	}
#endif
}

void AFloorStructureManager::UpdateTickEnabled()
{
	bool bNeedTick = ChangeStep != EFloorChangeStep::Idle;
#if !UE_BUILD_SHIPPING
	bNeedTick |= FloorDebug::AnyDrawEnabled();
#endif
	SetActorTickEnabled(bNeedTick);
}

void AFloorStructureManager::TickClosingShutters(float DeltaSeconds)
{
	StepElapsed += DeltaSeconds;

	// 閉鎖完了前にモジュール移動を開始しない (LF-DR-003)
	bool bAllClosed = true;
	for (const TPair<FName, TObjectPtr<AFloorModule>>& Pair : Modules)
	{
		for (const UFloorConnectorComponent* Connector : Pair.Value->GetConnectors())
		{
			if (ActiveAffectedConnectors.Contains(FFloorConnectorKey(Pair.Key, Connector->ConnectorId)) && !Connector->IsShutterClosed())
			{
				bAllClosed = false;
			}
		}
	}
	if (!bAllClosed)
	{
		if (StepElapsed > ShutterTimeout)
		{
			RollbackChange(TEXT("ShutterTimeout"));
		}
		return;
	}

	// 内部の物理小物を止めて追従させる (LF-MOV-009)。敵AIの停止は Phase 4（LF-MOV-012）
	for (const FFloorResolvedMove& Move : ActivePlan.Moves)
	{
		if (AFloorModule* Module = FindModule(Move.ModuleId))
		{
			Module->SetModuleState(EFloorModuleState::Moving);
			PausePropsInModule(Module);
		}
	}
	ChangeStep = EFloorChangeStep::Moving;
	BeginMovePhase(0);
}

void AFloorStructureManager::BeginMovePhase(int32 PhaseIndex)
{
	ActivePhaseIndex = PhaseIndex;
	StepElapsed = 0.f;
	if (!ActivePhases.IsValidIndex(PhaseIndex))
	{
		FinishChange();
	}
}

float AFloorStructureManager::GetMoveDuration(const FFloorResolvedMove& Move) const
{
	if (Move.MoveDurationOverride > 0.f)
	{
		return Move.MoveDurationOverride;
	}
	float Distance = 0.f;
	for (int32 I = 1; I < Move.PathSlots.Num(); ++I)
	{
		Distance += FVector::Dist(SlotToWorld(Move.PathSlots[I - 1]), SlotToWorld(Move.PathSlots[I]));
	}
	if (Distance <= KINDA_SMALL_NUMBER)
	{
		Distance = HorizontalSlotSize; // その場で回転するだけの場合も 1 スロット分の時間をかける
	}
	return Distance / FMath::Max(DefaultMoveSpeed, 1.f);
}

FTransform AFloorStructureManager::EvaluateMoveTransform(const FFloorResolvedMove& Move, float Alpha) const
{
	// Waypoint 列に沿った区分線形補間（決定書 §5: 各区間は軸平行）
	FVector Location = SlotToWorld(Move.TargetSlot);
	const int32 Segments = Move.PathSlots.Num() - 1;
	if (Segments > 0)
	{
		const float Scaled = FMath::Clamp(Alpha, 0.f, 1.f) * Segments;
		const int32 Index = FMath::Min(FMath::FloorToInt(Scaled), Segments - 1);
		Location = FMath::Lerp(SlotToWorld(Move.PathSlots[Index]), SlotToWorld(Move.PathSlots[Index + 1]), Scaled - Index);
	}
	const float StartYaw = Move.StartYawSteps * 90.f;
	const float DeltaYaw = FRotator::NormalizeAxis((Move.TargetYawSteps - Move.StartYawSteps) * 90.f);
	return FTransform(FRotator(0.f, StartYaw + DeltaYaw * FMath::Clamp(Alpha, 0.f, 1.f), 0.f), Location);
}

void AFloorStructureManager::TickMoving(float DeltaSeconds)
{
	if (!ActivePhases.IsValidIndex(ActivePhaseIndex))
	{
		FinishChange();
		return;
	}
	StepElapsed += DeltaSeconds;

	// 5. MovePhase 昇順に、フェーズ内の全モジュール到着で次フェーズへ (LF-MOD-010)
	const int32 Phase = ActivePhases[ActivePhaseIndex];
	bool bPhaseDone = true;
	for (const FFloorResolvedMove& Move : ActivePlan.Moves)
	{
		if (Move.MovePhase != Phase)
		{
			continue;
		}
		AFloorModule* Module = FindModule(Move.ModuleId);
		if (!Module)
		{
			RollbackChange(TEXT("ModuleMissing"));
			return;
		}
		const float Alpha = FMath::Clamp(StepElapsed / GetMoveDuration(Move), 0.f, 1.f);
		bPhaseDone &= Alpha >= 1.f;

		// エラー注入（LF-TST-006）: 最初のフェーズの途中で失敗させる
		if (bFailInjectedForActive && Alpha >= 0.5f)
		{
			RollbackChange(TEXT("InjectedFailure"));
			return;
		}
		const FTransform Transform = EvaluateMoveTransform(Move, Alpha);
		Module->SetActorLocationAndRotation(Transform.GetLocation(), Transform.GetRotation());
	}

	if (bPhaseDone)
	{
		BeginMovePhase(ActivePhaseIndex + 1);
	}
}

void AFloorStructureManager::FinishChange()
{
	// 6. 確定: 目標Transformへ厳密にスナップ（決定書 §5）
	for (const FFloorResolvedMove& Move : ActivePlan.Moves)
	{
		if (AFloorModule* Module = FindModule(Move.ModuleId))
		{
			const FTransform Target = MakeModuleTransform(Move.TargetSlot, Move.TargetYawSteps);
			Module->SetActorLocationAndRotation(Target.GetLocation(), Target.GetRotation());
		}
	}
	const UFloorLayoutData* Layout = ActiveLayout;
	CurrentLayoutId = Layout ? Layout->LayoutId : NAME_None;
	EndChangeCommon();

	UE_LOG(LogFloorStructure, Log, TEXT("ChangeId=%d Layout=%s Result=Applied Connections=%d PoweredNodes=%d"), ActiveChangeId,
		Layout ? *Layout->LayoutId.ToString() : TEXT("None"), CurrentState.Physical.GetConnections().Num(), CurrentState.Power.GetPoweredNodes().Num());
	OnLayoutApplied.Broadcast(Layout);
}

void AFloorStructureManager::RollbackChange(const TCHAR* Reason)
{
	// 旧配置スナップショットへ全モジュールを戻す（部分適用を残さない, LF-LAY-008）
	for (const TPair<FName, FTransform>& Pair : ActiveStartTransforms)
	{
		if (AFloorModule* Module = FindModule(Pair.Key))
		{
			Module->SetActorLocationAndRotation(Pair.Value.GetLocation(), Pair.Value.GetRotation());
		}
	}
	const UFloorLayoutData* Layout = ActiveLayout;
	EndChangeCommon();

	UE_LOG(LogFloorStructure, Warning, TEXT("ChangeId=%d Layout=%s Result=RolledBack Reason=%s"), ActiveChangeId,
		Layout ? *Layout->LayoutId.ToString() : TEXT("None"), Reason);
	OnStructureChangeRolledBack.Broadcast(Layout);
}

void AFloorStructureManager::EndChangeCommon()
{
	for (const FFloorResolvedMove& Move : ActivePlan.Moves)
	{
		if (AFloorModule* Module = FindModule(Move.ModuleId))
		{
			Module->SetModuleState(EFloorModuleState::Normal);
		}
	}
	ResumePausedProps();

	// 6〜7: 接続 → 電力 → 扉 → 通行を再計算し、物理接続が成立した接続口のシャッターを開く
	ChangeStep = EFloorChangeStep::Idle;
	bStructureChanging = false;
	RecomputeGraphs();
	SetPlayerInputLocked(false);

	ActiveLayout = nullptr;
	ActiveAffectedConnectors.Reset();
	ActiveStartTransforms.Reset();
	ActivePhases.Reset();
}

void AFloorStructureManager::PausePropsInModule(AFloorModule* Module)
{
	// 登録された小物 = モジュールに Attach された Actor、または Actor タグ LF_Prop を持ちモジュール内にある Actor（LF-MOV-008/009）
	TArray<AActor*> Candidates;
	Module->GetAttachedActors(Candidates, true, true);
	FIntVector Slot;
	int32 Yaw = 0;
	GetCurrentPlacement(Module, Slot, Yaw);
	const TArray<FIntVector> Cells = Module->GetOccupiedCells(Slot, Yaw);
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(TEXT("LF_Prop")) && FFloorOccupancy::IsInsideCells(Cells, It->GetActorLocation(), GetGridSpec()))
		{
			Candidates.AddUnique(*It);
		}
	}

	for (AActor* Actor : Candidates)
	{
		UPrimitiveComponent* Body = Cast<UPrimitiveComponent>(Actor->GetRootComponent());
		if (!Body || !Body->IsSimulatingPhysics())
		{
			continue;
		}
		FFloorPausedProp& Paused = PausedProps.AddDefaulted_GetRef();
		Paused.Body = Body;
		// 速度はモジュール基準で保存し、到着後の向きに合わせて戻す
		Paused.LinearVelocity = Module->GetActorTransform().InverseTransformVectorNoScale(Body->GetPhysicsLinearVelocity());
		Paused.AngularVelocity = Module->GetActorTransform().InverseTransformVectorNoScale(Body->GetPhysicsAngularVelocityInDegrees());
		Body->SetSimulatePhysics(false);
		Actor->AttachToActor(Module, FAttachmentTransformRules::KeepWorldTransform);
	}
}

void AFloorStructureManager::ResumePausedProps()
{
	for (const FFloorPausedProp& Paused : PausedProps)
	{
		UPrimitiveComponent* Body = Paused.Body.Get();
		if (!Body || !Body->GetOwner())
		{
			continue;
		}
		const AActor* Parent = Body->GetOwner()->GetAttachParentActor();
		const FTransform ParentTransform = Parent ? Parent->GetActorTransform() : FTransform::Identity;
		Body->GetOwner()->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		Body->SetSimulatePhysics(true);
		Body->SetPhysicsLinearVelocity(ParentTransform.TransformVectorNoScale(Paused.LinearVelocity));
		Body->SetPhysicsAngularVelocityInDegrees(ParentTransform.TransformVectorNoScale(Paused.AngularVelocity));
	}
	PausedProps.Reset();
}

void AFloorStructureManager::SetPlayerInputLocked(bool bLocked)
{
	// 移動・インタラクトを制限し、カメラは許可する (LF-MOV-014)。インタラクトは IsStructureChanging で各端末が判定する
	if (bInputLocked == bLocked)
	{
		return;
	}
	bInputLocked = bLocked;
	if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		PC->SetIgnoreMoveInput(bLocked);
	}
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

FFloorZoneSnapshot AFloorStructureManager::CaptureSnapshot() const
{
	FFloorZoneSnapshot Snapshot;
	if (bStructureChanging)
	{
		return Snapshot; // 演出途中の中間Transformは保存しない（LF-SAV-003）
	}
	Snapshot.ZoneId = ZoneId;
	Snapshot.LayoutId = CurrentLayoutId;
	for (const TPair<FName, TObjectPtr<AFloorModule>>& Pair : Modules)
	{
		FFloorModuleSnapshot& Module = Snapshot.Modules.Add(Pair.Key);
		GetCurrentPlacement(Pair.Value, Module.Slot, Module.YawSteps);
	}
	for (const TPair<FName, TObjectPtr<UFloorPowerNodeComponent>>& Pair : PowerNodes)
	{
		if (Pair.Value && (Pair.Value->NodeType == EFloorPowerNodeType::Source || Pair.Value->NodeType == EFloorPowerNodeType::Switch))
		{
			Snapshot.PowerSwitches.Add(Pair.Key, Pair.Value->IsOn());
		}
	}
	for (const TPair<FName, TObjectPtr<AFloorDoor>>& Pair : Doors)
	{
		if (Pair.Value)
		{
			// 開閉中は動作完了後の状態で保存する
			EFloorDoorState State = Pair.Value->GetDoorState();
			State = State == EFloorDoorState::Opening ? EFloorDoorState::Open : State == EFloorDoorState::Closing ? EFloorDoorState::Closed : State;
			Snapshot.Doors.Add(Pair.Key, (uint8)State);
		}
	}
	Snapshot.AnchoredModules = AnchoredModules.Array();
	return Snapshot;
}

bool AFloorStructureManager::RestoreSnapshot(const FFloorZoneSnapshot& Snapshot)
{
	if (bStructureChanging || !Snapshot.IsValid() || Snapshot.ZoneId != ZoneId)
	{
		UE_LOG(LogFloorStructure, Warning, TEXT("Zone=%s Restore=Rejected Changing=%d SnapshotZone=%s"),
			*ZoneId.ToString(), bStructureChanging ? 1 : 0, *Snapshot.ZoneId.ToString());
		return false;
	}

	for (const TPair<FName, FFloorModuleSnapshot>& Pair : Snapshot.Modules)
	{
		if (AFloorModule* Module = FindModule(Pair.Key))
		{
			const FTransform Target = MakeModuleTransform(Pair.Value.Slot, Pair.Value.YawSteps);
			Module->SetActorLocationAndRotation(Target.GetLocation(), Target.GetRotation());
			Module->SetModuleState(EFloorModuleState::Normal);
		}
	}
	for (const TPair<FName, bool>& Pair : Snapshot.PowerSwitches)
	{
		if (UFloorPowerNodeComponent* Node = FindPowerNode(Pair.Key))
		{
			Node->SetOnInternal(Pair.Value);
		}
	}
	{
		TGuardValue<bool> Guard(bRecomputing, true); // 扉の状態変化通知で途中の再計算をしない
		for (const TPair<FName, uint8>& Pair : Snapshot.Doors)
		{
			if (AFloorDoor* Door = FindDoor(Pair.Key))
			{
				Door->SetTargetState((EFloorDoorState)Pair.Value, /*bImmediate*/ true);
			}
		}
	}
	AnchoredModules = TSet<FName>(Snapshot.AnchoredModules);
	CurrentLayoutId = Snapshot.LayoutId;

	RecomputeGraphs(/*bImmediate*/ true);
	UE_LOG(LogFloorStructure, Log, TEXT("Zone=%s Restore=Applied Layout=%s"), *ZoneId.ToString(), *CurrentLayoutId.ToString());
	return true;
}

bool AFloorStructureManager::ResetPuzzle()
{
	if (!RestoreSnapshot(InitialSnapshot))
	{
		return false;
	}
	OnPuzzleReset.Broadcast();
	return true;
}

bool AFloorStructureManager::GetEntranceTransform(FTransform& OutTransform) const
{
	const AFloorModule* Entrance = EntranceModule.IsNone() ? nullptr : FindModule(EntranceModule);
	if (!Entrance)
	{
		// 指定なし: 最初に登録された固定モジュール
		for (const TPair<FName, TObjectPtr<AFloorModule>>& Pair : Modules)
		{
			if (Pair.Value && !Pair.Value->bIsMovable)
			{
				Entrance = Pair.Value;
				break;
			}
		}
	}
	if (!Entrance)
	{
		return false;
	}
	const FTransform ModuleTransform = Entrance->GetActorTransform();
	OutTransform = FTransform(FRotator(0.f, ModuleTransform.Rotator().Yaw + EntranceYaw, 0.f), ModuleTransform.TransformPosition(EntranceLocalOffset));
	return true;
}

void AFloorStructureManager::GetModulePower(FName ModuleId, int32& OutNodes, int32& OutPowered) const
{
	OutNodes = 0;
	OutPowered = 0;
	if (const AFloorModule* Module = FindModule(ModuleId))
	{
		for (const UFloorPowerNodeComponent* Node : Module->GetComponentsInModule<UFloorPowerNodeComponent>())
		{
			++OutNodes;
			OutPowered += CurrentState.Power.IsPowered(Node->NodeId) ? 1 : 0;
		}
	}
}

FFloorMapState AFloorStructureManager::GetMapState() const
{
	FFloorMapState State;
	State.Grid = GetGridSpec();
	for (const TPair<FName, TObjectPtr<AFloorModule>>& Pair : Modules)
	{
		FFloorMapModule& Entry = State.Modules.AddDefaulted_GetRef();
		Entry.ModuleId = Pair.Key;
		GetCurrentPlacement(Pair.Value, Entry.Slot, Entry.YawSteps);
		Entry.Cells = Pair.Value->GetOccupiedCells(Entry.Slot, Entry.YawSteps);
		Entry.bMovable = Pair.Value->bIsMovable;
		Entry.bAnchored = IsAnchored(Pair.Key);
	}
	State.BuildLinks(CurrentState);
	return State;
}

FFloorMapState AFloorStructureManager::GetPreviewMapState(const UFloorLayoutData* Layout, FFloorValidationResult* OutResult) const
{
	FFloorPlacementCheck Check;
	const FFloorValidationResult Result = EvaluateLayout(Layout, &Check, nullptr);
	if (OutResult)
	{
		*OutResult = Result;
	}

	// 決まらなかったモジュールは現在位置（固定上書き後の FinalPlacements を優先, LF-UI-006）
	TMap<FName, TPair<FIntVector, int32>> Final = Check.FinalPlacements;
	FFloorMapState State;
	State.Grid = GetGridSpec();
	for (const TPair<FName, TObjectPtr<AFloorModule>>& Pair : Modules)
	{
		FIntVector Slot;
		int32 Yaw = 0;
		GetCurrentPlacement(Pair.Value, Slot, Yaw);
		const TPair<FIntVector, int32>& Placement = Final.FindOrAdd(Pair.Key, TPair<FIntVector, int32>(Slot, Yaw));

		FFloorMapModule& Entry = State.Modules.AddDefaulted_GetRef();
		Entry.ModuleId = Pair.Key;
		Entry.Slot = Placement.Key;
		Entry.YawSteps = Placement.Value;
		Entry.Cells = Pair.Value->GetOccupiedCells(Entry.Slot, Entry.YawSteps);
		Entry.bMovable = Pair.Value->bIsMovable;
		Entry.bAnchored = IsAnchored(Pair.Key);
		Entry.bMoves = Check.Moves.ContainsByPredicate([&Pair](const FFloorResolvedMove& Move) { return Move.ModuleId == Pair.Key && Move.bMoves; });
	}
	FFloorZoneSimResult Sim;
	FFloorZoneSimulator::Simulate(GatherSimInput(&Final), Sim);
	State.BuildLinks(Sim);
	return State;
}

void AFloorStructureManager::FillPuzzleModel(FFloorPuzzleModel& Out) const
{
	// 現在の状態を開始状態とする（P3-02。区画の生成直後か初期化直後に呼ぶ）
	Out.ZoneId = ZoneId;
	Out.Modules = MakePlacementDescs();
	Out.StartInput = GatherSimInput(nullptr);
	Out.Grid = GetGridSpec();
	Out.Layouts.Reset();
	for (const UFloorLayoutData* Layout : AvailableLayouts)
	{
		if (Layout)
		{
			FFloorPuzzleLayout& Entry = Out.Layouts.AddDefaulted_GetRef();
			Entry.LayoutId = Layout->LayoutId;
			Entry.Placements = Layout->Placements;
		}
	}
}

bool AFloorStructureManager::IsKnownLayoutId(FName LayoutId) const
{
	if (LayoutId.IsNone() || LayoutId == InitialSnapshot.LayoutId)
	{
		return true;
	}
	auto Matches = [LayoutId](const UFloorLayoutData* Layout) { return Layout && Layout->LayoutId == LayoutId; };
	return AvailableLayouts.ContainsByPredicate(Matches) || EventLayouts.ContainsByPredicate(Matches);
}

TArray<FFloorDataIssueEntry> AFloorStructureManager::ValidateSnapshot(const FFloorZoneSnapshot& Snapshot) const
{
	TArray<FFloorDataIssueEntry> Issues;
	auto Add = [&Issues](EFloorDataIssue Code, FName Subject, FString Message)
	{
		FFloorDataIssueEntry& Entry = Issues.AddDefaulted_GetRef();
		Entry.Code = Code;
		Entry.Subject = Subject;
		Entry.Message = MoveTemp(Message);
	};

	if (Snapshot.ZoneId != ZoneId)
	{
		Add(EFloorDataIssue::SaveZoneMismatch, Snapshot.ZoneId, FString::Printf(TEXT("スナップショットの区画 %s はこの区画 %s ではない"), *Snapshot.ZoneId.ToString(), *ZoneId.ToString()));
		return Issues;
	}

	// モジュールID（LF-SAV-008: 存在しないモジュールID）
	for (const TPair<FName, FFloorModuleSnapshot>& Pair : Snapshot.Modules)
	{
		if (!Modules.Contains(Pair.Key))
		{
			Add(EFloorDataIssue::SaveUnknownModule, Pair.Key, TEXT("区画に存在しないモジュール"));
		}
	}
	for (const TPair<FName, TObjectPtr<AFloorModule>>& Pair : Modules)
	{
		if (!Snapshot.Modules.Contains(Pair.Key))
		{
			Add(EFloorDataIssue::SaveMissingModule, Pair.Key, TEXT("スナップショットに無いモジュール"));
		}
	}

	// Layout ID（LF-TST-015: 古い Layout ID）
	if (!IsKnownLayoutId(Snapshot.LayoutId))
	{
		Add(EFloorDataIssue::SaveUnknownLayout, Snapshot.LayoutId, TEXT("この区画で使えない Layout ID"));
	}

	// 配置: 固定モジュールは動かない・移動モジュールは許可された位置と向き・セルが重ならない
	TMap<FIntVector, FName> Occupied;
	for (const FFloorModulePlacementDesc& Desc : MakePlacementDescs())
	{
		const FFloorModuleSnapshot* Saved = Snapshot.Modules.Find(Desc.ModuleId);
		if (!Saved)
		{
			continue;
		}
		if (!Desc.bIsMovable)
		{
			const FFloorModuleSnapshot* Initial = InitialSnapshot.Modules.Find(Desc.ModuleId);
			if (Initial && (Initial->Slot != Saved->Slot || Initial->YawSteps != Saved->YawSteps))
			{
				Add(EFloorDataIssue::SaveInvalidPlacement, Desc.ModuleId, TEXT("固定モジュールの位置が開始時と違う"));
			}
		}
		else if ((Desc.AllowedSlots.Num() > 0 && !Desc.AllowedSlots.Contains(Saved->Slot)) || !Desc.AllowedYawSteps.Contains(Saved->YawSteps))
		{
			Add(EFloorDataIssue::SaveInvalidPlacement, Desc.ModuleId, FString::Printf(TEXT("許可されていない位置/向き %s Yaw=%d"), *Saved->Slot.ToString(), Saved->YawSteps));
		}
		for (const FIntVector& Cell : Desc.GetCells(Saved->Slot, Saved->YawSteps))
		{
			if (const FName* Other = Occupied.Find(Cell))
			{
				Add(EFloorDataIssue::SaveInvalidPlacement, Desc.ModuleId, FString::Printf(TEXT("セル %s が %s と重なる"), *Cell.ToString(), *Other->ToString()));
			}
			else
			{
				Occupied.Add(Cell, Desc.ModuleId);
			}
		}
	}

	// 固定（LF-SAV-004）
	for (const FName& Anchored : Snapshot.AnchoredModules)
	{
		const AFloorModule* Module = FindModule(Anchored);
		if (!Module || !Module->bHasAnchorPoint)
		{
			Add(EFloorDataIssue::SaveInvalidAnchor, Anchored, TEXT("固定できないモジュール（存在しない・固定ポイントなし）"));
		}
	}
	if (Snapshot.AnchoredModules.Num() > MaxAnchorCount)
	{
		Add(EFloorDataIssue::SaveInvalidAnchor, NAME_None, FString::Printf(TEXT("固定数 %d が上限 %d を超える"), Snapshot.AnchoredModules.Num(), MaxAnchorCount));
	}

	// 電力ノード・扉
	for (const TPair<FName, bool>& Pair : Snapshot.PowerSwitches)
	{
		const UFloorPowerNodeComponent* Node = FindPowerNode(Pair.Key);
		if (!Node || (Node->NodeType != EFloorPowerNodeType::Source && Node->NodeType != EFloorPowerNodeType::Switch))
		{
			Add(EFloorDataIssue::SaveUnknownFacility, Pair.Key, TEXT("存在しない電源/スイッチ"));
		}
	}
	const UEnum* DoorEnum = StaticEnum<EFloorDoorState>();
	for (const TPair<FName, uint8>& Pair : Snapshot.Doors)
	{
		if (!FindDoor(Pair.Key))
		{
			Add(EFloorDataIssue::SaveUnknownFacility, Pair.Key, TEXT("存在しない扉"));
		}
		else if (!DoorEnum->IsValidEnumValue(Pair.Value))
		{
			Add(EFloorDataIssue::SaveUnknownFacility, Pair.Key, FString::Printf(TEXT("扉の状態値 %d が範囲外"), Pair.Value));
		}
	}
	return Issues;
}

void AFloorStructureManager::RegisterEventLayout(UFloorLayoutData* Layout)
{
	if (Layout)
	{
		EventLayouts.AddUnique(Layout);
	}
}

void AFloorStructureManager::ApplyLayoutToStartState(const UFloorLayoutData* Layout)
{
	if (!Layout)
	{
		return;
	}
	for (const FFloorModulePlacement& Placement : Layout->Placements)
	{
		if (FFloorModuleSnapshot* Module = InitialSnapshot.Modules.Find(Placement.ModuleId))
		{
			Module->Slot = Placement.TargetSlot;
			Module->YawSteps = Placement.TargetYawSteps;
		}
	}
	InitialSnapshot.LayoutId = Layout->LayoutId;
	UE_LOG(LogFloorStructure, Log, TEXT("Zone=%s StartState updated by Layout=%s (Q-31)"), *ZoneId.ToString(), *Layout->LayoutId.ToString());
}
