// LOST FLOOR - AREA01 MAINTENANCE のブロックアウトを組み立てる（P3-08, 08 AREA01 詳細設計 §1〜8）
// コマンドレット FloorBuildTestMaps が Lvl_A01_Maintenance として保存し、自動テスト LostFloor.Area01.* が同じデータを
// テストワールドに組み立てて確かめる（同じ関数を使うので、マップとテストの内容がずれない）。

#pragma once

#include "CoreMinimal.h"

class UWorld;

namespace FloorArea01
{
	/** ゾーン ID（08 §1） */
	LOSTFLOOREDITORTOOLS_API extern const FName ZoneEntry;
	LOSTFLOOREDITORTOOLS_API extern const FName ZoneP01;
	LOSTFLOOREDITORTOOLS_API extern const FName ZoneP02;
	LOSTFLOOREDITORTOOLS_API extern const FName ZoneP03;
	LOSTFLOOREDITORTOOLS_API extern const FName ZoneP04;
	LOSTFLOOREDITORTOOLS_API extern const FName ZoneGate;

	/** 全ゾーン（並びは進む順） */
	LOSTFLOOREDITORTOOLS_API TArray<FName> GetZones();

	/** 格子座標 → ワールド座標（床面中心） */
	LOSTFLOOREDITORTOOLS_API FVector SlotToWorld(const FIntVector& Slot);

	/**
	 * World に AREA01 の全区画を置く。bSaveLayoutAssets なら Layout を /Game/Data/Layouts/AREA01/ に保存し、
	 * そうでなければ一時オブジェクトで作る（自動テスト用）。Manager は各区画のモジュール・扉の後に置く（BeginPlay で登録するため）
	 */
	LOSTFLOOREDITORTOOLS_API void Build(UWorld* World, bool bSaveLayoutAssets);
}
