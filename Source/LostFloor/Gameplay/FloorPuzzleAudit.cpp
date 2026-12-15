// LOST FLOOR - 区画の解法検証の入力をワールドから組み立てる（P3-02, LF-TST-018）

#include "Gameplay/FloorPuzzleAudit.h"
#include "Gameplay/FloorTerminals.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorLayoutData.h"
#include "Debug/FloorDebug.h"
#include "EngineUtils.h"

namespace
{
	/** 端末が置かれたモジュール（Attach の親をたどる） */
	const AFloorModule* FindOwningModule(const AActor* Actor)
	{
		for (const AActor* Parent = Actor ? Actor->GetAttachParentActor() : nullptr; Parent; Parent = Parent->GetAttachParentActor())
		{
			if (const AFloorModule* Module = Cast<AFloorModule>(Parent))
			{
				return Module;
			}
		}
		return nullptr;
	}
}

FFloorPuzzleModel FloorPuzzleAudit::BuildModel(const AFloorStructureManager* Manager, FName StartModule, FName GoalModule)
{
	FFloorPuzzleModel Model;
	if (!Manager || !Manager->GetWorld())
	{
		return Model;
	}
	Manager->FillPuzzleModel(Model);
	Model.StartModule = StartModule;
	Model.GoalModule = GoalModule;

	for (TActorIterator<AFloorInteractable> It(Manager->GetWorld()); It; ++It)
	{
		if (It->GetManager() != Manager)
		{
			continue;
		}
		const AFloorModule* Module = FindOwningModule(*It);
		if (!Module || Module->ZoneId != Manager->ZoneId)
		{
			UE_LOG(LogFloorStructure, Warning, TEXT("[PuzzleAudit] Zone=%s Terminal=%s is not attached to a module of the zone"),
				*Manager->ZoneId.ToString(), *It->GetName());
			continue;
		}
		if (const AFloorStructureTerminal* Structure = Cast<AFloorStructureTerminal>(*It))
		{
			FFloorPuzzleStructureControl& Control = Model.StructureControls.AddDefaulted_GetRef();
			Control.ModuleId = Module->ModuleId;
			Control.bAllowReset = Structure->bAllowPuzzleReset;
			const TArray<TObjectPtr<UFloorLayoutData>>& Layouts = Structure->Layouts.Num() > 0 ? Structure->Layouts : Manager->AvailableLayouts;
			for (const UFloorLayoutData* Layout : Layouts)
			{
				if (Layout)
				{
					Control.LayoutIds.Add(Layout->LayoutId);
					if (!Model.Layouts.ContainsByPredicate([&](const FFloorPuzzleLayout& L) { return L.LayoutId == Layout->LayoutId; }))
					{
						FFloorPuzzleLayout& Entry = Model.Layouts.AddDefaulted_GetRef();
						Entry.LayoutId = Layout->LayoutId;
						Entry.Placements = Layout->Placements;
					}
				}
			}
		}
		else if (const AFloorPowerTerminal* Power = Cast<AFloorPowerTerminal>(*It))
		{
			FFloorPuzzlePowerControl& Control = Model.PowerControls.AddDefaulted_GetRef();
			Control.ModuleId = Module->ModuleId;
			Control.NodeId = Power->NodeId;
			Control.bOneWay = Power->bOneWay;
		}
	}
	return Model;
}

FFloorPuzzleSolveResult FloorPuzzleAudit::Audit(const AFloorStructureManager* Manager, FName StartModule, FName GoalModule)
{
	const FFloorPuzzleSolveResult Result = FFloorPuzzleSolver::Solve(BuildModel(Manager, StartModule, GoalModule));
	const FString Zone = Manager ? Manager->ZoneId.ToString() : FString();
	UE_LOG(LogFloorStructure, Display, TEXT("[PuzzleAudit] Zone=%s %s"), *Zone, *Result.Summary());
	for (const FString& DeadEnd : Result.DeadEnds)
	{
		UE_LOG(LogFloorStructure, Warning, TEXT("[PuzzleAudit] Zone=%s DeadEnd: %s"), *Zone, *DeadEnd);
	}
	if (Result.DeadEndPathExample.Num() > 0)
	{
		UE_LOG(LogFloorStructure, Warning, TEXT("[PuzzleAudit] Zone=%s DeadEndPath: %s"), *Zone, *FString::Join(Result.DeadEndPathExample, TEXT(" > ")));
	}
	return Result;
}
