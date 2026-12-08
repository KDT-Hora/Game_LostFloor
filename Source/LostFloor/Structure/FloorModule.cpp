// LOST FLOOR - 構造モジュールActor

#include "Structure/FloorModule.h"
#include "Structure/FloorConnectorComponent.h"

AFloorModule::AFloorModule()
{
	PrimaryActorTick.bCanEverTick = false;

	ModuleRoot = CreateDefaultSubobject<USceneComponent>(TEXT("ModuleRoot"));
	ModuleRoot->SetMobility(EComponentMobility::Movable);
	SetRootComponent(ModuleRoot);
}

TArray<FIntVector> AFloorModule::GetOccupiedCells(const FIntVector& PivotSlot, int32 YawSteps) const
{
	TArray<FIntVector> Cells;
	Cells.Reserve(FootprintCells.Num());
	for (const FIntVector& Local : FootprintCells)
	{
		Cells.Add(PivotSlot + FloorGrid::RotateCell(Local, YawSteps));
	}
	return Cells;
}

TArray<UFloorConnectorComponent*> AFloorModule::GetConnectors() const
{
	TArray<UFloorConnectorComponent*> Connectors;
	GetComponents<UFloorConnectorComponent>(Connectors);
	return Connectors;
}
