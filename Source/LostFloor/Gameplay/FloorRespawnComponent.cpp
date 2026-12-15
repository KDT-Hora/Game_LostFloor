// LOST FLOOR - 重大失敗（落下）からのチェックポイント復帰

#include "Gameplay/FloorRespawnComponent.h"
#include "Gameplay/FloorCheckpoint.h"
#include "Gameplay/FloorInteractionComponent.h"
#include "Gameplay/FloorMapComponent.h"
#include "Gameplay/FloorText.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorLayoutData.h"
#include "Save/FloorSaveSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "EngineUtils.h"

UFloorRespawnComponent::UFloorRespawnComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

APawn* UFloorRespawnComponent::GetPawn() const
{
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	return PC ? PC->GetPawn() : nullptr;
}

float UFloorRespawnComponent::GetFootZ(const APawn* Pawn) const
{
	const ACharacter* Character = Cast<ACharacter>(Pawn);
	const float HalfHeight = Character && Character->GetCapsuleComponent() ? Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 0.f;
	return Pawn->GetActorLocation().Z - HalfHeight;
}

bool UFloorRespawnComponent::AnyStructureChanging() const
{
	for (TActorIterator<AFloorStructureManager> It(GetWorld()); It; ++It)
	{
		if (It->IsStructureChanging())
		{
			return true;
		}
	}
	return false;
}

bool UFloorRespawnComponent::CaptureAt(const FTransform& Transform, FName Id)
{
	if (AnyStructureChanging())
	{
		return false; // 変更途中の状態は記録しない（GR-14）
	}
	Snapshots.Reset();
	for (TActorIterator<AFloorStructureManager> It(GetWorld()); It; ++It)
	{
		Snapshots.Add(*It, It->CaptureSnapshot());
	}
	bHasCheckpoint = true;
	CheckpointId = Id;
	RespawnTransform = Transform;
	LastGroundedZ = Transform.GetLocation().Z;
	UE_LOG(LogFloorStructure, Log, TEXT("[Checkpoint] Id=%s Location=%s Zones=%d"), *Id.ToString(), *Transform.GetLocation().ToCompactString(), Snapshots.Num());
	return true;
}

bool UFloorRespawnComponent::CaptureStartCheckpoint()
{
	const APawn* Pawn = GetPawn();
	if (!Pawn)
	{
		return false;
	}
	bCheckpointOverridesFallLimit = false;
	const FVector Foot(Pawn->GetActorLocation().X, Pawn->GetActorLocation().Y, GetFootZ(Pawn));
	return CaptureAt(FTransform(FRotator(0.f, Pawn->GetActorRotation().Yaw, 0.f), Foot), TEXT("Start"));
}

bool UFloorRespawnComponent::ActivateCheckpoint(AFloorCheckpoint* Checkpoint)
{
	if (!Checkpoint || !CaptureAt(Checkpoint->GetRespawnTransform(), Checkpoint->CheckpointId.IsNone() ? Checkpoint->GetFName() : Checkpoint->CheckpointId))
	{
		return false;
	}
	bCheckpointOverridesFallLimit = Checkpoint->bOverrideFallLimit;
	CheckpointFallLimitZ = Checkpoint->FallLimitZ;
	// チェックポイント到達で自動保存（LF-SAV-001）
	if (UFloorSaveSubsystem* Save = GetWorld() ? GetWorld()->GetSubsystem<UFloorSaveSubsystem>() : nullptr)
	{
		Save->RequestAutoSave(TEXT("Checkpoint"));
	}
	return true;
}

bool UFloorRespawnComponent::ReportFailure(EFloorFailureKind Kind)
{
	if (!bHasCheckpoint || IsInSafeTime() || !GetPawn())
	{
		return false; // 復帰直後の連続失敗を防ぐ（LF-PLY-011 / LF-HZD-006）
	}
	ReturnToCheckpoint(Kind);
	return true;
}

void UFloorRespawnComponent::ReturnToCheckpoint(EFloorFailureKind Kind)
{
	UE_LOG(LogFloorStructure, Log, TEXT("[Respawn] Reason=%s Checkpoint=%s"), *StaticEnum<EFloorFailureKind>()->GetNameStringByValue((int64)Kind), *CheckpointId.ToString());

	// 開いている画面を閉じ、移動ロックを残さない（LF-PLY-008）
	if (UFloorInteractionComponent* Interaction = GetOwner()->FindComponentByClass<UFloorInteractionComponent>())
	{
		Interaction->CloseMenu();
		Interaction->ShowMessage(FloorText::Get(TEXT("MSG_ReturnedToCheckpoint")));
	}
	if (UFloorMapComponent* Map = GetOwner()->FindComponentByClass<UFloorMapComponent>())
	{
		Map->CloseMap();
	}

	RestoreAndTeleport();
	OnReturnedToCheckpoint.Broadcast(Kind);
}

void UFloorRespawnComponent::RestoreAndTeleport()
{
	APawn* Pawn = GetPawn();
	APlayerController* PC = Cast<APlayerController>(GetOwner());

	// 構造・電力・扉・アンカーを記録時へ戻す（GR-14）。変更中なら終わってから
	PendingRestore = Snapshots;
	TryRestorePending();
	if (!Pawn)
	{
		return;
	}

	// 位置を戻す
	const ACharacter* Character = Cast<ACharacter>(Pawn);
	const float HalfHeight = Character && Character->GetCapsuleComponent() ? Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 0.f;
	Pawn->SetActorLocationAndRotation(RespawnTransform.GetLocation() + FVector(0.f, 0.f, HalfHeight + 2.f), RespawnTransform.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
	if (Character && Character->GetCharacterMovement())
	{
		Character->GetCharacterMovement()->StopMovementImmediately();
	}
	if (PC)
	{
		PC->SetControlRotation(FRotator(-30.f, RespawnTransform.Rotator().Yaw, 0.f));
	}
	LastGroundedZ = RespawnTransform.GetLocation().Z;
	SafeRemaining = SafeTime;
}

void UFloorRespawnComponent::TryRestorePending()
{
	for (auto It = PendingRestore.CreateIterator(); It; ++It)
	{
		AFloorStructureManager* Manager = It.Key().Get();
		if (!Manager)
		{
			It.RemoveCurrent();
		}
		else if (!Manager->IsStructureChanging() && Manager->RestoreSnapshot(It.Value()))
		{
			It.RemoveCurrent();
		}
	}
}

void UFloorRespawnComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	APawn* Pawn = GetPawn();
	if (!Pawn)
	{
		return;
	}
	if (!bHasCheckpoint)
	{
		CaptureStartCheckpoint();
		return;
	}
	UpdateCurrentZone();
	if (PendingRestore.Num() > 0)
	{
		TryRestorePending();
	}

	const float FootZ = GetFootZ(Pawn);
	const FVector Foot(Pawn->GetActorLocation().X, Pawn->GetActorLocation().Y, FootZ);

	// チェックポイントの更新（範囲に入った別のチェックポイント）
	for (TActorIterator<AFloorCheckpoint> It(GetWorld()); It; ++It)
	{
		const FName Id = It->CheckpointId.IsNone() ? It->GetFName() : It->CheckpointId;
		const UFloorSaveSubsystem* SaveForFlag = GetWorld()->GetSubsystem<UFloorSaveSubsystem>();
		if (!It->RequiredFlag.IsNone() && !(SaveForFlag && SaveForFlag->HasFlag(It->RequiredFlag)))
		{
			continue; // 進行条件を満たすまで有効にしない（08 §8.1）
		}
		if (Id != CheckpointId && It->ContainsFoot(Foot) && ActivateCheckpoint(*It))
		{
			if (UFloorInteractionComponent* Interaction = GetOwner()->FindComponentByClass<UFloorInteractionComponent>())
			{
				Interaction->ShowMessage(FloorText::Get(TEXT("MSG_CheckpointReached")));
			}
			break;
		}
	}

	if (SafeRemaining > 0.f)
	{
		SafeRemaining -= DeltaTime;
		return;
	}

	// 落下（LF-HZD-010）
	const ACharacter* Character = Cast<ACharacter>(Pawn);
	if (Character && Character->GetCharacterMovement() && Character->GetCharacterMovement()->IsMovingOnGround())
	{
		LastGroundedZ = FootZ;
	}
	const bool bBelowLimit = bCheckpointOverridesFallLimit ? FootZ < CheckpointFallLimitZ : FootZ < LastGroundedZ - FallDistanceLimit;
	if (bBelowLimit)
	{
		ReportFailure(EFloorFailureKind::Fall);
	}
}

void UFloorRespawnComponent::GetCheckpointSnapshots(TArray<FFloorZoneSnapshot>& Out) const
{
	Out.Reset();
	for (const TPair<TWeakObjectPtr<AFloorStructureManager>, FFloorZoneSnapshot>& Pair : Snapshots)
	{
		Out.Add(Pair.Value);
	}
}

bool UFloorRespawnComponent::LoadCheckpoint(FName Id, const FTransform& Transform, const TArray<FFloorZoneSnapshot>& Zones)
{
	bool bAllMatched = true;
	Snapshots.Reset();
	for (const FFloorZoneSnapshot& Zone : Zones)
	{
		AFloorStructureManager* Found = nullptr;
		for (TActorIterator<AFloorStructureManager> It(GetWorld()); It; ++It)
		{
			if (It->ZoneId == Zone.ZoneId)
			{
				Found = *It;
				break;
			}
		}
		if (Found)
		{
			Snapshots.Add(Found, Zone);
		}
		else
		{
			bAllMatched = false;
			UE_LOG(LogFloorStructure, Warning, TEXT("[Checkpoint] Load: zone %s not found"), *Zone.ZoneId.ToString());
		}
	}
	bHasCheckpoint = true;
	CheckpointId = Id;
	RespawnTransform = Transform;
	bCheckpointOverridesFallLimit = false;
	for (TActorIterator<AFloorCheckpoint> It(GetWorld()); It; ++It)
	{
		if ((It->CheckpointId.IsNone() ? It->GetFName() : It->CheckpointId) == Id)
		{
			bCheckpointOverridesFallLimit = It->bOverrideFallLimit;
			CheckpointFallLimitZ = It->FallLimitZ;
			break;
		}
	}
	UE_LOG(LogFloorStructure, Log, TEXT("[Checkpoint] Load Id=%s Zones=%d"), *Id.ToString(), Snapshots.Num());
	RestoreAndTeleport();
	return bAllMatched;
}

void UFloorRespawnComponent::ApplyLayoutToCheckpoint(FName ZoneId, const UFloorLayoutData* Layout)
{
	if (!Layout)
	{
		return;
	}
	for (TPair<TWeakObjectPtr<AFloorStructureManager>, FFloorZoneSnapshot>& Pair : Snapshots)
	{
		if (Pair.Value.ZoneId != ZoneId)
		{
			continue;
		}
		for (const FFloorModulePlacement& Placement : Layout->Placements)
		{
			if (FFloorModuleSnapshot* Module = Pair.Value.Modules.Find(Placement.ModuleId))
			{
				Module->Slot = Placement.TargetSlot;
				Module->YawSteps = Placement.TargetYawSteps;
			}
		}
		Pair.Value.LayoutId = Layout->LayoutId;
	}
}

void UFloorRespawnComponent::UpdateCurrentZone()
{
	for (TActorIterator<AFloorStructureManager> It(GetWorld()); It; ++It)
	{
		if (!It->GetPlayerModule().IsNone())
		{
			LastZone = *It;
			return;
		}
	}
}

AFloorStructureManager* UFloorRespawnComponent::GetCurrentZoneManager() const
{
	for (TActorIterator<AFloorStructureManager> It(GetWorld()); It; ++It)
	{
		if (!It->GetPlayerModule().IsNone())
		{
			return *It;
		}
	}
	return LastZone.Get();
}

bool UFloorRespawnComponent::CanEmergencyReturn() const
{
	const AFloorStructureManager* Manager = GetCurrentZoneManager();
	FTransform Entrance;
	return Manager && GetPawn() && !Manager->IsStructureChanging() && Manager->GetEntranceTransform(Entrance);
}

bool UFloorRespawnComponent::EmergencyReturn()
{
	AFloorStructureManager* Manager = GetCurrentZoneManager();
	APawn* Pawn = GetPawn();
	FTransform Entrance;
	if (!Manager || !Pawn || Manager->IsStructureChanging() || !Manager->GetEntranceTransform(Entrance))
	{
		UE_LOG(LogFloorStructure, Warning, TEXT("[EmergencyReturn] refused (zone=%s)"), Manager ? *Manager->ZoneId.ToString() : TEXT("none"));
		return false;
	}
	// 端末の「パズルを初期化」と同じ開始状態へ（LF-SAV-012 / LF-TST-023）。記録・探索・権限は触らない
	if (!Manager->ResetPuzzle())
	{
		return false;
	}
	if (UFloorInteractionComponent* Interaction = GetOwner()->FindComponentByClass<UFloorInteractionComponent>())
	{
		Interaction->CloseMenu();
		Interaction->ShowMessage(FloorText::Get(TEXT("MSG_EmergencyReturned")));
	}
	if (UFloorMapComponent* Map = GetOwner()->FindComponentByClass<UFloorMapComponent>())
	{
		Map->CloseMap();
	}
	const ACharacter* Character = Cast<ACharacter>(Pawn);
	const float HalfHeight = Character && Character->GetCapsuleComponent() ? Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 0.f;
	Pawn->SetActorLocationAndRotation(Entrance.GetLocation() + FVector(0.f, 0.f, HalfHeight + 2.f), Entrance.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
	if (Character && Character->GetCharacterMovement())
	{
		Character->GetCharacterMovement()->StopMovementImmediately();
	}
	if (APlayerController* PC = Cast<APlayerController>(GetOwner()))
	{
		PC->SetControlRotation(FRotator(-30.f, Entrance.Rotator().Yaw, 0.f));
	}
	LastGroundedZ = Entrance.GetLocation().Z;
	SafeRemaining = SafeTime;
	LastZone = Manager;
	UE_LOG(LogFloorStructure, Log, TEXT("[EmergencyReturn] Zone=%s"), *Manager->ZoneId.ToString());
	return true;
}
