// LOST FLOOR - 電力ノードコンポーネント

#include "Power/FloorPowerNodeComponent.h"
#include "Power/FloorPowerGraph.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorConnectorComponent.h"

UFloorPowerNodeComponent::UFloorPowerNodeComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UFloorPowerNodeComponent::OnRegister()
{
	Super::OnRegister();
	if (!bStateInitialized)
	{
		bIsOn = bInitiallyOn;
		bStateInitialized = true;
	}
}

AFloorModule* UFloorPowerNodeComponent::GetOwningModule() const
{
	return AFloorModule::FindOwningModule(GetOwner());
}

FFloorPowerNodeDesc UFloorPowerNodeComponent::MakeDesc() const
{
	FFloorPowerNodeDesc Desc;
	const AFloorModule* Module = GetOwningModule();
	Desc.ModuleId = Module ? Module->ModuleId : NAME_None;
	Desc.NodeId = NodeId;
	Desc.Type = NodeType;
	Desc.bOn = bIsOn;
	Desc.InternalLinks = InternalLinks;
	Desc.ConnectorType = PowerConnectorType;
	Desc.Location = GetComponentLocation();
	Desc.Normal = GetForwardVector();

	if (NodeType == EFloorPowerNodeType::Connector && Module && !BoundConnectorId.IsNone())
	{
		for (const UFloorConnectorComponent* Connector : Module->GetConnectors())
		{
			if (Connector->ConnectorId == BoundConnectorId)
			{
				Desc.Location = Connector->GetComponentLocation();
				Desc.Normal = Connector->GetWorldNormal();
				break;
			}
		}
	}
	return Desc;
}

void UFloorPowerNodeComponent::SetPoweredInternal(bool bNewPowered)
{
	if (bPowered == bNewPowered)
	{
		return;
	}
	bPowered = bNewPowered;
	OnPowerChanged.Broadcast(this, bPowered);
}
