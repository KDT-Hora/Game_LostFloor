// LOST FLOOR - 配置・移動軌道の検証

#include "Structure/FloorPlacementValidator.h"

TArray<FIntVector> FFloorModulePlacementDesc::GetCells(const FIntVector& Slot, int32 YawSteps) const
{
	TArray<FIntVector> Cells;
	Cells.Reserve(FootprintCells.Num());
	for (const FIntVector& Local : FootprintCells)
	{
		Cells.Add(Slot + FloorGrid::RotateCell(Local, YawSteps));
	}
	return Cells;
}

void FFloorPlacementCheck::Reject(EFloorRejectReason Reason, FName ModuleId)
{
	Reasons.AddUnique(Reason);
	if (!ModuleId.IsNone())
	{
		OffendingModules.AddUnique(ModuleId);
	}
}

bool FFloorPlacementValidator::ExpandPath(const TArray<FIntVector>& PathSlots, TArray<FIntVector>& OutSlots)
{
	OutSlots.Reset();
	if (PathSlots.Num() == 0)
	{
		return true;
	}
	OutSlots.Add(PathSlots[0]);
	for (int32 I = 1; I < PathSlots.Num(); ++I)
	{
		const FIntVector Delta = PathSlots[I] - PathSlots[I - 1];
		const int32 ChangedAxes = (Delta.X != 0) + (Delta.Y != 0) + (Delta.Z != 0);
		if (ChangedAxes > 1)
		{
			return false; // 斜め区間（決定書 §5）
		}
		const int32 Steps = FMath::Abs(Delta.X) + FMath::Abs(Delta.Y) + FMath::Abs(Delta.Z);
		const FIntVector Step(FMath::Sign(Delta.X), FMath::Sign(Delta.Y), FMath::Sign(Delta.Z));
		for (int32 S = 1; S <= Steps; ++S)
		{
			OutSlots.Add(PathSlots[I - 1] + Step * S);
		}
	}
	return true;
}

bool FFloorPlacementValidator::CanAnchor(const FFloorModulePlacementDesc& Module, int32 CurrentAnchorCount, int32 MaxAnchorCount)
{
	// 固定ポイントを持つ移動モジュールのみ。大型は通常固定不可 (LF-ANC-002 / LF-ANC-005)
	if (!Module.bIsMovable || !Module.bHasAnchorPoint || Module.bIsLarge)
	{
		return false;
	}
	return Module.bAnchored || CurrentAnchorCount < MaxAnchorCount; // LF-ANC-004 / LF-TST-007
}

FFloorPlacementCheck FFloorPlacementValidator::Validate(TArrayView<const FFloorModulePlacementDesc> Modules, TArrayView<const FFloorModulePlacement> Placements)
{
	FFloorPlacementCheck Out;

	TMap<FName, int32> ModuleIndex;
	for (int32 I = 0; I < Modules.Num(); ++I)
	{
		ModuleIndex.Add(Modules[I].ModuleId, I);
	}

	// 1. Layout の妥当性（技術設計書 §4-1）
	TMap<FName, const FFloorModulePlacement*> PlacementById;
	TArray<FName> PlacementOrder;
	for (const FFloorModulePlacement& Placement : Placements)
	{
		const int32* Index = ModuleIndex.Find(Placement.ModuleId);
		if (!Index || !Modules[*Index].bIsMovable || PlacementById.Contains(Placement.ModuleId))
		{
			Out.Reject(EFloorRejectReason::InvalidData, Placement.ModuleId); // 未登録・固定モジュール・重複記載
			continue;
		}
		PlacementById.Add(Placement.ModuleId, &Placement);
		PlacementOrder.Add(Placement.ModuleId);

		const FFloorModulePlacementDesc& Module = Modules[*Index];
		if (Module.bAnchored)
		{
			continue; // 目標は参考値（LF-LAY-013）。許可外でもエラーにしない（LF-TST-008）
		}
		const bool bSlotAllowed = Module.AllowedSlots.Num() == 0 || Module.AllowedSlots.Contains(Placement.TargetSlot);
		const bool bYawAllowed = Module.AllowedYawSteps.Contains(Placement.TargetYawSteps);
		if (!bSlotAllowed || !bYawAllowed)
		{
			Out.Reject(EFloorRejectReason::InvalidData, Placement.ModuleId); // LF-MOD-004/005 / LF-TST-002
		}
	}

	// 全モジュールの移動計画（固定上書き後）
	TArray<FFloorResolvedMove> Resolved;
	Resolved.SetNum(Modules.Num());
	// 固定のせいで Layout の目標へ動かないモジュール（K-05: 重なり・掃引の原因が固定なら AnchorConflict も返す）
	TArray<bool> HeldByAnchor;
	HeldByAnchor.Init(false, Modules.Num());
	for (int32 I = 0; I < Modules.Num(); ++I)
	{
		const FFloorModulePlacementDesc& Module = Modules[I];
		FFloorResolvedMove& Move = Resolved[I];
		Move.ModuleId = Module.ModuleId;
		Move.StartSlot = Move.TargetSlot = Module.CurrentSlot;
		Move.StartYawSteps = Move.TargetYawSteps = Module.CurrentYawSteps;

		const FFloorModulePlacement* const* Placement = PlacementById.Find(Module.ModuleId);
		if (Module.bIsMovable && !Placement)
		{
			Out.Reject(EFloorRejectReason::InvalidData, Module.ModuleId); // 移動モジュールの記載漏れ（決定書 §5）
		}
		if (Placement && Module.bAnchored)
		{
			HeldByAnchor[I] = (*Placement)->TargetSlot != Module.CurrentSlot || (*Placement)->TargetYawSteps != Module.CurrentYawSteps;
		}
		if (Placement && !Module.bAnchored)
		{
			Move.TargetSlot = (*Placement)->TargetSlot;
			Move.TargetYawSteps = (*Placement)->TargetYawSteps;
			Move.MovePhase = (*Placement)->MovePhase;
			Move.MoveDurationOverride = (*Placement)->MoveDurationOverride;
			Move.bMoves = Move.TargetSlot != Move.StartSlot || Move.TargetYawSteps != Move.StartYawSteps;
		}

		if (Move.bMoves)
		{
			TArray<FIntVector> Waypoints;
			Waypoints.Add(Move.StartSlot);
			Waypoints.Append((*Placement)->WaypointSlots);
			Waypoints.Add(Move.TargetSlot);
			if (!ExpandPath(Waypoints, Move.PathSlots))
			{
				Out.Reject(EFloorRejectReason::InvalidData, Module.ModuleId); // 斜め軌道
				Move.PathSlots = { Move.StartSlot, Move.TargetSlot };
			}
			// 回転は開始・目標の両方の向きで占有するとみなす（セル単位の保守的な近似）
			for (const FIntVector& PathSlot : Move.PathSlots)
			{
				Move.SweptCells.Append(Module.GetCells(PathSlot, Move.StartYawSteps));
				Move.SweptCells.Append(Module.GetCells(PathSlot, Move.TargetYawSteps));
			}
		}
		else
		{
			Move.PathSlots = { Move.StartSlot };
		}
		Out.FinalPlacements.Add(Module.ModuleId, TPair<FIntVector, int32>(Move.TargetSlot, Move.TargetYawSteps));
	}

	// 3. 最終配置のセル重複 (LF-LAY-010 / LF-MOV-007)
	TMap<FIntVector, FName> FinalCells;
	for (int32 I = 0; I < Modules.Num(); ++I)
	{
		for (const FIntVector& Cell : Modules[I].GetCells(Resolved[I].TargetSlot, Resolved[I].TargetYawSteps))
		{
			if (const FName* Other = FinalCells.Find(Cell))
			{
				Out.Reject(EFloorRejectReason::FinalPlacementOverlap, *Other);
				Out.Reject(EFloorRejectReason::FinalPlacementOverlap, Modules[I].ModuleId);
				if (HeldByAnchor[I] || HeldByAnchor[ModuleIndex[*Other]])
				{
					Out.Reject(EFloorRejectReason::AnchorConflict, *Other);
					Out.Reject(EFloorRejectReason::AnchorConflict, Modules[I].ModuleId);
				}
			}
			else
			{
				FinalCells.Add(Cell, Modules[I].ModuleId);
			}
		}
	}

	// 4. 掃引セル (LF-MOV-004 / LF-MOV-005 / LF-TST-026)
	// フェーズ p の移動中、先行フェーズのモジュールは到着位置、後続フェーズのモジュールは開始位置にいる。
	for (int32 I = 0; I < Modules.Num(); ++I)
	{
		const FFloorResolvedMove& Move = Resolved[I];
		if (!Move.bMoves)
		{
			continue;
		}
		for (int32 J = 0; J < Modules.Num(); ++J)
		{
			if (I == J)
			{
				continue;
			}
			const FFloorResolvedMove& Other = Resolved[J];
			bool bHit = false;
			if (Other.bMoves && Other.MovePhase == Move.MovePhase)
			{
				if (J < I)
				{
					continue; // 同フェーズの組は1回だけ調べる
				}
				for (const FIntVector& Cell : Move.SweptCells)
				{
					if (Other.SweptCells.Contains(Cell))
					{
						bHit = true;
						break;
					}
				}
			}
			else
			{
				const bool bOtherAtTarget = Other.bMoves && Other.MovePhase < Move.MovePhase;
				const TArray<FIntVector> OtherCells = Modules[J].GetCells(
					bOtherAtTarget ? Other.TargetSlot : Other.StartSlot,
					bOtherAtTarget ? Other.TargetYawSteps : Other.StartYawSteps);
				for (const FIntVector& Cell : OtherCells)
				{
					if (Move.SweptCells.Contains(Cell))
					{
						bHit = true;
						break;
					}
				}
			}
			if (bHit)
			{
				Out.Reject(EFloorRejectReason::SweptVolumeCollision, Move.ModuleId);
				Out.Reject(EFloorRejectReason::SweptVolumeCollision, Other.ModuleId);
				if (HeldByAnchor[J])
				{
					Out.Reject(EFloorRejectReason::AnchorConflict, Move.ModuleId);
					Out.Reject(EFloorRejectReason::AnchorConflict, Other.ModuleId);
				}
			}
		}
	}

	// 実行順: MovePhase 昇順、同フェーズは Layout 記載順（LF-MOV-006: 毎回同じ順序）
	for (const FName& Id : PlacementOrder)
	{
		const FFloorResolvedMove& Move = Resolved[ModuleIndex[Id]];
		if (Move.bMoves)
		{
			Out.Moves.Add(Move);
		}
	}
	Out.Moves.StableSort([](const FFloorResolvedMove& L, const FFloorResolvedMove& R) { return L.MovePhase < R.MovePhase; });
	return Out;
}
