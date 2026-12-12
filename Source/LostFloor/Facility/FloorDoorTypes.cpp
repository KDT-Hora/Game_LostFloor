// LOST FLOOR - 扉の状態規則

#include "Facility/FloorDoorTypes.h"

namespace
{
	/** 開閉中の扉は動作を完了させた状態とみなす */
	EFloorDoorState Settle(EFloorDoorState State)
	{
		switch (State)
		{
		case EFloorDoorState::Opening: return EFloorDoorState::Open;
		case EFloorDoorState::Closing: return EFloorDoorState::Closed;
		default:                       return State;
		}
	}
}

EFloorDoorState FFloorDoorRules::ResolveStableState(const FFloorDoorDesc& Door, bool bPowered, bool bConnected)
{
	if (Door.State == EFloorDoorState::Disabled)
	{
		return EFloorDoorState::Disabled;
	}

	switch (Door.Type)
	{
	case EFloorDoorType::Powered:
		if (!bPowered)
		{
			switch (Door.FailState)
			{
			case EFloorDoorFailState::Close: return EFloorDoorState::Closed;
			case EFloorDoorFailState::Open:  return EFloorDoorState::Open;
			default:                         return Settle(Door.State); // Q-11
			}
		}
		if (!Door.bAccessGranted)
		{
			return EFloorDoorState::Locked;
		}
		return bConnected ? EFloorDoorState::Open : EFloorDoorState::Closed;

	case EFloorDoorType::AccessLocked:
		if (!Door.bAccessGranted)
		{
			return EFloorDoorState::Locked;
		}
		return Door.State == EFloorDoorState::Locked ? EFloorDoorState::Closed : Settle(Door.State);

	case EFloorDoorType::SafetyShutter:
		return bConnected ? EFloorDoorState::Open : EFloorDoorState::Closed;

	default:
		return Settle(Door.State);
	}
}

bool FFloorDoorRules::IsPassable(EFloorDoorType Type, EFloorDoorState State)
{
	switch (Type)
	{
	case EFloorDoorType::Manual:
	case EFloorDoorType::AccessLocked:
		return State != EFloorDoorState::Locked && State != EFloorDoorState::Disabled;
	default:
		return State == EFloorDoorState::Open;
	}
}
