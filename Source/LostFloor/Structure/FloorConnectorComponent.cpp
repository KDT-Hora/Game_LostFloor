// LOST FLOOR - 接続口コンポーネント

#include "Structure/FloorConnectorComponent.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorTraversalGraph.h"

UFloorConnectorComponent::UFloorConnectorComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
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
