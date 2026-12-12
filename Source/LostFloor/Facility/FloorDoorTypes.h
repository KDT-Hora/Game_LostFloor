// LOST FLOOR - 扉の共通型と状態規則
// 参照仕様: LF-DR-001〜005, LF-PWR-009、決定書 §7（Q-11 / Q-19）

#pragma once

#include "CoreMinimal.h"
#include "FloorDoorTypes.generated.h"

/** 扉種別 (LF-DR-001)。一方通行は種別ではなく接続口の Traversal 属性 (LF-DR-006) */
UENUM(BlueprintType)
enum class EFloorDoorType : uint8
{
	Manual,
	Powered,
	AccessLocked,
	SafetyShutter
};

/** 扉状態 (LF-DR-002) */
UENUM(BlueprintType)
enum class EFloorDoorState : uint8
{
	Closed,
	Opening,
	Open,
	Closing,
	Locked,
	Disabled
};

/** 給電停止時の動作 (LF-PWR-009)。既定は Hold = 現在状態を保持（Q-11） */
UENUM(BlueprintType)
enum class EFloorDoorFailState : uint8
{
	Hold,
	Close,
	Open
};

/** グラフ計算用の扉情報 */
struct LOSTFLOOR_API FFloorDoorDesc
{
	FName DoorId;
	/** 扉が付いている接続口（所有モジュール + 接続口ID, 決定書 §7） */
	FName ModuleId;
	FName ConnectorId;
	EFloorDoorType Type = EFloorDoorType::Manual;
	/** 現在の状態 */
	EFloorDoorState State = EFloorDoorState::Closed;
	/** Powered のみ: 給電を参照する Consumer ノードID */
	FName PowerConsumerNodeId;
	/** AccessLocked（と認証付き Powered）: プレイヤーが必要権限を持つか (LF-DR-005) */
	bool bAccessGranted = true;
	EFloorDoorFailState FailState = EFloorDoorFailState::Hold;
};

/** 扉の状態規則（ワールド非依存。AFloorDoor と到達性シミュレーションで共通に使う） */
struct LOSTFLOOR_API FFloorDoorRules
{
	/**
	 * 構造・電力が確定した後に扉が落ち着く状態。
	 * - Powered: 給電 ∧ 物理接続 ∧ 認証 → Open。給電 ∧ 未接続 → Closed。未給電 → FailState（Hold は開閉中の動作を完了させる, Q-11）
	 * - AccessLocked: 権限あり → Closed（プレイヤーが開けられる）、なし → Locked (LF-DR-005)
	 * - SafetyShutter: 物理接続 → Open、未接続 → Closed（決定書 §7 / Q-09）
	 * - Manual: 開閉中の動作を完了させ、それ以外は現在状態
	 * Disabled は常に Disabled。
	 */
	static EFloorDoorState ResolveStableState(const FFloorDoorDesc& Door, bool bPowered, bool bConnected);

	/**
	 * その状態の扉をプレイヤーが通れるか（Traversal, LF-DR-004 / Q-19）。
	 * Manual・AccessLocked はプレイヤーが開けられるので Locked/Disabled 以外は通行可。Powered・SafetyShutter は Open のときのみ。
	 */
	static bool IsPassable(EFloorDoorType Type, EFloorDoorState State);
};
