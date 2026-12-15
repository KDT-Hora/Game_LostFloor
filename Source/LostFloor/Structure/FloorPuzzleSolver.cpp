// LOST FLOOR - パズル解法の自動検証（P3-02）
// 参照仕様: LF-TST-018, LF-LAY-015, LF-SAV-012。08_AREA01詳細設計 §5.5 / §6.5

#include "Structure/FloorPuzzleSolver.h"
#include "Algo/Reverse.h"

namespace FloorPuzzleSolverPrivate
{
	/** 探索の 1 状態 */
	struct FState
	{
		/** Model.Modules と同じ順 */
		TArray<FIntVector> Slots;
		TArray<int32> Yaws;
		/** Model.StartInput.PowerNodes と同じ順（Source / Switch 以外は使わない） */
		TArray<bool> NodeOn;
		/** Model.StartInput.Doors と同じ順 */
		TArray<EFloorDoorState> Doors;
		/** Model.Modules のインデックス */
		int32 Player = INDEX_NONE;

		/** プレイヤー位置を除いた区画の状態のキー */
		FString StructureKey() const
		{
			FString Key;
			for (int32 I = 0; I < Slots.Num(); ++I)
			{
				Key += FString::Printf(TEXT("%d,%d,%d,%d;"), Slots[I].X, Slots[I].Y, Slots[I].Z, Yaws[I]);
			}
			Key += TEXT("|");
			for (bool bOn : NodeOn)
			{
				Key += bOn ? TEXT("1") : TEXT("0");
			}
			Key += TEXT("|");
			for (EFloorDoorState Door : Doors)
			{
				Key += FString::Printf(TEXT("%d"), (int32)Door);
			}
			return Key;
		}

		FString Key() const { return StructureKey() + FString::Printf(TEXT("@%d"), Player); }
	};

	/** 状態に至った辺（親からの操作） */
	struct FEdgeInfo
	{
		int32 Parent = INDEX_NONE;
		/** 歩行なら false */
		bool bIsStep = false;
		FFloorPuzzleStep Step;
	};

	class FSearch
	{
	public:
		FSearch(const FFloorPuzzleModel& InModel, int32 InMaxStates)
			: Model(InModel), MaxStates(InMaxStates)
		{
			for (int32 I = 0; I < Model.Modules.Num(); ++I)
			{
				ModuleIndex.Add(Model.Modules[I].ModuleId, I);
			}
			for (const FFloorPuzzleLayout& Layout : Model.Layouts)
			{
				LayoutById.Add(Layout.LayoutId, &Layout);
			}
		}

		FFloorPuzzleSolveResult Run();

	private:
		const FFloorPuzzleModel& Model;
		const int32 MaxStates;
		TMap<FName, int32> ModuleIndex;
		TMap<FName, const FFloorPuzzleLayout*> LayoutById;

		TArray<FState> States;
		TMap<FString, int32> StateIndex;
		TArray<int32> Dist;
		TArray<FEdgeInfo> Via;
		TArray<bool> Expanded;
		TArray<TArray<int32>> Reverse;
		/** 層ごとの未処理状態（層 = 歩行を除く手数） */
		TArray<TArray<int32>> Layers;
		/** StructureKey → 計算結果 */
		TMap<FString, TSharedPtr<FFloorZoneSimResult>> SimCache;
		bool bTruncated = false;

		FTransform ModuleTransform(const FIntVector& Slot, int32 Yaw) const
		{
			return FTransform(FRotator(0.f, Yaw * 90.f, 0.f), Model.Grid.SlotToWorld(Slot));
		}

		/** 状態の配置・電源・扉で計算する。OutSettledDoors に落ち着いた扉の状態を返す */
		TSharedPtr<FFloorZoneSimResult> Simulate(const FState& State, TArray<EFloorDoorState>* OutSettledDoors = nullptr);

		/** 新しい状態を作る（電源・配置を変えたあと、扉を落ち着かせる） */
		FState Settle(FState State)
		{
			TArray<EFloorDoorState> Settled;
			Simulate(State, &Settled);
			State.Doors = MoveTemp(Settled);
			return State;
		}

		const FFloorZoneSimResult& SimOf(const FState& State)
		{
			const FString Key = State.StructureKey();
			if (const TSharedPtr<FFloorZoneSimResult>* Found = SimCache.Find(Key))
			{
				return **Found;
			}
			TSharedPtr<FFloorZoneSimResult> Result = Simulate(State);
			SimCache.Add(Key, Result);
			return *Result;
		}

		TSet<FName> ReachableFrom(const FState& State)
		{
			return SimOf(State).Traversal.GetReachableModules(Model.Modules[State.Player].ModuleId);
		}

		/** 状態を登録して距離を更新する */
		void Relax(const FState& State, int32 NewDist, int32 Parent, bool bIsStep, const FFloorPuzzleStep& Step);
		void Expand(int32 Index);

		TArray<FFloorModulePlacementDesc> PlacementDescs(const FState& State) const
		{
			TArray<FFloorModulePlacementDesc> Descs = Model.Modules;
			for (int32 I = 0; I < Descs.Num(); ++I)
			{
				Descs[I].CurrentSlot = State.Slots[I];
				Descs[I].CurrentYawSteps = State.Yaws[I];
				Descs[I].bAnchored = false;
			}
			return Descs;
		}

		FString Describe(const FState& State) const;
		TArray<FString> PathTo(int32 Index) const;
	};

	TSharedPtr<FFloorZoneSimResult> FSearch::Simulate(const FState& State, TArray<EFloorDoorState>* OutSettledDoors)
	{
		const FFloorZoneSimInput& Start = Model.StartInput;
		FFloorZoneSimInput Input = Start;

		// 開始配置 → この状態の配置への変換（AFloorStructureManager::GatherSimInput と同じ考え方）
		auto Convert = [&](FName ModuleId, FVector& Location, FVector& Normal)
		{
			const int32* Index = ModuleIndex.Find(ModuleId);
			if (!Index)
			{
				return;
			}
			const FFloorModulePlacementDesc& Desc = Model.Modules[*Index];
			const FTransform From = ModuleTransform(Desc.CurrentSlot, Desc.CurrentYawSteps);
			const FTransform To = ModuleTransform(State.Slots[*Index], State.Yaws[*Index]);
			Location = To.TransformPosition(From.InverseTransformPosition(Location));
			Normal = To.TransformVectorNoScale(From.InverseTransformVectorNoScale(Normal));
		};
		for (FFloorConnectorDesc& Connector : Input.Connectors)
		{
			Convert(Connector.ModuleId, Connector.Location, Connector.Normal);
			Connector.bPassable = true; // 変更後はシャッターが開く（プレビューと同じ）
		}
		for (int32 I = 0; I < Input.PowerNodes.Num(); ++I)
		{
			FFloorPowerNodeDesc& Node = Input.PowerNodes[I];
			Convert(Node.ModuleId, Node.Location, Node.Normal);
			Node.bOn = State.NodeOn[I];
		}
		for (int32 I = 0; I < Input.Doors.Num(); ++I)
		{
			Input.Doors[I].State = State.Doors[I];
		}

		TSharedPtr<FFloorZoneSimResult> Result = MakeShared<FFloorZoneSimResult>();
		FFloorZoneSimulator::Simulate(Input, *Result);
		if (OutSettledDoors)
		{
			OutSettledDoors->SetNum(Input.Doors.Num());
			for (int32 I = 0; I < Input.Doors.Num(); ++I)
			{
				const EFloorDoorState* Settled = Result->DoorStates.Find(Input.Doors[I].DoorId);
				(*OutSettledDoors)[I] = Settled ? *Settled : Input.Doors[I].State;
			}
		}
		return Result;
	}

	void FSearch::Relax(const FState& State, int32 NewDist, int32 Parent, bool bIsStep, const FFloorPuzzleStep& Step)
	{
		const FString Key = State.Key();
		int32 Index = INDEX_NONE;
		if (const int32* Found = StateIndex.Find(Key))
		{
			Index = *Found;
		}
		else
		{
			if (States.Num() >= MaxStates)
			{
				bTruncated = true;
				return;
			}
			Index = States.Add(State);
			StateIndex.Add(Key, Index);
			Dist.Add(MAX_int32);
			Via.AddDefaulted();
			Expanded.Add(false);
			Reverse.AddDefaulted();
		}
		if (Parent != INDEX_NONE)
		{
			Reverse[Index].AddUnique(Parent);
		}
		if (NewDist < Dist[Index])
		{
			Dist[Index] = NewDist;
			Via[Index].Parent = Parent;
			Via[Index].bIsStep = bIsStep;
			Via[Index].Step = Step;
			if (Layers.Num() <= NewDist)
			{
				Layers.SetNum(NewDist + 1);
			}
			Layers[NewDist].Add(Index);
		}
	}

	void FSearch::Expand(int32 Index)
	{
		Expanded[Index] = true;
		const FState Current = States[Index]; // States は Relax で伸びるのでコピーする
		const int32 D = Dist[Index];
		const TSet<FName> Reachable = ReachableFrom(Current);

		// 歩行（0 手）
		for (const FName& ModuleId : Reachable)
		{
			const int32* M = ModuleIndex.Find(ModuleId);
			if (M && *M != Current.Player)
			{
				FState Next = Current;
				Next.Player = *M;
				Relax(Next, D, Index, false, FFloorPuzzleStep());
			}
		}

		// 構造制御端末
		for (const FFloorPuzzleStructureControl& Control : Model.StructureControls)
		{
			const int32* TerminalModule = ModuleIndex.Find(Control.ModuleId);
			if (!TerminalModule || !Reachable.Contains(Control.ModuleId))
			{
				continue;
			}
			if (Control.bAllowReset)
			{
				FState Next = States[0];
				Next.Player = *TerminalModule;
				FFloorPuzzleStep Step;
				Step.Kind = FFloorPuzzleStep::EKind::ResetPuzzle;
				Step.AtModule = Control.ModuleId;
				Relax(Next, D + 1, Index, true, Step);
			}
			for (const FName& LayoutId : Control.LayoutIds)
			{
				const FFloorPuzzleLayout* const* Layout = LayoutById.Find(LayoutId);
				if (!Layout)
				{
					continue;
				}
				const FFloorPlacementCheck Check = FFloorPlacementValidator::Validate(PlacementDescs(Current), (*Layout)->Placements);
				if (!Check.IsValid() || Check.Moves.Num() == 0)
				{
					continue; // 実行不可、または何も動かない
				}
				// 端末のあるモジュールが動く Layout はプレイヤー占有で実行できない（LF-MOV-002）
				if (Check.Moves.ContainsByPredicate([&](const FFloorResolvedMove& Move) { return Move.bMoves && Move.ModuleId == Control.ModuleId; }))
				{
					continue;
				}
				FState Next = Current;
				Next.Player = *TerminalModule;
				for (const TPair<FName, TPair<FIntVector, int32>>& Final : Check.FinalPlacements)
				{
					if (const int32* M = ModuleIndex.Find(Final.Key))
					{
						Next.Slots[*M] = Final.Value.Key;
						Next.Yaws[*M] = Final.Value.Value;
					}
				}
				FFloorPuzzleStep Step;
				Step.Kind = FFloorPuzzleStep::EKind::ApplyLayout;
				Step.Id = LayoutId;
				Step.AtModule = Control.ModuleId;
				Relax(Settle(Next), D + 1, Index, true, Step);
			}
		}

		// 電源端末
		for (const FFloorPuzzlePowerControl& Control : Model.PowerControls)
		{
			const int32* TerminalModule = ModuleIndex.Find(Control.ModuleId);
			const int32 Node = Model.StartInput.PowerNodes.IndexOfByPredicate([&](const FFloorPowerNodeDesc& N) { return N.NodeId == Control.NodeId; });
			if (!TerminalModule || Node == INDEX_NONE || !Reachable.Contains(Control.ModuleId))
			{
				continue;
			}
			const bool bOn = !Current.NodeOn[Node];
			if (Control.bOneWay && !bOn)
			{
				continue;
			}
			FState Next = Current;
			Next.Player = *TerminalModule;
			Next.NodeOn[Node] = bOn;
			FFloorPuzzleStep Step;
			Step.Kind = FFloorPuzzleStep::EKind::SetPower;
			Step.Id = Control.NodeId;
			Step.bOn = bOn;
			Step.AtModule = Control.ModuleId;
			Relax(Settle(Next), D + 1, Index, true, Step);
		}
	}

	FString FSearch::Describe(const FState& State) const
	{
		TArray<FString> Parts;
		for (int32 I = 0; I < Model.Modules.Num(); ++I)
		{
			if (Model.Modules[I].bIsMovable)
			{
				Parts.Add(FString::Printf(TEXT("%s=(%d,%d,%d)"), *Model.Modules[I].ModuleId.ToString(), State.Slots[I].X, State.Slots[I].Y, State.Slots[I].Z));
			}
		}
		for (int32 I = 0; I < Model.StartInput.PowerNodes.Num(); ++I)
		{
			const FFloorPowerNodeDesc& Node = Model.StartInput.PowerNodes[I];
			if (Node.Type == EFloorPowerNodeType::Source || Node.Type == EFloorPowerNodeType::Switch)
			{
				Parts.Add(FString::Printf(TEXT("%s=%s"), *Node.NodeId.ToString(), State.NodeOn[I] ? TEXT("ON") : TEXT("OFF")));
			}
		}
		for (int32 I = 0; I < Model.StartInput.Doors.Num(); ++I)
		{
			Parts.Add(FString::Printf(TEXT("%s=%s"), *Model.StartInput.Doors[I].DoorId.ToString(),
				*StaticEnum<EFloorDoorState>()->GetNameStringByValue((int64)State.Doors[I])));
		}
		Parts.Add(FString::Printf(TEXT("Player=%s"), *Model.Modules[State.Player].ModuleId.ToString()));
		return FString::Join(Parts, TEXT(" "));
	}

	TArray<FString> FSearch::PathTo(int32 Index) const
	{
		TArray<FString> Path;
		for (int32 I = Index; I != INDEX_NONE && Via[I].Parent != INDEX_NONE; I = Via[I].Parent)
		{
			Path.Add(Via[I].bIsStep ? Via[I].Step.ToString() : FString::Printf(TEXT("Walk:%s"), *Model.Modules[States[I].Player].ModuleId.ToString()));
		}
		Algo::Reverse(Path);
		return Path;
	}

	FFloorPuzzleSolveResult FSearch::Run()
	{
		FFloorPuzzleSolveResult Result;
		const int32* StartModule = ModuleIndex.Find(Model.StartModule);
		if (!StartModule || !ModuleIndex.Contains(Model.GoalModule))
		{
			return Result;
		}

		FState Start;
		for (const FFloorModulePlacementDesc& Desc : Model.Modules)
		{
			Start.Slots.Add(Desc.CurrentSlot);
			Start.Yaws.Add(Desc.CurrentYawSteps);
		}
		for (const FFloorPowerNodeDesc& Node : Model.StartInput.PowerNodes)
		{
			Start.NodeOn.Add(Node.bOn);
		}
		for (const FFloorDoorDesc& Door : Model.StartInput.Doors)
		{
			Start.Doors.Add(Door.State);
		}
		Start.Player = *StartModule;
		// 開始状態は States[0]（初期化の戻り先）
		Relax(Settle(Start), 0, INDEX_NONE, false, FFloorPuzzleStep());

		// 0-1 BFS（層 = 歩行を除く手数）
		for (int32 Layer = 0; Layer < Layers.Num(); ++Layer)
		{
			while (Layers[Layer].Num() > 0)
			{
				const int32 Index = Layers[Layer].Pop(EAllowShrinking::No);
				if (!Expanded[Index] && Dist[Index] == Layer)
				{
					Expand(Index);
				}
			}
		}

		Result.StateCount = States.Num();
		Result.bTruncated = bTruncated;

		// クリア状態（ゴールへ歩いて行ける）
		TArray<bool> CanFinish;
		CanFinish.Init(false, States.Num());
		TArray<int32> Queue;
		int32 BestGoal = INDEX_NONE;
		for (int32 I = 0; I < States.Num(); ++I)
		{
			if (ReachableFrom(States[I]).Contains(Model.GoalModule))
			{
				CanFinish[I] = true;
				Queue.Add(I);
				if (BestGoal == INDEX_NONE || Dist[I] < Dist[BestGoal])
				{
					BestGoal = I;
				}
			}
		}
		Result.bSolvable = BestGoal != INDEX_NONE;
		if (!Result.bSolvable)
		{
			return Result;
		}
		for (int32 I = BestGoal; I != INDEX_NONE && Via[I].Parent != INDEX_NONE; I = Via[I].Parent)
		{
			if (Via[I].bIsStep)
			{
				Result.Solution.Insert(Via[I].Step, 0);
			}
		}

		// 逆向きにたどって「クリアできる状態」を求め、残りを詰みとする
		for (int32 Head = 0; Head < Queue.Num(); ++Head)
		{
			for (int32 Prev : Reverse[Queue[Head]])
			{
				if (!CanFinish[Prev])
				{
					CanFinish[Prev] = true;
					Queue.Add(Prev);
				}
			}
		}
		int32 FirstDead = INDEX_NONE;
		for (int32 I = 0; I < States.Num(); ++I)
		{
			if (!CanFinish[I] && Expanded[I])
			{
				Result.DeadEnds.Add(Describe(States[I]));
				if (FirstDead == INDEX_NONE || Dist[I] < Dist[FirstDead])
				{
					FirstDead = I;
				}
			}
		}
		if (FirstDead != INDEX_NONE)
		{
			Result.DeadEndPathExample = PathTo(FirstDead);
		}
		return Result;
	}
}

FString FFloorPuzzleStep::ToString() const
{
	switch (Kind)
	{
	case EKind::ApplyLayout: return FString::Printf(TEXT("Layout:%s@%s"), *Id.ToString(), *AtModule.ToString());
	case EKind::ResetPuzzle: return FString::Printf(TEXT("Reset@%s"), *AtModule.ToString());
	case EKind::SetPower: return FString::Printf(TEXT("Power:%s=%s@%s"), *Id.ToString(), bOn ? TEXT("ON") : TEXT("OFF"), *AtModule.ToString());
	}
	return FString();
}

FString FFloorPuzzleSolveResult::Summary() const
{
	return FString::Printf(TEXT("Solvable=%d Steps=%d States=%d DeadEnds=%d Truncated=%d Solution=[%s]"),
		bSolvable ? 1 : 0, Solution.Num(), StateCount, DeadEnds.Num(), bTruncated ? 1 : 0,
		*FString::JoinBy(Solution, TEXT(", "), [](const FFloorPuzzleStep& S) { return S.ToString(); }));
}

FFloorPuzzleSolveResult FFloorPuzzleSolver::Solve(const FFloorPuzzleModel& Model, int32 MaxStates)
{
	FloorPuzzleSolverPrivate::FSearch Search(Model, MaxStates);
	return Search.Run();
}
