// LOST FLOOR - 自動構造変更（基本, P3-05）
// 参照仕様: LF-AUT-001〜006, 008, 009, 011, 013、LF-UI-009、05 Q-27 / Q-31

#include "Structure/FloorStructureEvent.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorLayoutData.h"
#include "Save/FloorSaveSubsystem.h"
#include "Gameplay/FloorRespawnComponent.h"
#include "Gameplay/FloorInteractionComponent.h"
#include "Gameplay/FloorText.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "EngineUtils.h"

AFloorStructureEvent::AFloorStructureEvent()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = false; // ポーズ中は予兆・延期の時間を進めない（LF-FLW-005）
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

AFloorStructureManager* AFloorStructureEvent::GetManager() const
{
	if (!CachedManager.IsValid() && GetWorld())
	{
		for (TActorIterator<AFloorStructureManager> It(GetWorld()); It; ++It)
		{
			if (It->ZoneId == ZoneId)
			{
				CachedManager = *It;
				break;
			}
		}
	}
	return CachedManager.Get();
}

void AFloorStructureEvent::BeginPlay()
{
	Super::BeginPlay();
	if (AFloorStructureManager* Manager = GetManager())
	{
		Manager->RegisterEventLayout(Layout);
		Manager->OnLayoutApplied.AddDynamic(this, &AFloorStructureEvent::HandleLayoutApplied);
		Manager->OnStructureChangeRolledBack.AddDynamic(this, &AFloorStructureEvent::HandleRolledBack);
		Manager->OnPuzzleReset.AddUObject(this, &AFloorStructureEvent::HandlePuzzleReset);
		bBound = true;
	}
	else
	{
		UE_LOG(LogFloorStructure, Warning, TEXT("[Event] %s: zone %s not found"), *EventId.ToString(), *ZoneId.ToString());
	}
	SyncFromHistory();
}

void AFloorStructureEvent::SetState(EFloorEventState NewState)
{
	if (State == NewState)
	{
		return;
	}
	State = NewState;
	UE_LOG(LogFloorStructure, Log, TEXT("[Event] %s State=%s Reason=%s"), *EventId.ToString(),
		*StaticEnum<EFloorEventState>()->GetNameStringByValue((int64)State),
		*StaticEnum<EFloorEventBlockReason>()->GetNameStringByValue((int64)BlockReason));
	OnEventStateChanged.Broadcast(this, State);
}

bool AFloorStructureEvent::Trigger()
{
	if (State != EFloorEventState::Idle || !Layout || !GetManager())
	{
		return false;
	}
	WarningRemaining = WarningSeconds;
	BlockReason = EFloorEventBlockReason::None;
	SetState(EFloorEventState::Warning);
	if (!TriggeredFlag.IsNone())
	{
		if (UFloorSaveSubsystem* Save = GetWorld()->GetSubsystem<UFloorSaveSubsystem>())
		{
			Save->SetFlag(TriggeredFlag);
		}
	}
	if (WarningSeconds <= 0.f)
	{
		TryExecute();
	}
	return true;
}

EFloorEventBlockReason AFloorStructureEvent::EvaluateBlockReason() const
{
	const AFloorStructureManager* Manager = GetManager();
	if (!Manager || !Layout)
	{
		return EFloorEventBlockReason::Invalid;
	}
	if (Manager->IsStructureChanging())
	{
		return EFloorEventBlockReason::StructureBusy;
	}
	// 固定中のモジュールを動かすなら保留（自動解除しない, LF-AUT-011）
	for (const FFloorModulePlacement& Placement : Layout->Placements)
	{
		if (!Manager->IsAnchored(Placement.ModuleId))
		{
			continue;
		}
		if (const AFloorModule* Module = Manager->FindModule(Placement.ModuleId))
		{
			FIntVector Slot;
			int32 Yaw = 0;
			Manager->GetCurrentPlacement(Module, Slot, Yaw);
			if (Slot != Placement.TargetSlot || Yaw != Placement.TargetYawSteps)
			{
				return EFloorEventBlockReason::AnchorConflict;
			}
		}
	}
	// 変更後に孤立する区画（08 §9.3）
	const FName PlayerModule = Manager->GetPlayerModule();
	if (!PlayerModule.IsNone() && UnsafeModules.Contains(PlayerModule))
	{
		return EFloorEventBlockReason::PlayerInUnsafeModule;
	}
	// 手動変更と同じ検証（LF-AUT-006）: 占有・境界・配置
	const FFloorValidationResult Preview = Manager->PreviewLayout(Layout);
	if (Preview.Result == EFloorPreviewResult::NotExecutable)
	{
		if (Preview.Reasons.Contains(EFloorRejectReason::PlayerOccupied))
		{
			return EFloorEventBlockReason::PlayerOnMovingModule;
		}
		if (Preview.Reasons.Contains(EFloorRejectReason::BoundaryOccupied))
		{
			return EFloorEventBlockReason::PlayerAtBoundary;
		}
		if (Preview.Reasons.Contains(EFloorRejectReason::AlreadyMoving))
		{
			return EFloorEventBlockReason::StructureBusy;
		}
		return EFloorEventBlockReason::Invalid;
	}
	return EFloorEventBlockReason::None;
}

void AFloorStructureEvent::TryExecute()
{
	ReevaluateElapsed = 0.f;
	BlockReason = EvaluateBlockReason();
	if (BlockReason == EFloorEventBlockReason::None)
	{
		AFloorStructureManager* Manager = GetManager();
		Manager->RequestApplyLayout(Layout);
		if (Manager->IsStructureChanging())
		{
			SetState(EFloorEventState::Running);
			return;
		}
		BlockReason = EFloorEventBlockReason::Invalid;
	}
	const EFloorEventState Next = BlockReason == EFloorEventBlockReason::AnchorConflict ? EFloorEventState::Pending : EFloorEventState::Deferred;
	if (State != Next)
	{
		SetState(Next);
	}
}

void AFloorStructureEvent::Complete()
{
	BlockReason = EFloorEventBlockReason::None;
	SetState(EFloorEventState::Completed);
	UWorld* World = GetWorld();
	AFloorStructureManager* Manager = GetManager();
	// 区画の開始状態と記録中のチェックポイントに含める（Q-31: 初期化・落下復帰でイベント前に戻して詰ませない）
	Manager->ApplyLayoutToStartState(Layout);
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		if (UFloorRespawnComponent* Respawn = It->IsValid() ? (*It)->FindComponentByClass<UFloorRespawnComponent>() : nullptr)
		{
			Respawn->ApplyLayoutToCheckpoint(ZoneId, Layout);
		}
		if (UFloorInteractionComponent* Interaction = !CompletedMessage.IsEmpty() && It->IsValid() ? (*It)->FindComponentByClass<UFloorInteractionComponent>() : nullptr)
		{
			Interaction->ShowMessage(CompletedMessage);
		}
	}
	// 発生履歴（LF-AUT-009 / LF-SAV-005）と自動保存（重要イベント, LF-SAV-015）
	if (UFloorSaveSubsystem* Save = World->GetSubsystem<UFloorSaveSubsystem>())
	{
		Save->MarkEventCompleted(EventId);
		if (!CompletedFlag.IsNone())
		{
			Save->SetFlag(CompletedFlag);
		}
		Save->RequestAutoSave(TEXT("Event"));
	}
}

bool AFloorStructureEvent::SyncFromHistory()
{
	const UFloorSaveSubsystem* Save = GetWorld() ? GetWorld()->GetSubsystem<UFloorSaveSubsystem>() : nullptr;
	if (!Save || !Save->IsEventCompleted(EventId))
	{
		return false;
	}
	if (State != EFloorEventState::Completed)
	{
		BlockReason = EFloorEventBlockReason::None;
		if (AFloorStructureManager* Manager = GetManager())
		{
			Manager->ApplyLayoutToStartState(Layout);
		}
		SetState(EFloorEventState::Completed);
	}
	return true;
}

void AFloorStructureEvent::HandleLayoutApplied(const UFloorLayoutData* AppliedLayout)
{
	if (State == EFloorEventState::Running && AppliedLayout == Layout)
	{
		Complete();
	}
}

void AFloorStructureEvent::HandleRolledBack(const UFloorLayoutData* RolledBackLayout)
{
	if (State == EFloorEventState::Running && RolledBackLayout == Layout)
	{
		BlockReason = EFloorEventBlockReason::Invalid;
		SetState(EFloorEventState::Deferred); // 条件を確かめ直して 1 回だけ実行し直す
	}
}

void AFloorStructureEvent::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	switch (State)
	{
	case EFloorEventState::Idle:
		if (TriggerType == EFloorEventTrigger::EnterModule && !TriggerModule.IsNone())
		{
			const AFloorStructureManager* Manager = GetManager();
			if (Manager && Manager->GetPlayerModule() == TriggerModule)
			{
				Trigger();
			}
		}
		break;
	case EFloorEventState::Warning:
		WarningRemaining -= DeltaSeconds;
		if (WarningRemaining <= 0.f)
		{
			WarningRemaining = 0.f;
			TryExecute();
		}
		break;
	case EFloorEventState::Deferred:
	case EFloorEventState::Pending:
		ReevaluateElapsed += DeltaSeconds;
		if (ReevaluateElapsed >= ReevaluateInterval)
		{
			TryExecute();
		}
		break;
	default:
		break;
	}
}

FText AFloorStructureEvent::GetHudText() const
{
	switch (State)
	{
	case EFloorEventState::Warning:
		return FText::Format(FloorText::Get(TEXT("UI_EventWarning")), FText::AsNumber(FMath::CeilToInt(WarningRemaining)), WarningText);
	case EFloorEventState::Deferred:
	case EFloorEventState::Pending:
	{
		const FString Key = TEXT("EVT_Reason_") + StaticEnum<EFloorEventBlockReason>()->GetNameStringByValue((int64)BlockReason);
		return FText::Format(FloorText::Get(TEXT("UI_EventDeferred")), FloorText::Get(*Key), WarningText);
	}
	default:
		return FText::GetEmpty();
	}
}

AFloorStructureEvent* AFloorStructureEvent::FindDisplayed(const UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AFloorStructureEvent> It(World); It; ++It)
	{
		const EFloorEventState S = It->GetState();
		if (S == EFloorEventState::Warning || S == EFloorEventState::Deferred || S == EFloorEventState::Pending)
		{
			return *It;
		}
	}
	return nullptr;
}

void AFloorStructureEvent::HandlePuzzleReset()
{
	if (State == EFloorEventState::Warning || State == EFloorEventState::Deferred || State == EFloorEventState::Pending)
	{
		BlockReason = EFloorEventBlockReason::None;
		WarningRemaining = 0.f;
		SetState(EFloorEventState::Idle);
	}
}
