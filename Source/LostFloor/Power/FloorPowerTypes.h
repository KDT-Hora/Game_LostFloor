// LOST FLOOR - 電力システム共通型
// 参照仕様: 22_電力・扉（LF-PWR-001〜009）、技術設計書 §5.2

#pragma once

#include "CoreMinimal.h"
#include "FloorPowerTypes.generated.h"

DECLARE_LOG_CATEGORY_EXTERN(LogFloorPower, Log, All);

/** 電力ノード種別 (LF-PWR-001)。電力容量・消費量は扱わない (LF-PWR-006) */
UENUM(BlueprintType)
enum class EFloorPowerNodeType : uint8
{
	/** 電源。ON のときだけ給電を始める (LF-PWR-002) */
	Source,
	/** 回路スイッチ。OFF のとき電力を通さない (LF-PWR-005) */
	Switch,
	/** 電力コネクタ。互換コネクタと物理的に接している間だけ隣のモジュールへ伝える (LF-PWR-003) */
	Connector,
	/** 消費設備（電動扉・端末など）。給電状態を参照される (LF-PWR-007) */
	Consumer
};
