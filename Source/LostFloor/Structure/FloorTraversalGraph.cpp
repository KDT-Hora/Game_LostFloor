// LOST FLOOR - 物理接続・通行グラフ

#include "Structure/FloorTraversalGraph.h"

namespace
{
	bool AllowsOutgoing(EFloorTraversalDirection Direction)
	{
		return Direction != EFloorTraversalDirection::IncomingOnly;
	}

	bool AllowsIncoming(EFloorTraversalDirection Direction)
	{
		return Direction != EFloorTraversalDirection::OutgoingOnly;
	}
}

bool FFloorTraversalGraph::AreConnectorsCompatible(const FFloorConnectorDesc& A, const FFloorConnectorDesc& B,
	float PositionTolerance, float HeightTolerance)
{
	if (A.ModuleId == B.ModuleId)
	{
		return false;
	}

	// 種別・寸法 (LF-CON-004)
	if (A.ConnectorType != B.ConnectorType || !A.OpeningSize.Equals(B.OpeningSize, 1.f))
	{
		return false;
	}

	// 高さ一致 (LF-CON-003)
	if (FMath::Abs(A.Location.Z - B.Location.Z) > HeightTolerance)
	{
		return false;
	}

	// 水平位置一致 (LF-CON-001)
	if (FVector::Dist2D(A.Location, B.Location) > PositionTolerance)
	{
		return false;
	}

	// 法線が向き合う (LF-CON-002)
	return FVector::DotProduct(A.Normal, B.Normal) <= FacingDotThreshold;
}

void FFloorTraversalGraph::Build(TArrayView<const FFloorConnectorDesc> InConnectors, float PositionTolerance, float HeightTolerance)
{
	Connectors = TArray<FFloorConnectorDesc>(InConnectors.GetData(), InConnectors.Num());
	Connections.Reset();
	Adjacency.Reset();
	Partner.Init(INDEX_NONE, Connectors.Num());

	for (const FFloorConnectorDesc& Desc : Connectors)
	{
		Adjacency.FindOrAdd(Desc.ModuleId);
	}

	for (int32 I = 0; I < Connectors.Num(); ++I)
	{
		for (int32 J = I + 1; J < Connectors.Num(); ++J)
		{
			if (!AreConnectorsCompatible(Connectors[I], Connectors[J], PositionTolerance, HeightTolerance))
			{
				continue;
			}
			if (Partner[I] != INDEX_NONE || Partner[J] != INDEX_NONE)
			{
				UE_LOG(LogFloorStructure, Warning,
					TEXT("[Traversal] Connector matches multiple partners, ignored: %s.%s <-> %s.%s"),
					*Connectors[I].ModuleId.ToString(), *Connectors[I].ConnectorId.ToString(),
					*Connectors[J].ModuleId.ToString(), *Connectors[J].ConnectorId.ToString());
				continue;
			}

			const FFloorConnectorDesc& A = Connectors[I];
			const FFloorConnectorDesc& B = Connectors[J];
			Partner[I] = J;
			Partner[J] = I;

			FFloorConnection& Connection = Connections.AddDefaulted_GetRef();
			Connection.ConnectorA = I;
			Connection.ConnectorB = J;
			Connection.ModuleA = A.ModuleId;
			Connection.ModuleB = B.ModuleId;

			// 通行は物理接続とは独立 (LF-CON-005)。両側が通行可で、方向属性が許す向きのみ (LF-DR-006)
			const bool bBothPassable = A.bPassable && B.bPassable;
			Connection.bTraversableAToB = bBothPassable && AllowsOutgoing(A.Direction) && AllowsIncoming(B.Direction);
			Connection.bTraversableBToA = bBothPassable && AllowsOutgoing(B.Direction) && AllowsIncoming(A.Direction);

			if (Connection.bTraversableAToB)
			{
				Adjacency.FindOrAdd(A.ModuleId).Add(B.ModuleId);
			}
			if (Connection.bTraversableBToA)
			{
				Adjacency.FindOrAdd(B.ModuleId).Add(A.ModuleId);
			}
		}
	}
}

bool FFloorTraversalGraph::IsPhysicallyConnected(FName ModuleA, FName ModuleB) const
{
	for (const FFloorConnection& Connection : Connections)
	{
		if ((Connection.ModuleA == ModuleA && Connection.ModuleB == ModuleB) ||
			(Connection.ModuleA == ModuleB && Connection.ModuleB == ModuleA))
		{
			return true;
		}
	}
	return false;
}

bool FFloorTraversalGraph::CanTraverseDirect(FName From, FName To) const
{
	const TSet<FName>* Neighbors = Adjacency.Find(From);
	return Neighbors && Neighbors->Contains(To);
}

TSet<FName> FFloorTraversalGraph::GetReachableModules(FName Start) const
{
	TSet<FName> Visited;
	if (!Adjacency.Contains(Start))
	{
		return Visited;
	}

	TArray<FName> Queue;
	Queue.Add(Start);
	Visited.Add(Start);
	for (int32 Head = 0; Head < Queue.Num(); ++Head)
	{
		if (const TSet<FName>* Neighbors = Adjacency.Find(Queue[Head]))
		{
			for (const FName& Next : *Neighbors)
			{
				if (!Visited.Contains(Next))
				{
					Visited.Add(Next);
					Queue.Add(Next);
				}
			}
		}
	}
	return Visited;
}

bool FFloorTraversalGraph::IsReachable(FName Start, FName Goal) const
{
	return GetReachableModules(Start).Contains(Goal);
}

int32 FFloorTraversalGraph::GetConnectedPartner(int32 ConnectorIndex) const
{
	return Partner.IsValidIndex(ConnectorIndex) ? Partner[ConnectorIndex] : INDEX_NONE;
}
