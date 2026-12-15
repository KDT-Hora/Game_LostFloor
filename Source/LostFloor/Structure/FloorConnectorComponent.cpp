// LOST FLOOR - 接続口コンポーネント

#include "Structure/FloorConnectorComponent.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorTraversalGraph.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

namespace
{
	/** シャッター板の厚み cm。接続面から自モジュール側へ半分ずらして、相手側のシャッターと重ならないようにする */
	constexpr float ShutterThickness = 10.f;
}

UFloorConnectorComponent::UFloorConnectorComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UFloorConnectorComponent::BeginPlay()
{
	Super::BeginPlay();

	if (bSpawnShutterMesh && !ShutterMesh)
	{
		if (UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
		{
			const FName MeshName = MakeUniqueObjectName(GetOwner(), UStaticMeshComponent::StaticClass(),
				*FString::Printf(TEXT("Shutter_%s"), *ConnectorId.ToString()));
			ShutterMesh = NewObject<UStaticMeshComponent>(GetOwner(), MeshName, RF_Transient);
			ShutterMesh->SetStaticMesh(Cube);
			ShutterMesh->SetMobility(EComponentMobility::Movable);
			ShutterMesh->SetupAttachment(this);
			ShutterMesh->SetCollisionProfileName(TEXT("BlockAll"));
			ShutterMesh->RegisterComponent();
		}
	}
	UpdateShutterVisual();
}

FFloorConnectorDesc UFloorConnectorComponent::MakeDesc(bool bPassable) const
{
	FFloorConnectorDesc Desc;
	const AFloorModule* Module = Cast<AFloorModule>(GetOwner());
	Desc.ModuleId = Module ? Module->ModuleId : FName(GetOwner() ? GetOwner()->GetFName() : NAME_None);
	Desc.ConnectorId = ConnectorId;
	Desc.Location = GetComponentLocation();
	Desc.Normal = GetWorldNormal();
	Desc.ConnectorType = ConnectorType;
	Desc.OpeningSize = OpeningSize;
	Desc.Direction = TraversalDirection;
	Desc.bPassable = bPassable;
	Desc.bZoneGate = bZoneGate;
	return Desc;
}

bool UFloorConnectorComponent::IsPhysicallyCompatibleWith(const UFloorConnectorComponent* Other, float PositionTolerance, float HeightTolerance) const
{
	if (!Other || Other == this || Other->GetOwner() == GetOwner())
	{
		return false;
	}
	// 判定ロジックはグラフと共通 (LF-CON-001〜004)
	return FFloorTraversalGraph::AreConnectorsCompatible(MakeDesc(), Other->MakeDesc(), PositionTolerance, HeightTolerance);
}

void UFloorConnectorComponent::SetShutterOpen(bool bOpen, bool bImmediate)
{
	if (bImmediate)
	{
		ShutterAlpha = bOpen ? 1.f : 0.f;
		SetShutterState(bOpen ? EFloorShutterState::Open : EFloorShutterState::Closed);
		SetComponentTickEnabled(false);
		UpdateShutterVisual();
		return;
	}

	const EFloorShutterState Target = bOpen ? EFloorShutterState::Open : EFloorShutterState::Closed;
	if (ShutterState == Target)
	{
		return;
	}
	SetShutterState(bOpen ? EFloorShutterState::Opening : EFloorShutterState::Closing);
	SetComponentTickEnabled(true);
}

void UFloorConnectorComponent::SetShutterState(EFloorShutterState NewState)
{
	if (ShutterState != NewState)
	{
		ShutterState = NewState;
		OnShutterChanged.Broadcast(this, NewState);
	}
}

void UFloorConnectorComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const float Step = DeltaTime / FMath::Max(ShutterDuration, 0.01f);
	if (ShutterState == EFloorShutterState::Opening)
	{
		ShutterAlpha = FMath::Min(1.f, ShutterAlpha + Step);
		if (ShutterAlpha >= 1.f)
		{
			SetShutterState(EFloorShutterState::Open);
			SetComponentTickEnabled(false);
		}
	}
	else if (ShutterState == EFloorShutterState::Closing)
	{
		ShutterAlpha = FMath::Max(0.f, ShutterAlpha - Step);
		if (ShutterAlpha <= 0.f)
		{
			SetShutterState(EFloorShutterState::Closed);
			SetComponentTickEnabled(false);
		}
	}
	else
	{
		SetComponentTickEnabled(false);
	}
	UpdateShutterVisual();
}

void UFloorConnectorComponent::UpdateShutterVisual()
{
	if (!ShutterMesh)
	{
		return;
	}
	// Cube は 100cm 角・中心原点。開くと上（天井側）へ引き込む
	const FVector Size(ShutterThickness, OpeningSize.X, OpeningSize.Y);
	ShutterMesh->SetRelativeScale3D(Size / 100.f);
	ShutterMesh->SetRelativeLocation(FVector(-ShutterThickness * 0.5f, 0.f, OpeningSize.Y * (0.5f + ShutterAlpha)));
	const bool bBlocking = ShutterState != EFloorShutterState::Open;
	ShutterMesh->SetCollisionEnabled(bBlocking ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	ShutterMesh->SetVisibility(ShutterAlpha < 0.999f);
}
