// LOST FLOOR - 電力グラフ

#include "Power/FloorPowerGraph.h"
#include "Structure/FloorTraversalGraph.h"

DEFINE_LOG_CATEGORY(LogFloorPower);

namespace
{
	/** 電力を通すノードか。OFF の電源・スイッチは通さない (LF-PWR-004 / LF-PWR-005) */
	bool Conducts(const FFloorPowerNodeDesc& Node)
	{
		switch (Node.Type)
		{
		case EFloorPowerNodeType::Source:
		case EFloorPowerNodeType::Switch:
			return Node.bOn;
		default:
			return true;
		}
	}
}

bool FFloorPowerGraph::AreConnectorsLinked(const FFloorPowerNodeDesc& A, const FFloorPowerNodeDesc& B,
	float PositionTolerance, float HeightTolerance)
{
	if (A.Type != EFloorPowerNodeType::Connector || B.Type != EFloorPowerNodeType::Connector)
	{
		return false;
	}
	if (A.ModuleId == B.ModuleId || A.ConnectorType != B.ConnectorType)
	{
		return false;
	}
	if (FMath::Abs(A.Location.Z - B.Location.Z) > HeightTolerance)
	{
		return false;
	}
	if (FVector::Dist2D(A.Location, B.Location) > PositionTolerance)
	{
		return false;
	}
	return FVector::DotProduct(A.Normal, B.Normal) <= FFloorTraversalGraph::FacingDotThreshold; // 通路接続口と同じ閾値
}

void FFloorPowerGraph::Link(int32 A, int32 B)
{
	Adjacency[A].AddUnique(B);
	Adjacency[B].AddUnique(A);
}

void FFloorPowerGraph::Build(TArrayView<const FFloorPowerNodeDesc> InNodes, float PositionTolerance, float HeightTolerance)
{
	Nodes.Reset();
	NodeIndex.Reset();
	Adjacency.Reset();
	ConnectorPartner.Reset();
	PoweredNodes.Reset();
	DataErrorCount = 0;

	for (const FFloorPowerNodeDesc& Desc : InNodes)
	{
		if (Desc.NodeId.IsNone() || NodeIndex.Contains(Desc.NodeId))
		{
			UE_LOG(LogFloorPower, Error, TEXT("[Power] Invalid or duplicate NodeId '%s' (Module=%s), ignored."),
				*Desc.NodeId.ToString(), *Desc.ModuleId.ToString());
			++DataErrorCount;
			continue;
		}
		NodeIndex.Add(Desc.NodeId, Nodes.Num());
		Nodes.Add(Desc);
	}
	Adjacency.SetNum(Nodes.Num());

	// モジュール内配線（データで定義, 技術設計書 §5.2）
	for (int32 I = 0; I < Nodes.Num(); ++I)
	{
		for (const FName& Target : Nodes[I].InternalLinks)
		{
			const int32* J = NodeIndex.Find(Target);
			if (!J || Nodes[*J].ModuleId != Nodes[I].ModuleId)
			{
				UE_LOG(LogFloorPower, Error, TEXT("[Power] Internal link %s -> %s is undefined or crosses modules, ignored."),
					*Nodes[I].NodeId.ToString(), *Target.ToString());
				++DataErrorCount;
				continue;
			}
			Link(I, *J);
		}
	}

	// 物理接続した電力コネクタ同士（扉の開閉・Traversal は参照しない, LF-PWR-003）
	for (int32 I = 0; I < Nodes.Num(); ++I)
	{
		for (int32 J = I + 1; J < Nodes.Num(); ++J)
		{
			if (!AreConnectorsLinked(Nodes[I], Nodes[J], PositionTolerance, HeightTolerance))
			{
				continue;
			}
			if (ConnectorPartner.Contains(Nodes[I].NodeId) || ConnectorPartner.Contains(Nodes[J].NodeId))
			{
				UE_LOG(LogFloorPower, Warning, TEXT("[Power] Connector matches multiple partners, ignored: %s <-> %s"),
					*Nodes[I].NodeId.ToString(), *Nodes[J].NodeId.ToString());
				continue;
			}
			ConnectorPartner.Add(Nodes[I].NodeId, Nodes[J].NodeId);
			ConnectorPartner.Add(Nodes[J].NodeId, Nodes[I].NodeId);
			Link(I, J);
		}
	}

	// ON の電源から、電力を通すノードだけを辿る (LF-PWR-004)
	TArray<int32> Queue;
	TBitArray<> Visited(false, Nodes.Num());
	for (int32 I = 0; I < Nodes.Num(); ++I)
	{
		if (Nodes[I].Type == EFloorPowerNodeType::Source && Nodes[I].bOn)
		{
			Queue.Add(I);
			Visited[I] = true;
		}
	}
	for (int32 Head = 0; Head < Queue.Num(); ++Head)
	{
		const int32 Current = Queue[Head];
		PoweredNodes.Add(Nodes[Current].NodeId);
		for (const int32 Next : Adjacency[Current])
		{
			if (!Visited[Next] && Conducts(Nodes[Next]))
			{
				Visited[Next] = true;
				Queue.Add(Next);
			}
		}
	}
}

FName FFloorPowerGraph::GetConnectorPartner(FName ConnectorNodeId) const
{
	const FName* Found = ConnectorPartner.Find(ConnectorNodeId);
	return Found ? *Found : NAME_None;
}

bool FFloorPowerGraph::AreConnectorsCurrentlyLinked(FName ConnectorA, FName ConnectorB) const
{
	return !ConnectorA.IsNone() && GetConnectorPartner(ConnectorA) == ConnectorB;
}

TArray<TPair<FName, FName>> FFloorPowerGraph::GetLinks() const
{
	TArray<TPair<FName, FName>> Links;
	for (int32 I = 0; I < Adjacency.Num(); ++I)
	{
		for (const int32 J : Adjacency[I])
		{
			if (I < J)
			{
				Links.Emplace(Nodes[I].NodeId, Nodes[J].NodeId);
			}
		}
	}
	return Links;
}
