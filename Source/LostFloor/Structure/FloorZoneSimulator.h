// LOST FLOOR - 区画の接続・電力・扉・通行の一括計算と到達性分類
// 参照仕様: LF-LAY-006/015, LF-CON-008/012, GR-02、技術設計書 §4-9 / §5.3、決定書 §2.3
// ワールドに依存しない素のC++クラス。プレビュー（変更後配置の予測）と確定後の再計算の両方で使う。

#pragma once

#include "CoreMinimal.h"
#include "Structure/FloorTypes.h"
#include "Structure/FloorTraversalGraph.h"
#include "Power/FloorPowerGraph.h"
#include "Facility/FloorDoorTypes.h"

/** 計算の入力（全てワールド座標。プレビューでは変更後の配置に変換済みのもの） */
struct LOSTFLOOR_API FFloorZoneSimInput
{
	TArray<FFloorConnectorDesc> Connectors;
	TArray<FFloorPowerNodeDesc> PowerNodes;
	TArray<FFloorDoorDesc> Doors;
	float PositionTolerance = 10.f;
	float HeightTolerance = 10.f;
};

/** 接続口の状態（LF-SCN-004 / LF-UI-004/005） */
struct LOSTFLOOR_API FFloorConnectorStatus
{
	FName ModuleId;
	FName ConnectorId;
	/** 物理接続の相手（未接続なら None） */
	FName PartnerModule;
	FName PartnerConnector;
	EFloorLinkState State = EFloorLinkState::Disconnected;
	/** 通れない原因の扉（あれば） */
	FName DoorId;
	FVector Location = FVector::ZeroVector;
	/** 自分 → 相手の向きに通れる（片方向の向き） */
	bool bOutbound = false;

	bool IsPhysical() const { return State != EFloorLinkState::Disconnected; }
	bool IsTraversable() const { return State == EFloorLinkState::Open || State == EFloorLinkState::OneWay; }
};

/** 計算結果 */
struct LOSTFLOOR_API FFloorZoneSimResult
{
	/** 物理接続のみ（扉・シャッターを無視して通れるとみなしたグラフ。方向属性は残す） */
	FFloorTraversalGraph Physical;
	/** 実際の通行グラフ */
	FFloorTraversalGraph Traversal;
	FFloorPowerGraph Power;
	/** 扉ID → 落ち着いた状態 */
	TMap<FName, EFloorDoorState> DoorStates;
	/** 接続口インデックス（Input.Connectors 内）→ 通行可否 */
	TArray<bool> ConnectorPassable;

	/** (ModuleId, ConnectorId) の接続口が物理接続しているか */
	bool IsConnectorConnected(FName ModuleId, FName ConnectorId) const;

	/** 入力の接続口配列（Physical と同じ順序） */
	TArray<FFloorConnectorDesc> Connectors;

	/** 入力の扉（状態の理由を出すため） */
	TArray<FFloorDoorDesc> Doors;

	/** 全接続口の状態（Connectors と同じ順序） */
	TArray<FFloorConnectorStatus> DescribeConnectors() const;

	/** 1 つの接続口の状態 */
	FFloorConnectorStatus DescribeConnector(int32 ConnectorIndex) const;
};

/** 到達性の分類結果 (LF-LAY-015) */
struct LOSTFLOOR_API FFloorReachability
{
	EFloorPreviewResult Result = EFloorPreviewResult::Executable;
	/** 物理的にも繋がらない必須目的地 */
	TArray<FName> UnreachableDestinations;
	/** 物理的に繋がるが意図的ロックで通れない必須目的地 */
	TArray<FName> LockedDestinations;
	/** 孤立許可に無いのに物理的に到達できないモジュール（警告, LF-CON-012） */
	TArray<FName> UnexpectedIsolatedModules;
	TSet<FName> ReachableModules;
};

class LOSTFLOOR_API FFloorZoneSimulator
{
public:
	/** 接続 → 電力 → 扉 → 通行 の順で計算する（技術設計書 §5.3） */
	static void Simulate(const FFloorZoneSimInput& Input, FFloorZoneSimResult& Out);

	/**
	 * プレイヤーのいるモジュールから必須目的地への到達性を分類する（技術設計書 §4-9）。
	 * 全て通行可 → Executable / 通れない目的地が全て「物理的に繋がる ∧ ExpectedBlocked」→ ConnectedButLocked / それ以外 → DestinationUnreachable。
	 * PlayerModule が None（モジュール外）なら分類せず Executable。
	 */
	static FFloorReachability Classify(const FFloorZoneSimResult& Sim, FName PlayerModule,
		TArrayView<const FName> RequiredDestinations, TArrayView<const FName> ExpectedBlockedDestinations,
		const TSet<FName>& AllowedIsolatedModules, TArrayView<const FName> AllModules);
};
