// LOST FLOOR - 端末などインタラクト対象の基底

#include "Gameplay/FloorInteractable.h"
#include "Structure/FloorStructureManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"
#include "EngineUtils.h"

AFloorInteractable::AFloorInteractable()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Root);

	// 床に立つ操作盤（幅60・奥行30・高さ120）。Forward 側が操作面
	PanelMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PanelMesh"));
	PanelMesh->SetupAttachment(Root);
	PanelMesh->SetMobility(EComponentMobility::Movable);
	PanelMesh->SetRelativeLocation(FVector(0.f, 0.f, 60.f));
	PanelMesh->SetRelativeScale3D(FVector(0.3f, 0.6f, 1.2f));
	PanelMesh->SetCollisionProfileName(TEXT("BlockAll"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded())
	{
		PanelMesh->SetStaticMesh(Cube.Object);
	}
}

AFloorStructureManager* AFloorInteractable::GetManager() const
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

bool AFloorInteractable::CanInteract(const APawn* Pawn) const
{
	const AFloorStructureManager* Manager = GetManager();
	return Pawn && (!Manager || !Manager->IsStructureChanging());
}
