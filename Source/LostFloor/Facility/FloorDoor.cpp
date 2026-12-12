// LOST FLOOR - 扉Actor

#include "Facility/FloorDoor.h"
#include "Structure/FloorModule.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	/** 扉板の寸法 cm（標準開口 240×300, LF-ART-003）。接続面から自モジュール側へ 30cm 内側に置く */
	const FVector PanelSize(20.f, 240.f, 300.f);
	constexpr float PanelInset = 30.f;
}

AFloorDoor::AFloorDoor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	DoorRoot = CreateDefaultSubobject<USceneComponent>(TEXT("DoorRoot"));
	DoorRoot->SetMobility(EComponentMobility::Movable);
	SetRootComponent(DoorRoot);

	PanelMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PanelMesh"));
	PanelMesh->SetupAttachment(DoorRoot);
	PanelMesh->SetMobility(EComponentMobility::Movable);
	PanelMesh->SetCollisionProfileName(TEXT("BlockAll"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded())
	{
		PanelMesh->SetStaticMesh(Cube.Object);
	}
}

void AFloorDoor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	State = InitialState;
	OpenAlpha = State == EFloorDoorState::Open ? 1.f : 0.f;
	UpdateVisual();
}

void AFloorDoor::BeginPlay()
{
	Super::BeginPlay();
	UpdateVisual();
}

AFloorModule* AFloorDoor::GetOwningModule() const
{
	return AFloorModule::FindOwningModule(this);
}

FFloorDoorDesc AFloorDoor::MakeDesc(int32 PlayerAccessLevel) const
{
	FFloorDoorDesc Desc;
	const AFloorModule* Module = GetOwningModule();
	Desc.DoorId = DoorId;
	Desc.ModuleId = Module ? Module->ModuleId : NAME_None;
	Desc.ConnectorId = ConnectorId;
	Desc.Type = DoorType;
	Desc.State = State;
	Desc.PowerConsumerNodeId = PowerConsumerNodeId;
	Desc.bAccessGranted = PlayerAccessLevel >= RequiredAccessLevel;
	Desc.FailState = FailState;
	return Desc;
}

bool AFloorDoor::RequestToggle()
{
	if (DoorType != EFloorDoorType::Manual)
	{
		return false;
	}
	switch (State)
	{
	case EFloorDoorState::Closed: SetTargetState(EFloorDoorState::Open); return true;
	case EFloorDoorState::Open:   SetTargetState(EFloorDoorState::Closed); return true;
	default:                      return false;
	}
}

void AFloorDoor::SetTargetState(EFloorDoorState Target, bool bImmediate)
{
	if (bImmediate || Target == EFloorDoorState::Locked || Target == EFloorDoorState::Disabled)
	{
		if (bImmediate)
		{
			OpenAlpha = Target == EFloorDoorState::Open ? 1.f : 0.f;
		}
		SetState(Target);
		SetActorTickEnabled(!bImmediate && OpenAlpha > 0.f); // ロック時は開いていれば閉じ切る
		UpdateVisual();
		return;
	}

	if (Target == EFloorDoorState::Open && State != EFloorDoorState::Open)
	{
		SetState(EFloorDoorState::Opening);
		SetActorTickEnabled(true);
	}
	else if (Target == EFloorDoorState::Closed && State != EFloorDoorState::Closed)
	{
		SetState(EFloorDoorState::Closing);
		SetActorTickEnabled(true);
	}
}

void AFloorDoor::SetState(EFloorDoorState NewState)
{
	if (State != NewState)
	{
		State = NewState;
		UE_LOG(LogFloorStructure, Log, TEXT("[Door] Door=%s State=%s"), *DoorId.ToString(), *StaticEnum<EFloorDoorState>()->GetNameStringByValue((int64)NewState));
		OnDoorStateChanged.Broadcast(this, NewState);
		K2_OnStateChanged(NewState);
	}
}

void AFloorDoor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const float Step = DeltaSeconds / FMath::Max(OpenDuration, 0.01f);
	if (State == EFloorDoorState::Opening)
	{
		OpenAlpha = FMath::Min(1.f, OpenAlpha + Step);
		if (OpenAlpha >= 1.f)
		{
			SetState(EFloorDoorState::Open);
			SetActorTickEnabled(false);
		}
	}
	else
	{
		// Closing / Locked / Disabled は閉じる方向へ
		OpenAlpha = FMath::Max(0.f, OpenAlpha - Step);
		if (OpenAlpha <= 0.f)
		{
			if (State == EFloorDoorState::Closing)
			{
				SetState(EFloorDoorState::Closed);
			}
			SetActorTickEnabled(false);
		}
	}
	UpdateVisual();
}

void AFloorDoor::UpdateVisual()
{
	if (!PanelMesh)
	{
		return;
	}
	// 開くと床下へ沈む（天井側はシャッターが使う）
	PanelMesh->SetRelativeScale3D(PanelSize / 100.f);
	PanelMesh->SetRelativeLocation(FVector(-PanelInset, 0.f, PanelSize.Z * (0.5f - OpenAlpha)));
	PanelMesh->SetCollisionEnabled(OpenAlpha >= 0.999f ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
	PanelMesh->SetVisibility(OpenAlpha < 0.999f);
}
