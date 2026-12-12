// LOST FLOOR - チェックポイント

#include "Gameplay/FloorCheckpoint.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

AFloorCheckpoint::AFloorCheckpoint()
{
	PrimaryActorTick.bCanEverTick = false;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Root->SetMobility(EComponentMobility::Movable);

	Trigger = CreateDefaultSubobject<UBoxComponent>(TEXT("Trigger"));
	Trigger->SetupAttachment(Root);
	Trigger->SetBoxExtent(FVector(120.f, 120.f, 120.f));
	Trigger->SetRelativeLocation(FVector(0.f, 0.f, 120.f));
	Trigger->SetCollisionEnabled(ECollisionEnabled::NoCollision); // 判定は RespawnComponent が位置で行う

	Marker = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Marker"));
	Marker->SetupAttachment(Root);
	Marker->SetMobility(EComponentMobility::Movable);
	Marker->SetRelativeScale3D(FVector(1.6f, 1.6f, 0.04f));
	Marker->SetRelativeLocation(FVector(0.f, 0.f, 1.f));
	Marker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (Cylinder.Succeeded())
	{
		Marker->SetStaticMesh(Cylinder.Object);
	}
}

bool AFloorCheckpoint::ContainsFoot(const FVector& FootLocation) const
{
	const FVector Local = Trigger->GetComponentTransform().InverseTransformPosition(FootLocation + FVector(0.f, 0.f, 1.f));
	const FVector Extent = Trigger->GetUnscaledBoxExtent();
	return FMath::Abs(Local.X) <= Extent.X && FMath::Abs(Local.Y) <= Extent.Y && FMath::Abs(Local.Z) <= Extent.Z;
}

FTransform AFloorCheckpoint::GetRespawnTransform() const
{
	return FTransform(FRotator(0.f, GetActorRotation().Yaw, 0.f), GetActorLocation());
}
