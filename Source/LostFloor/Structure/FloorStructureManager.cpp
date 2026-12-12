// LOST FLOOR - 構造管理マネージャ

#include "Structure/FloorStructureManager.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorLayoutData.h"
#include "Structure/FloorPlacementValidator.h"
#include "EngineUtils.h"

DEFINE_LOG_CATEGORY(LogFloorStructure);

AFloorStructureManager::AFloorStructureManager()
{
	PrimaryActorTick.bCanEverTick = false;
}

void AFloorStructureManager::BeginPlay()
{
	Super::BeginPlay();
	RegisterModules();
	ValidateModules();
}

void AFloorStructureManager::RegisterModules()
{
	Modules.Reset();
	for (TActorIterator<AFloorModule> It(GetWorld()); It; ++It)
	{
		AFloorModule* Module = *It;
		if (Module->ZoneId != ZoneId || Module->ModuleId.IsNone())
		{
			continue; // 他区画 / ID未設定（ValidateModules で報告）
		}
		if (!Modules.Contains(Module->ModuleId))
		{
			Modules.Add(Module->ModuleId, Module);
		}
	}
	UE_LOG(LogFloorStructure, Log, TEXT("Zone=%s RegisteredModules=%d"), *ZoneId.ToString(), Modules.Num());
}

int32 AFloorStructureManager::ValidateModules() const
{
	int32 ErrorCount = 0;
	TMap<FName, const AFloorModule*> Seen;

	// ID重複は区画をまたいで全モジュールで検査する（LF-MOD-001）
	for (TActorIterator<AFloorModule> It(GetWorld()); It; ++It)
	{
		const AFloorModule* Module = *It;
		if (Module->ModuleId.IsNone())
		{
			UE_LOG(LogFloorStructure, Error, TEXT("[Validate] Module has no ModuleId: %s"), *Module->GetName());
			++ErrorCount;
			continue;
		}
		if (const AFloorModule* const* Existing = Seen.Find(Module->ModuleId))
		{
			UE_LOG(LogFloorStructure, Error, TEXT("[Validate] Duplicate ModuleId '%s': %s / %s"),
				*Module->ModuleId.ToString(), *(*Existing)->GetName(), *Module->GetName());
			++ErrorCount;
			continue;
		}
		Seen.Add(Module->ModuleId, Module);
	}
	return ErrorCount;
}

AFloorModule* AFloorStructureManager::FindModule(FName ModuleId) const
{
	const TObjectPtr<AFloorModule>* Found = Modules.Find(ModuleId);
	return Found ? Found->Get() : nullptr;
}

FVector AFloorStructureManager::SlotToWorld(const FIntVector& Slot) const
{
	return GridOrigin + FVector(Slot.X * HorizontalSlotSize, Slot.Y * HorizontalSlotSize, Slot.Z * VerticalSlotPitch);
}

FIntVector AFloorStructureManager::WorldToSlot(const FVector& WorldLocation) const
{
	const FVector Local = WorldLocation - GridOrigin;
	return FIntVector(
		FMath::RoundToInt(Local.X / HorizontalSlotSize),
		FMath::RoundToInt(Local.Y / HorizontalSlotSize),
		FMath::RoundToInt(Local.Z / VerticalSlotPitch));
}

void AFloorStructureManager::GetCurrentPlacement(const AFloorModule* Module, FIntVector& OutSlot, int32& OutYawSteps) const
{
	check(Module);
	OutSlot = WorldToSlot(Module->GetActorLocation());
	OutYawSteps = ((FMath::RoundToInt(Module->GetActorRotation().Yaw / 90.f) % 4) + 4) % 4;
}

TArray<FFloorModulePlacementDesc> AFloorStructureManager::MakePlacementDescs() const
{
	TArray<FFloorModulePlacementDesc> Descs;
	Descs.Reserve(Modules.Num());
	for (const TPair<FName, TObjectPtr<AFloorModule>>& Pair : Modules)
	{
		const AFloorModule* Module = Pair.Value;
		FFloorModulePlacementDesc& Desc = Descs.AddDefaulted_GetRef();
		Desc.ModuleId = Pair.Key;
		Desc.bIsMovable = Module->bIsMovable;
		Desc.bHasAnchorPoint = Module->bHasAnchorPoint;
		Desc.bIsLarge = Module->bIsLarge;
		Desc.FootprintCells = Module->FootprintCells;
		Desc.AllowedSlots = Module->AllowedSlots;
		Desc.AllowedYawSteps = Module->AllowedYawSteps;
		GetCurrentPlacement(Module, Desc.CurrentSlot, Desc.CurrentYawSteps);
		Desc.bAnchored = IsAnchored(Pair.Key);
	}
	return Descs;
}

FFloorValidationResult AFloorStructureManager::PreviewLayout(const UFloorLayoutData* Layout) const
{
	FFloorValidationResult Out;

	if (bStructureChanging)
	{
		Out.Reasons.Add(EFloorRejectReason::AlreadyMoving);
		return Out;
	}
	if (!Layout || (!Layout->ZoneId.IsNone() && Layout->ZoneId != ZoneId))
	{
		Out.Reasons.Add(EFloorRejectReason::InvalidData);
		return Out;
	}

	// 1・3・4: Layout 妥当性 / 最終配置 / 掃引セル（FFloorPlacementValidator, LF-LAY-007）
	const FFloorPlacementCheck Check = FFloorPlacementValidator::Validate(MakePlacementDescs(), Layout->Placements);
	Out.Reasons = Check.Reasons;
	Out.OffendingModules = Check.OffendingModules;

	// TODO(Phase1 T06-T07): 占有確認 / 接続・電力シミュレーションによる到達性分類
	Out.Result = Out.Reasons.Num() == 0 ? EFloorPreviewResult::Executable : EFloorPreviewResult::NotExecutable;
	return Out;
}

FFloorValidationResult AFloorStructureManager::RequestApplyLayout(const UFloorLayoutData* Layout)
{
	FFloorValidationResult Result = PreviewLayout(Layout);
	if (!Result.IsExecutable())
	{
		UE_LOG(LogFloorStructure, Warning, TEXT("Layout '%s' rejected (%d reasons)."),
			Layout ? *Layout->LayoutId.ToString() : TEXT("None"), Result.Reasons.Num());
		return Result;
	}

	bStructureChanging = true;

	// TODO(Phase1): MovePhase順の補間移動・Actor追従・失敗時ロールバック (LF-MOD-009/010, LF-LAY-008)
	for (const FFloorModulePlacement& Placement : Layout->Placements)
	{
		if (IsAnchored(Placement.ModuleId))
		{
			continue;
		}
		if (AFloorModule* Module = FindModule(Placement.ModuleId))
		{
			const FRotator Rotation(0.f, Placement.TargetYawSteps * 90.f, 0.f);
			Module->SetActorLocationAndRotation(SlotToWorld(Placement.TargetSlot), Rotation);
		}
	}

	bStructureChanging = false;
	UE_LOG(LogFloorStructure, Log, TEXT("Layout '%s' applied."), *Layout->LayoutId.ToString());
	OnLayoutApplied.Broadcast(Layout);
	return Result;
}

bool AFloorStructureManager::AnchorModule(FName ModuleId)
{
	const AFloorModule* Module = FindModule(ModuleId);
	if (!Module)
	{
		return false;
	}
	FFloorModulePlacementDesc Desc;
	Desc.ModuleId = ModuleId;
	Desc.bIsMovable = Module->bIsMovable;
	Desc.bHasAnchorPoint = Module->bHasAnchorPoint;
	Desc.bIsLarge = Module->bIsLarge;
	Desc.bAnchored = IsAnchored(ModuleId);
	if (!FFloorPlacementValidator::CanAnchor(Desc, AnchoredModules.Num(), MaxAnchorCount))
	{
		return false; // LF-TST-007
	}
	AnchoredModules.Add(ModuleId);
	return true;
}

bool AFloorStructureManager::ReleaseAnchor(FName ModuleId)
{
	return AnchoredModules.Remove(ModuleId) > 0;
}
