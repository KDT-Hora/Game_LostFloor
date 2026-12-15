// LOST FLOOR - 構造制御端末・電源端末・到達判定

#include "Gameplay/FloorTerminals.h"
#include "Save/FloorSaveSubsystem.h"
#include "Structure/FloorStructureEvent.h"
#include "Gameplay/FloorText.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorLayoutData.h"
#include "Power/FloorPowerNodeComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Character.h"
#include "UObject/ConstructorHelpers.h"
#include "EngineUtils.h"

// ---------------------------------------------------------------- 構造制御端末 (LF-PUZ-015)

namespace
{
	const TArray<TObjectPtr<UFloorLayoutData>>& ResolveLayouts(const AFloorStructureTerminal* Terminal)
	{
		static const TArray<TObjectPtr<UFloorLayoutData>> Empty;
		if (Terminal->Layouts.Num() > 0)
		{
			return Terminal->Layouts;
		}
		const AFloorStructureManager* Manager = Terminal->GetManager();
		return Manager ? Manager->AvailableLayouts : Empty;
	}
}

int32 AFloorStructureTerminal::GetEntryCount() const
{
	return ResolveLayouts(this).Num() + (bAllowPuzzleReset ? 1 : 0);
}

bool AFloorStructureTerminal::IsResetEntry(int32 Index) const
{
	return bAllowPuzzleReset && Index == ResolveLayouts(this).Num();
}

const UFloorLayoutData* AFloorStructureTerminal::GetEntryLayout(int32 Index) const
{
	const TArray<TObjectPtr<UFloorLayoutData>>& List = ResolveLayouts(this);
	return List.IsValidIndex(Index) ? List[Index].Get() : nullptr;
}

FText AFloorStructureTerminal::GetEntryLabel(int32 Index) const
{
	if (IsResetEntry(Index))
	{
		return FloorText::Get(TEXT("TERM_Reset"));
	}
	const UFloorLayoutData* Layout = GetEntryLayout(Index);
	if (!Layout)
	{
		return FText::GetEmpty();
	}
	return Layout->DisplayName.IsEmpty() ? FText::FromName(Layout->LayoutId) : Layout->DisplayName;
}

FFloorValidationResult AFloorStructureTerminal::PreviewEntry(int32 Index) const
{
	FFloorValidationResult Result;
	const AFloorStructureManager* Manager = GetManager();
	if (IsResetEntry(Index))
	{
		Result.Result = (Manager && !Manager->IsStructureChanging()) ? EFloorPreviewResult::Executable : EFloorPreviewResult::NotExecutable;
		if (Result.Result != EFloorPreviewResult::Executable)
		{
			Result.Reasons.Add(EFloorRejectReason::AlreadyMoving);
		}
		return Result;
	}
	if (!Manager || !GetEntryLayout(Index))
	{
		Result.Reasons.Add(EFloorRejectReason::InvalidData);
		return Result;
	}
	return Manager->PreviewLayout(GetEntryLayout(Index));
}

bool AFloorStructureTerminal::ExecuteEntry(int32 Index, FFloorValidationResult& OutResult)
{
	AFloorStructureManager* Manager = GetManager();
	if (!Manager)
	{
		OutResult.Reasons.Add(EFloorRejectReason::InvalidData);
		return false;
	}
	if (IsResetEntry(Index))
	{
		OutResult = PreviewEntry(Index);
		if (!Manager->ResetPuzzle())
		{
			return false;
		}
		for (TActorIterator<AFloorGoal> It(GetWorld()); It; ++It)
		{
			if (It->ZoneId == ZoneId)
			{
				It->ResetGoal();
			}
		}
		return true;
	}
	// ConnectedButLocked / DestinationUnreachable も実行は可能（LF-LAY-006: 構造変更自体は成立する）
	OutResult = Manager->RequestApplyLayout(GetEntryLayout(Index));
	const bool bStarted = OutResult.Result != EFloorPreviewResult::NotExecutable;
	if (bStarted)
	{
		K2_OnInteracted(nullptr);
	}
	return bStarted;
}

// ---------------------------------------------------------------- 電源端末 (LF-PUZ-016)

bool AFloorPowerTerminal::IsNodeOn() const
{
	const AFloorStructureManager* Manager = GetManager();
	const UFloorPowerNodeComponent* Node = Manager ? Manager->FindPowerNode(NodeId) : nullptr;
	return Node && Node->IsOn();
}

bool AFloorPowerTerminal::CanInteract(const APawn* Pawn) const
{
	return Super::CanInteract(Pawn) && GetManager() && !(bOneWay && IsNodeOn());
}

FText AFloorPowerTerminal::Interact(APlayerController* Controller)
{
	AFloorStructureManager* Manager = GetManager();
	if (!Manager || !Manager->SetPowerNodeOn(NodeId, !IsNodeOn()))
	{
		return FloorText::Get(TEXT("MSG_PowerBusy"));
	}
	K2_OnInteracted(Controller);
	return FloorText::Get(IsNodeOn() ? TEXT("MSG_PowerOn") : TEXT("MSG_PowerOff"));
}

FText AFloorPowerTerminal::GetPromptLabel() const
{
	return FText::Format(FloorText::Get(TEXT("UI_PowerState")), DisplayName, FloorText::Get(IsNodeOn() ? TEXT("UI_On") : TEXT("UI_Off")));
}

// ---------------------------------------------------------------- 構造固定端末 (LF-ANC-004 / LF-ANC-006)

bool AFloorAnchorTerminal::CanInteract(const APawn* Pawn) const
{
	return Super::CanInteract(Pawn) && GetManager() && GetManager()->FindModule(ModuleId);
}

FText AFloorAnchorTerminal::Interact(APlayerController* Controller)
{
	AFloorStructureManager* Manager = GetManager();
	if (!Manager)
	{
		return FText::GetEmpty();
	}
	if (Manager->IsAnchored(ModuleId))
	{
		Manager->ReleaseAnchor(ModuleId);
		return FText::Format(FloorText::Get(TEXT("MSG_AnchorReleased")), FloorText::ForModule(ModuleId));
	}
	if (!Manager->AnchorModule(ModuleId))
	{
		return FText::Format(FloorText::Get(TEXT("MSG_AnchorRefused")), FText::AsNumber(Manager->MaxAnchorCount));
	}
	K2_OnInteracted(Controller);
	return FText::Format(FloorText::Get(TEXT("MSG_Anchored")), FloorText::ForModule(ModuleId));
}

FText AFloorAnchorTerminal::GetPromptLabel() const
{
	const AFloorStructureManager* Manager = GetManager();
	const bool bAnchored = Manager && Manager->IsAnchored(ModuleId);
	return FText::Format(FloorText::Get(TEXT("UI_AnchorState")), FloorText::ForModule(ModuleId), FloorText::Get(bAnchored ? TEXT("UI_Anchored") : TEXT("UI_Free")));
}

// ---------------------------------------------------------------- 到達判定 (LF-PUZ-012)

AFloorGoal::AFloorGoal()
{
	PrimaryActorTick.bCanEverTick = false;

	Area = CreateDefaultSubobject<UBoxComponent>(TEXT("Area"));
	Area->SetBoxExtent(FVector(150.f, 150.f, 150.f));
	Area->SetCollisionProfileName(TEXT("Trigger"));
	Area->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Area);

	Marker = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Marker"));
	Marker->SetupAttachment(Area);
	Marker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Marker->SetRelativeLocation(FVector(0.f, 0.f, -148.f));
	Marker->SetRelativeScale3D(FVector(1.5f, 1.5f, 0.02f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (Cylinder.Succeeded())
	{
		Marker->SetStaticMesh(Cylinder.Object);
	}
}

void AFloorGoal::BeginPlay()
{
	Super::BeginPlay();
	Area->OnComponentBeginOverlap.AddDynamic(this, &AFloorGoal::HandleOverlap);
}

void AFloorGoal::HandleOverlap(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*, int32, bool, const FHitResult&)
{
	const APawn* Pawn = Cast<APawn>(OtherActor);
	if (bCompleted || !Pawn || !Pawn->IsPlayerControlled())
	{
		return;
	}
	bCompleted = true;
	UE_LOG(LogFloorStructure, Log, TEXT("[Goal] Zone=%s Reached by %s"), *ZoneId.ToString(), *Pawn->GetName());
	OnGoalReached.Broadcast(this);
}

// ---------------------------------------------------------------- 整備端末 (LF-SAV-015)

FText AFloorMaintenanceTerminal::Interact(APlayerController* Controller)
{
	UFloorSaveSubsystem* Save = GetWorld() ? GetWorld()->GetSubsystem<UFloorSaveSubsystem>() : nullptr;
	if (!Save)
	{
		return FloorText::Get(TEXT("MSG_SaveRejected"));
	}
	const int32 Slot = UFloorSaveSubsystem::IsValidSlot(Save->GetActiveSlot()) ? Save->GetActiveSlot() : 1;
	if (Save->ManualSave(Slot) != EFloorSaveResult::Saved)
	{
		return FloorText::Get(TEXT("MSG_SaveRejected"));
	}
	K2_OnInteracted(Controller);
	return FloorText::Get(TEXT("UI_Saved"));
}

// ---------------------------------------------------------------- 設備の起動盤 (LF-AUT-001)

FText AFloorEventDevice::Interact(APlayerController* Controller)
{
	if (!Event || !Event->Trigger())
	{
		return FloorText::Get(TEXT("MSG_DeviceAlreadyStarted"));
	}
	K2_OnInteracted(Controller);
	return FloorText::Get(TEXT("MSG_DeviceStarted"));
}

FText AFloorEventDevice::GetPromptLabel() const
{
	const bool bStarted = Event && Event->GetState() != EFloorEventState::Idle;
	return bStarted ? FText::Format(FloorText::Get(TEXT("UI_DeviceStarted")), DisplayName) : DisplayName;
}
