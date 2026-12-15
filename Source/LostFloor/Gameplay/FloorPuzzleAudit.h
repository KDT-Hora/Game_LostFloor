// LOST FLOOR - 区画の解法検証の入力をワールドから組み立てる（P3-02）
// 参照仕様: LF-TST-018。端末（構造制御端末・電源端末）の置き場所と選べる Layout を集め、FFloorPuzzleSolver に渡す。

#pragma once

#include "CoreMinimal.h"
#include "Structure/FloorPuzzleSolver.h"

class AFloorStructureManager;

namespace FloorPuzzleAudit
{
	/**
	 * Manager の区画の現在の状態を開始状態として入力を作る。
	 * 端末は同じ ZoneId で、モジュールに Attach されているものを使う（どのモジュールにも属さない端末は無視して警告ログ）。
	 */
	LOSTFLOOR_API FFloorPuzzleModel BuildModel(const AFloorStructureManager* Manager, FName StartModule, FName GoalModule);

	/** BuildModel → Solve。結果を LogFloorStructure に出す */
	LOSTFLOOR_API FFloorPuzzleSolveResult Audit(const AFloorStructureManager* Manager, FName StartModule, FName GoalModule);
}
