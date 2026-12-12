// LOST FLOOR - 占有判定（プレイヤー・境界安全領域）
// 参照仕様: LF-MOV-001〜003, LF-TST-009 / LF-TST-021、決定書 §6 / §7（オーバーラップではなく幾何計算で判定）
// ワールドに依存しない素のC++関数群。

#pragma once

#include "CoreMinimal.h"
#include "Structure/FloorTraversalGraph.h"

/** スロット座標 ↔ ワールド座標の換算（決定書 §6） */
struct LOSTFLOOR_API FFloorGridSpec
{
	FVector Origin = FVector::ZeroVector;
	float HorizontalSlotSize = 400.f;
	float VerticalSlotPitch = 450.f;

	FVector SlotToWorld(const FIntVector& Slot) const
	{
		return Origin + FVector(Slot.X * HorizontalSlotSize, Slot.Y * HorizontalSlotSize, Slot.Z * VerticalSlotPitch);
	}
};

struct LOSTFLOOR_API FFloorOccupancy
{
	/**
	 * 足元位置がセル群のどれかの内側か（モジュール内の占有, LF-MOV-002）。
	 * セルは床面中心から水平 ±スロット/2、高さ 0〜垂直ピッチ。
	 */
	static bool IsInsideCells(TArrayView<const FIntVector> Cells, const FVector& FootLocation, const FFloorGridSpec& Grid);

	/**
	 * 足元位置が接続口の境界安全領域の内側か (LF-MOV-001)。
	 * 領域 = 接続面から法線方向に両側 SafeDistance、横方向に 開口幅/2 + CapsuleRadius、高さ −50〜開口高さ+100。
	 * 両端を含む（境界ちょうどは占有中）。
	 */
	static bool IsInsideBoundaryZone(const FFloorConnectorDesc& Connector, const FVector& FootLocation,
		float SafeDistance = 120.f, float CapsuleRadius = 42.f);
};
