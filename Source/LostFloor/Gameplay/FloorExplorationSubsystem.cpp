// LOST FLOOR - 探索状態

#include "Gameplay/FloorExplorationSubsystem.h"

FFloorModuleDiscovery UFloorExplorationSubsystem::GetDiscovery(FName ModuleId) const
{
	const FFloorModuleDiscovery* Found = Discoveries.Find(ModuleId);
	return Found ? *Found : FFloorModuleDiscovery();
}

bool UFloorExplorationSubsystem::MarkEntered(FName ModuleId)
{
	if (ModuleId.IsNone())
	{
		return false;
	}
	FFloorModuleDiscovery& Entry = Discoveries.FindOrAdd(ModuleId);
	if (Entry.bEntered)
	{
		return false;
	}
	Entry.bEntered = true;
	OnDiscoveryChanged.Broadcast(ModuleId, Entry);
	return true;
}

bool UFloorExplorationSubsystem::MarkScanned(FName ModuleId)
{
	if (ModuleId.IsNone())
	{
		return false;
	}
	FFloorModuleDiscovery& Entry = Discoveries.FindOrAdd(ModuleId);
	if (Entry.bScanned)
	{
		return false;
	}
	Entry.bScanned = true;
	OnDiscoveryChanged.Broadcast(ModuleId, Entry);
	return true;
}

void UFloorExplorationSubsystem::ResetAll()
{
	Discoveries.Reset();
}
