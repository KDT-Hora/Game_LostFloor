// LOST FLOOR - 物理接続・通行グラフ
// 参照仕様: LF-CON-001〜009 / LF-DR-006 / GR-02、技術設計書 §5.1
// ワールドに依存しない素のC++クラス。自動テストから直接使う（決定書 §4）。

#pragma once

#include "CoreMinimal.h"
#include "Structure/FloorTypes.h"

/** グラフ構築用の接続口情報（ワールド座標） */
struct LOSTFLOOR_API FFloorConnectorDesc
{
	FName ModuleId;
	FName ConnectorId;
	FVector Location = FVector::ZeroVector;
	/** 外向き法線（正規化済み） */
	FVector Normal = FVector::ForwardVector;
	FName ConnectorType = TEXT("Std");
	FVector2D OpeningSize = FVector2D(240.f, 300.f);
	EFloorTraversalDirection Direction = EFloorTraversalDirection::Bidirectional;
	/** この接続口を今通れるか（安全シャッター開 ∧ 扉が無い/開）。呼び出し側が算出する */
	bool bPassable = true;
	/** 区画間ゲート（05 Q-30）。相手は別区画なので区画内では未接続のまま、出入口として扱う */
	bool bZoneGate = false;
};

/** 2つの接続口の物理接続 */
struct FFloorConnection
{
	/** Build に渡した配列内の接続口インデックス */
	int32 ConnectorA = INDEX_NONE;
	int32 ConnectorB = INDEX_NONE;
	FName ModuleA;
	FName ModuleB;
	/** A→B / B→A に通行可能か（物理接続とは独立, LF-CON-005） */
	bool bTraversableAToB = false;
	bool bTraversableBToA = false;
};

class LOSTFLOOR_API FFloorTraversalGraph
{
public:
	/** 法線が「向き合っている」とみなす内積の上限（決定書 §8 の仮値） */
	static constexpr float FacingDotThreshold = -0.99f;

	/**
	 * 2つの接続口が物理接続の候補か (LF-CON-001〜004)。
	 * 別モジュール ∧ 種別・寸法一致 ∧ 高さ差 ≤ HeightTolerance ∧ 水平距離 ≤ PositionTolerance ∧ 法線が向き合う。
	 */
	static bool AreConnectorsCompatible(const FFloorConnectorDesc& A, const FFloorConnectorDesc& B,
		float PositionTolerance = 10.f, float HeightTolerance = 10.f);

	/**
	 * 接続を全ペア総当たりで再構築する (LF-CON-009 / LF-CON-010)。
	 * 1つの接続口が複数と一致した場合は最初の1つだけを採用し、警告ログを出す（データ不正）。
	 */
	void Build(TArrayView<const FFloorConnectorDesc> InConnectors, float PositionTolerance = 10.f, float HeightTolerance = 10.f);

	const TArray<FFloorConnection>& GetConnections() const { return Connections; }

	/** 2モジュール間に物理接続があるか（通行可否は問わない） */
	bool IsPhysicallyConnected(FName ModuleA, FName ModuleB) const;

	/** From から To へ直接（1エッジで）通行できるか */
	bool CanTraverseDirect(FName From, FName To) const;

	/** Start から通行可能なエッジだけで到達できるモジュール（Start を含む） */
	TSet<FName> GetReachableModules(FName Start) const;

	bool IsReachable(FName Start, FName Goal) const;

	/** 指定接続口の接続相手のインデックス。未接続なら INDEX_NONE */
	int32 GetConnectedPartner(int32 ConnectorIndex) const;

private:
	TArray<FFloorConnectorDesc> Connectors;
	TArray<FFloorConnection> Connections;
	/** 接続口インデックス → 相手インデックス */
	TArray<int32> Partner;
	/** モジュール → 通行可能な隣接モジュール（有向） */
	TMap<FName, TSet<FName>> Adjacency;
};
