// LOST FLOOR - 電力グラフ
// 参照仕様: LF-PWR-001〜008 / GR-02、技術設計書 §5.2、決定書 §2.1 / §4
// ワールドに依存しない素のC++クラス。Traversal Graph とはデータを共有しない (LF-PWR-001)。

#pragma once

#include "CoreMinimal.h"
#include "Power/FloorPowerTypes.h"

/** グラフ構築用の電力ノード情報 */
struct LOSTFLOOR_API FFloorPowerNodeDesc
{
	/** 所属モジュール。内部配線は同じモジュール内のノード同士だけ有効 */
	FName ModuleId;
	/** 区画内で一意なノードID（例: PS_C, PC_C_E, CONS_DOOR_CD） */
	FName NodeId;
	EFloorPowerNodeType Type = EFloorPowerNodeType::Consumer;
	/** Source / Switch の ON/OFF。他の種別では無視する */
	bool bOn = false;
	/** 同一モジュール内の配線先ノードID（双方向として扱う） */
	TArray<FName> InternalLinks;

	/** Connector のみ: ワールド位置・外向き法線・種別。接続判定は通路接続口と同じ幾何条件 (LF-CON-001〜003) */
	FVector Location = FVector::ZeroVector;
	FVector Normal = FVector::ForwardVector;
	FName ConnectorType = TEXT("Power");
};

class LOSTFLOOR_API FFloorPowerGraph
{
public:
	/** 2つの電力コネクタが物理的に接しているか（別モジュール ∧ 同種別 ∧ 位置・高さ一致 ∧ 法線が向き合う） */
	static bool AreConnectorsLinked(const FFloorPowerNodeDesc& A, const FFloorPowerNodeDesc& B,
		float PositionTolerance = 10.f, float HeightTolerance = 10.f);

	/**
	 * ノードからグラフを作り、給電状態を計算する (LF-PWR-004 / LF-PWR-008)。
	 * 構造移動中は呼ばず、構造確定後・電源/スイッチ操作後に呼ぶこと。
	 */
	void Build(TArrayView<const FFloorPowerNodeDesc> InNodes, float PositionTolerance = 10.f, float HeightTolerance = 10.f);

	/** ノードが給電されているか。OFF の Source・Switch は常に false */
	bool IsPowered(FName NodeId) const { return PoweredNodes.Contains(NodeId); }

	const TSet<FName>& GetPoweredNodes() const { return PoweredNodes; }

	/** 電力コネクタの接続相手。未接続・不明なら NAME_None */
	FName GetConnectorPartner(FName ConnectorNodeId) const;

	bool AreConnectorsCurrentlyLinked(FName ConnectorA, FName ConnectorB) const;

	bool HasNode(FName NodeId) const { return NodeIndex.Contains(NodeId); }

	/** 全エッジ（無向、各1回）。デバッグ描画用 */
	TArray<TPair<FName, FName>> GetLinks() const;

	/** Build に渡したノード（無効なIDを除く） */
	const TArray<FFloorPowerNodeDesc>& GetNodes() const { return Nodes; }

	/** Build 時に見つかった不正データ（ID重複・他モジュールへの内部配線・未定義ノード）の件数 (LF-DEV-005) */
	int32 GetDataErrorCount() const { return DataErrorCount; }

private:
	void Link(int32 A, int32 B);

	TArray<FFloorPowerNodeDesc> Nodes;
	TMap<FName, int32> NodeIndex;
	/** ノードインデックス → 隣接ノード（無向） */
	TArray<TArray<int32>> Adjacency;
	/** コネクタノード → 物理接続した相手コネクタ */
	TMap<FName, FName> ConnectorPartner;
	TSet<FName> PoweredNodes;
	int32 DataErrorCount = 0;
};
