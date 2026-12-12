// LOST FLOOR - 開発用デバッグ機能（Shipping では無効, LF-DEV-006/007/013）
// コマンド一覧は技術設計書 §7。

#pragma once

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING

namespace FloorDebug
{
	/** lf.Debug.Connectors: 接続口・法線・接続結果・通行可否 (LF-CON-011) */
	extern LOSTFLOOR_API bool bDrawConnectors;
	/** lf.Debug.Power: Power Graph（給電=黄, 未給電=灰） */
	extern LOSTFLOOR_API bool bDrawPower;
	/** lf.Debug.Occupancy: 占有セル・境界安全領域・掃引セル・Waypoint */
	extern LOSTFLOOR_API bool bDrawOccupancy;

	inline bool AnyDrawEnabled() { return bDrawConnectors || bDrawPower || bDrawOccupancy; }
}

#endif
