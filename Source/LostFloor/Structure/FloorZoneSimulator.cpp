// LOST FLOOR - 区画の接続・電力・扉・通行の一括計算と到達性分類

#include "Structure/FloorZoneSimulator.h"

bool FFloorZoneSimResult::IsConnectorConnected(FName ModuleId, FName ConnectorId) const
{
	for (int32 I = 0; I < Connectors.Num(); ++I)
	{
		if (Connectors[I].ModuleId == ModuleId && Connectors[I].ConnectorId == ConnectorId)
		{
			return Physical.GetConnectedPartner(I) != INDEX_NONE;
		}
	}
	return false;
}

void FFloorZoneSimulator::Simulate(const FFloorZoneSimInput& Input, FFloorZoneSimResult& Out)
{
	// 1. 物理接続（通行可否を無視）
	Out.Connectors = Input.Connectors;
	Out.Doors = Input.Doors;
	for (FFloorConnectorDesc& Desc : Out.Connectors)
	{
		Desc.bPassable = true;
	}
	Out.Physical.Build(Out.Connectors, Input.PositionTolerance, Input.HeightTolerance);

	// 2. 電力（Traversal を参照しない, LF-PWR-001）
	Out.Power.Build(Input.PowerNodes, Input.PositionTolerance, Input.HeightTolerance);

	// 3. 扉（給電・接続で開閉条件を更新）
	Out.DoorStates.Reset();
	Out.ConnectorPassable.Init(true, Out.Connectors.Num());
	for (const FFloorDoorDesc& Door : Input.Doors)
	{
		const bool bConnected = Out.IsConnectorConnected(Door.ModuleId, Door.ConnectorId);
		const bool bPowered = !Door.PowerConsumerNodeId.IsNone() && Out.Power.IsPowered(Door.PowerConsumerNodeId);
		const EFloorDoorState State = FFloorDoorRules::ResolveStableState(Door, bPowered, bConnected);
		Out.DoorStates.Add(Door.DoorId, State);

		if (!FFloorDoorRules::IsPassable(Door.Type, State))
		{
			for (int32 I = 0; I < Out.Connectors.Num(); ++I)
			{
				if (Out.Connectors[I].ModuleId == Door.ModuleId && Out.Connectors[I].ConnectorId == Door.ConnectorId)
				{
					Out.ConnectorPassable[I] = false;
				}
			}
		}
	}

	// 4. 通行。安定状態では接続口の安全シャッターは「物理接続 ⇔ 開」なので、物理接続の判定に含まれる（決定書 §7）
	TArray<FFloorConnectorDesc> TraversalConnectors = Out.Connectors;
	for (int32 I = 0; I < TraversalConnectors.Num(); ++I)
	{
		TraversalConnectors[I].bPassable = Input.Connectors[I].bPassable && Out.ConnectorPassable[I];
	}
	Out.Traversal.Build(TraversalConnectors, Input.PositionTolerance, Input.HeightTolerance);
}

FFloorReachability FFloorZoneSimulator::Classify(const FFloorZoneSimResult& Sim, FName PlayerModule,
	TArrayView<const FName> RequiredDestinations, TArrayView<const FName> ExpectedBlockedDestinations,
	const TSet<FName>& AllowedIsolatedModules, TArrayView<const FName> AllModules)
{
	FFloorReachability Out;
	if (PlayerModule.IsNone())
	{
		return Out;
	}

	Out.ReachableModules = Sim.Traversal.GetReachableModules(PlayerModule);
	Out.ReachableModules.Add(PlayerModule);
	TSet<FName> PhysicallyReachable = Sim.Physical.GetReachableModules(PlayerModule);
	PhysicallyReachable.Add(PlayerModule);

	for (const FName& Destination : RequiredDestinations)
	{
		if (Out.ReachableModules.Contains(Destination))
		{
			continue;
		}
		if (PhysicallyReachable.Contains(Destination) && ExpectedBlockedDestinations.Contains(Destination))
		{
			Out.LockedDestinations.Add(Destination);
		}
		else
		{
			Out.UnreachableDestinations.Add(Destination);
		}
	}

	for (const FName& Module : AllModules)
	{
		if (!PhysicallyReachable.Contains(Module) && !AllowedIsolatedModules.Contains(Module))
		{
			Out.UnexpectedIsolatedModules.Add(Module);
		}
	}

	if (Out.UnreachableDestinations.Num() > 0)
	{
		Out.Result = EFloorPreviewResult::DestinationUnreachable;
	}
	else if (Out.LockedDestinations.Num() > 0)
	{
		Out.Result = EFloorPreviewResult::ConnectedButLocked;
	}
	return Out;
}

FFloorConnectorStatus FFloorZoneSimResult::DescribeConnector(int32 Index) const
{
	FFloorConnectorStatus Status;
	if (!Connectors.IsValidIndex(Index))
	{
		return Status;
	}
	const FFloorConnectorDesc& Self = Connectors[Index];
	Status.ModuleId = Self.ModuleId;
	Status.ConnectorId = Self.ConnectorId;
	Status.Location = Self.Location;
	const int32 Partner = Physical.GetConnectedPartner(Index);
	if (Partner == INDEX_NONE)
	{
		Status.State = Self.bZoneGate ? EFloorLinkState::ZoneGate : EFloorLinkState::Disconnected;
		return Status;
	}
	const FFloorConnectorDesc& Other = Connectors[Partner];
	Status.PartnerModule = Other.ModuleId;
	Status.PartnerConnector = Other.ConnectorId;

	// どちらかの側の扉が閉じていれば、その理由（電力 / 権限 / 閉）
	for (const FFloorDoorDesc& Door : Doors)
	{
		const bool bOnSelf = Door.ModuleId == Self.ModuleId && Door.ConnectorId == Self.ConnectorId;
		const bool bOnOther = Door.ModuleId == Other.ModuleId && Door.ConnectorId == Other.ConnectorId;
		const EFloorDoorState* State = DoorStates.Find(Door.DoorId);
		if ((!bOnSelf && !bOnOther) || !State || FFloorDoorRules::IsPassable(Door.Type, *State))
		{
			continue;
		}
		Status.DoorId = Door.DoorId;
		if (*State == EFloorDoorState::Locked)
		{
			Status.State = EFloorLinkState::AccessLocked;
		}
		else if (Door.Type == EFloorDoorType::Powered && !Power.IsPowered(Door.PowerConsumerNodeId))
		{
			Status.State = EFloorLinkState::NoPower;
		}
		else
		{
			Status.State = EFloorLinkState::DoorClosed;
		}
		return Status;
	}

	const bool bForward = Traversal.CanTraverseDirect(Self.ModuleId, Other.ModuleId);
	const bool bBackward = Traversal.CanTraverseDirect(Other.ModuleId, Self.ModuleId);
	Status.bOutbound = bForward;
	Status.State = (bForward && bBackward) ? EFloorLinkState::Open : ((bForward || bBackward) ? EFloorLinkState::OneWay : EFloorLinkState::DoorClosed);
	return Status;
}

TArray<FFloorConnectorStatus> FFloorZoneSimResult::DescribeConnectors() const
{
	TArray<FFloorConnectorStatus> Out;
	Out.Reserve(Connectors.Num());
	for (int32 I = 0; I < Connectors.Num(); ++I)
	{
		Out.Add(DescribeConnector(I));
	}
	return Out;
}
