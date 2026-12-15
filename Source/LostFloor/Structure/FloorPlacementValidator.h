// LOST FLOOR - 配置・移動軌道の検証
// 参照仕様: LF-LAY-007 / 010 / 013 / 014, LF-MOV-004〜007, LF-ANC-004〜006、決定書 §5、技術設計書 §4 の 1・3・4
// ワールドに依存しない素のC++クラス。自動テストから直接使う（決定書 §4）。

#pragma once

#include "CoreMinimal.h"
#include "Structure/FloorTypes.h"

/** 検証用のモジュール情報（現在配置を含む） */
struct LOSTFLOOR_API FFloorModulePlacementDesc
{
	FName ModuleId;
	bool bIsMovable = false;
	bool bHasAnchorPoint = false;
	bool bIsLarge = false;
	/** ピボット基準の相対セル（Yaw 0 時） */
	TArray<FIntVector> FootprintCells = { FIntVector::ZeroValue };
	/** 空なら制限なし */
	TArray<FIntVector> AllowedSlots;
	TArray<int32> AllowedYawSteps = { 0 };

	FIntVector CurrentSlot = FIntVector::ZeroValue;
	int32 CurrentYawSteps = 0;
	/** 構造固定中か (LF-LAY-013) */
	bool bAnchored = false;

	TArray<FIntVector> GetCells(const FIntVector& Slot, int32 YawSteps) const;
};

/** 固定上書き後に決まった、1モジュールの移動計画 */
struct LOSTFLOOR_API FFloorResolvedMove
{
	FName ModuleId;
	FIntVector StartSlot = FIntVector::ZeroValue;
	int32 StartYawSteps = 0;
	FIntVector TargetSlot = FIntVector::ZeroValue;
	int32 TargetYawSteps = 0;
	int32 MovePhase = 0;
	/** 開始・Waypoint・終点の順のスロット列（開始と終点を含む） */
	TArray<FIntVector> PathSlots;
	float MoveDurationOverride = 0.f;
	/** 位置か向きが変わるか。false なら静止扱い */
	bool bMoves = false;
	/** 軌道上で通過する全セル（フットプリント込み, 決定書 §5） */
	TSet<FIntVector> SweptCells;
};

/** 検証結果と、実行に使う移動計画 */
struct LOSTFLOOR_API FFloorPlacementCheck
{
	TArray<EFloorRejectReason> Reasons;
	TArray<FName> OffendingModules;
	/** 移動するモジュールだけを MovePhase 昇順（同フェーズは Layout 記載順）で並べたもの */
	TArray<FFloorResolvedMove> Moves;
	/** 区画の全モジュールの最終配置（固定上書き後）。ModuleId → (Slot, Yaw) */
	TMap<FName, TPair<FIntVector, int32>> FinalPlacements;

	bool IsValid() const { return Reasons.Num() == 0; }
	void Reject(EFloorRejectReason Reason, FName ModuleId);
};

class LOSTFLOOR_API FFloorPlacementValidator
{
public:
	/**
	 * Layout の配置を検証する（技術設計書 §4 の 1 / 3 / 4）。
	 * - InvalidData: 未登録・固定モジュール・重複記載、移動モジュールの記載漏れ、許可外スロット/Yaw、斜め軌道
	 * - FinalPlacementOverlap: 固定上書き後の最終配置でセルが重なる (LF-MOV-007)
	 * - AnchorConflict: 上の重なり・掃引の相手が「固定のせいで目標へ動かない」モジュール（理由の出し分け, K-05 / 05 Q-34）
	 * - SweptVolumeCollision: 同フェーズの掃引セル同士、または静止モジュール・他フェーズの待機/到着位置との交差 (LF-MOV-004/005)
	 * 固定中モジュールは目標を無視して現在配置に残す（目標が許可外でもエラーにしない, LF-LAY-013 / LF-TST-008）。
	 */
	static FFloorPlacementCheck Validate(TArrayView<const FFloorModulePlacementDesc> Modules, TArrayView<const FFloorModulePlacement> Placements);

	/** 軌道上のセル（開始〜終点, 両端含む）。各区間が軸平行でなければ false (決定書 §5) */
	static bool ExpandPath(const TArray<FIntVector>& PathSlots, TArray<FIntVector>& OutSlots);

	/** 新たに固定できるか (LF-ANC-004〜006 / LF-TST-007)。既に固定中なら true */
	static bool CanAnchor(const FFloorModulePlacementDesc& Module, int32 CurrentAnchorCount, int32 MaxAnchorCount);
};
