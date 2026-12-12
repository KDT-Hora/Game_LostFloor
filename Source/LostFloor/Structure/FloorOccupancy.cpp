// LOST FLOOR - 占有判定

#include "Structure/FloorOccupancy.h"

bool FFloorOccupancy::IsInsideCells(TArrayView<const FIntVector> Cells, const FVector& FootLocation, const FFloorGridSpec& Grid)
{
	const float HalfSlot = Grid.HorizontalSlotSize * 0.5f;
	for (const FIntVector& Cell : Cells)
	{
		const FVector Local = FootLocation - Grid.SlotToWorld(Cell);
		if (FMath::Abs(Local.X) <= HalfSlot && FMath::Abs(Local.Y) <= HalfSlot &&
			Local.Z >= -50.f && Local.Z < Grid.VerticalSlotPitch)
		{
			return true;
		}
	}
	return false;
}

bool FFloorOccupancy::IsInsideBoundaryZone(const FFloorConnectorDesc& Connector, const FVector& FootLocation,
	float SafeDistance, float CapsuleRadius)
{
	const FVector Normal = Connector.Normal.GetSafeNormal2D();
	if (Normal.IsNearlyZero())
	{
		return false;
	}
	const FVector Lateral(-Normal.Y, Normal.X, 0.f);
	const FVector Offset = FootLocation - Connector.Location;

	const float Depth = FMath::Abs(FVector::DotProduct(Offset, Normal));
	const float Side = FMath::Abs(FVector::DotProduct(Offset, Lateral));
	const float Up = Offset.Z;

	return Depth <= SafeDistance + KINDA_SMALL_NUMBER
		&& Side <= Connector.OpeningSize.X * 0.5f + CapsuleRadius
		&& Up >= -50.f && Up <= Connector.OpeningSize.Y + 100.f;
}
