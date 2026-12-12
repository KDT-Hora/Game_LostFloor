// LOST FLOOR - 構造マップに出す区画の状態（現在 / 変更後プレビュー）
// 参照仕様: LF-UI-004〜007（物理接続・通行状態・現在/変更後比較・固定表示）、LF-LAY-015
// ワールドに依存しない素のC++構造体。Manager が作り、マップ UI とテストが読む。

#pragma once

#include "CoreMinimal.h"
#include "Structure/FloorZoneSimulator.h"
#include "Structure/FloorOccupancy.h"

/** マップ上のモジュール */
struct LOSTFLOOR_API FFloorMapModule
{
	FName ModuleId;
	FIntVector Slot = FIntVector::ZeroValue;
	int32 YawSteps = 0;
	/** 占有セル（格子座標） */
	TArray<FIntVector> Cells;
	bool bMovable = false;
	/** 構造固定中（LF-UI-007） */
	bool bAnchored = false;
	/** プレビューで動く（LF-UI-006 の移動対象） */
	bool bMoves = false;
};

/** マップ上の物理接続（1 組につき 1 つ） */
struct LOSTFLOOR_API FFloorMapLink
{
	FName ModuleA;
	FName ConnectorA;
	FName ModuleB;
	FName ConnectorB;
	EFloorLinkState State = EFloorLinkState::Open;
	/** A → B に通れる（片方向の向き） */
	bool bForwardAToB = true;
	/** 接続口の位置（ワールド） */
	FVector Location = FVector::ZeroVector;

	bool Connects(FName X, FName Y) const { return (ModuleA == X && ModuleB == Y) || (ModuleA == Y && ModuleB == X); }
};

/** 区画全体のマップ状態 */
struct LOSTFLOOR_API FFloorMapState
{
	/** セル → ワールドの変換 */
	FFloorGridSpec Grid;
	TArray<FFloorMapModule> Modules;
	TArray<FFloorMapLink> Links;
	/** 未接続の接続口（行き止まりの表示用） */
	TArray<FFloorConnectorStatus> OpenEnds;

	const FFloorMapModule* FindModule(FName ModuleId) const
	{
		return Modules.FindByPredicate([ModuleId](const FFloorMapModule& M) { return M.ModuleId == ModuleId; });
	}

	const FFloorMapLink* FindLink(FName A, FName B) const
	{
		return Links.FindByPredicate([A, B](const FFloorMapLink& L) { return L.Connects(A, B); });
	}

	/** 計算結果から接続の一覧を作る（Modules は呼び出し側が入れる） */
	void BuildLinks(const FFloorZoneSimResult& Sim)
	{
		Links.Reset();
		OpenEnds.Reset();
		for (const FFloorConnectorStatus& Status : Sim.DescribeConnectors())
		{
			if (!Status.IsPhysical())
			{
				OpenEnds.Add(Status);
				continue;
			}
			// 片側からだけ追加する（A < B）
			const bool bFirst = Status.ModuleId.LexicalLess(Status.PartnerModule)
				|| (Status.ModuleId == Status.PartnerModule && Status.ConnectorId.LexicalLess(Status.PartnerConnector));
			if (!bFirst)
			{
				continue;
			}
			FFloorMapLink& Link = Links.AddDefaulted_GetRef();
			Link.ModuleA = Status.ModuleId;
			Link.ConnectorA = Status.ConnectorId;
			Link.ModuleB = Status.PartnerModule;
			Link.ConnectorB = Status.PartnerConnector;
			Link.State = Status.State;
			Link.bForwardAToB = Status.bOutbound;
			Link.Location = Status.Location;
		}
	}
};
