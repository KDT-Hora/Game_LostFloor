// LOST FLOOR - lf.* コンソールコマンドとデバッグ描画（技術設計書 §7, LF-DEV-006/007/011, LF-CON-011）
// 全体を #if !UE_BUILD_SHIPPING で囲み、製品ビルドには含めない (LF-DEV-013)。

#include "Debug/FloorDebug.h"
#include "Structure/FloorStructureManager.h"

#if !UE_BUILD_SHIPPING

#include "Structure/FloorModule.h"
#include "Structure/FloorLayoutData.h"
#include "Structure/FloorOccupancy.h"
#include "Power/FloorPowerNodeComponent.h"
#include "Gameplay/FloorInteractionComponent.h"
#include "Gameplay/FloorScannerComponent.h"
#include "Gameplay/FloorMapComponent.h"
#include "Gameplay/FloorRespawnComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Containers/Ticker.h"
#include "HAL/IConsoleManager.h"
#include "DrawDebugHelpers.h"
#include "EngineUtils.h"

namespace FloorDebug
{
	bool bDrawConnectors = false;
	bool bDrawPower = false;
	bool bDrawOccupancy = false;

	namespace
	{
		void ForEachManager(UWorld* World, TFunctionRef<void(AFloorStructureManager*)> Fn)
		{
			if (!World)
			{
				return;
			}
			for (TActorIterator<AFloorStructureManager> It(World); It; ++It)
			{
				Fn(*It);
			}
		}

		/** LayoutId でこの区画の Layout を探す */
		const UFloorLayoutData* FindLayout(const AFloorStructureManager* Manager, FName LayoutId)
		{
			for (const UFloorLayoutData* Layout : Manager->AvailableLayouts)
			{
				if (Layout && Layout->LayoutId == LayoutId)
				{
					return Layout;
				}
			}
			return nullptr;
		}

		FString DescribeResult(const FFloorValidationResult& Result)
		{
			const FString Reasons = FString::JoinBy(Result.Reasons, TEXT(","), [](EFloorRejectReason R) { return StaticEnum<EFloorRejectReason>()->GetNameStringByValue((int64)R); });
			auto Names = [](const TArray<FName>& List) { return FString::JoinBy(List, TEXT(","), [](const FName& N) { return N.ToString(); }); };
			return FString::Printf(TEXT("Result=%s Reasons=%s Offending=%s Unreachable=%s Locked=%s Isolated=%s"),
				*StaticEnum<EFloorPreviewResult>()->GetNameStringByValue((int64)Result.Result), *Reasons,
				*Names(Result.OffendingModules), *Names(Result.UnreachableDestinations), *Names(Result.LockedDestinations), *Names(Result.IsolatedModules));
		}

		void RefreshTick(UWorld* World)
		{
			ForEachManager(World, [](AFloorStructureManager* Manager) { Manager->UpdateTickEnabled(); });
		}

		bool ParseToggle(const TArray<FString>& Args, bool bCurrent)
		{
			return Args.Num() > 0 ? FCString::Atoi(*Args[0]) != 0 : !bCurrent;
		}

		void LayoutCommand(const TArray<FString>& Args, UWorld* World, bool bApply)
		{
			if (Args.Num() < 1)
			{
				UE_LOG(LogFloorStructure, Warning, TEXT("Usage: lf.Layout.%s <LayoutId>"), bApply ? TEXT("Apply") : TEXT("Preview"));
				return;
			}
			const FName LayoutId(*Args[0]);
			bool bFound = false;
			ForEachManager(World, [&](AFloorStructureManager* Manager)
			{
				if (const UFloorLayoutData* Layout = FindLayout(Manager, LayoutId))
				{
					bFound = true;
					const FFloorValidationResult Result = bApply ? Manager->RequestApplyLayout(Layout) : Manager->PreviewLayout(Layout);
					UE_LOG(LogFloorStructure, Display, TEXT("[lf.Layout.%s] Zone=%s Layout=%s %s"), bApply ? TEXT("Apply") : TEXT("Preview"),
						*Manager->ZoneId.ToString(), *LayoutId.ToString(), *DescribeResult(Result));
				}
			});
			if (!bFound)
			{
				UE_LOG(LogFloorStructure, Warning, TEXT("[lf.Layout] Layout '%s' is not available in any zone."), *LayoutId.ToString());
			}
		}
	}

	static FAutoConsoleCommandWithWorldAndArgs CmdLayoutApply(TEXT("lf.Layout.Apply"),
		TEXT("lf.Layout.Apply <LayoutId> : 任意の Layout を検証付きで適用する"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) { LayoutCommand(Args, World, true); }));

	static FAutoConsoleCommandWithWorldAndArgs CmdLayoutPreview(TEXT("lf.Layout.Preview"),
		TEXT("lf.Layout.Preview <LayoutId> : 検証結果をログに出す"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) { LayoutCommand(Args, World, false); }));

	static FAutoConsoleCommandWithWorldAndArgs CmdPowerSet(TEXT("lf.Power.Set"),
		TEXT("lf.Power.Set <NodeId> <0/1> : 電源・スイッチを切り替える"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() < 2)
			{
				UE_LOG(LogFloorPower, Warning, TEXT("Usage: lf.Power.Set <NodeId> <0/1>"));
				return;
			}
			const FName NodeId(*Args[0]);
			const bool bOn = FCString::Atoi(*Args[1]) != 0;
			ForEachManager(World, [&](AFloorStructureManager* Manager)
			{
				if (Manager->FindPowerNode(NodeId))
				{
					const bool bOk = Manager->SetPowerNodeOn(NodeId, bOn);
					UE_LOG(LogFloorPower, Display, TEXT("[lf.Power.Set] Zone=%s Node=%s On=%d Result=%s"),
						*Manager->ZoneId.ToString(), *NodeId.ToString(), bOn ? 1 : 0, bOk ? TEXT("OK") : TEXT("Rejected"));
				}
			});
		}));

	// --- プレイヤー操作の代行（キー入力なしの動作確認・スクリーンショット用）
	UFloorInteractionComponent* FindInteraction(UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		return PC ? PC->FindComponentByClass<UFloorInteractionComponent>() : nullptr;
	}

	static FAutoConsoleCommandWithWorldAndArgs CmdInteract(TEXT("lf.Player.Interact"),
		TEXT("lf.Player.Interact : 操作キー(E)と同じ"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UFloorInteractionComponent* Interaction = FindInteraction(World))
			{
				Interaction->UpdateFocus();
				Interaction->Interact();
			}
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdScan(TEXT("lf.Player.Scan"),
		TEXT("lf.Player.Scan : スキャンキー(F)と同じ"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
			if (UFloorScannerComponent* Scanner = PC ? PC->FindComponentByClass<UFloorScannerComponent>() : nullptr)
			{
				Scanner->StartScan();
			}
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdFail(TEXT("lf.Player.Fail"),
		TEXT("lf.Player.Fail [capture] : 重大失敗を起こしてチェックポイントへ戻す（既定は落下）"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
			if (UFloorRespawnComponent* Respawn = PC ? PC->FindComponentByClass<UFloorRespawnComponent>() : nullptr)
			{
				const bool bCapture = Args.Num() > 0 && Args[0] == TEXT("capture");
				UE_LOG(LogFloorStructure, Log, TEXT("[Debug] Fail Accepted=%d"), Respawn->ReportFailure(bCapture ? EFloorFailureKind::Capture : EFloorFailureKind::Fall) ? 1 : 0);
			}
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdMap(TEXT("lf.Map"),
		TEXT("lf.Map open|close|floor <d>|hide|reset|rotate <yaw> <pitch>|zoom <f>|pan <x> <y>|reveal <0|1> : 構造マップの操作"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
			UFloorMapComponent* Map = PC ? PC->FindComponentByClass<UFloorMapComponent>() : nullptr;
			if (!Map || Args.Num() == 0)
			{
				return;
			}
			auto Num = [&Args](int32 I) { return Args.IsValidIndex(I) ? FCString::Atof(*Args[I]) : 0.f; };
			const FString& Op = Args[0];
			if (Op == TEXT("open")) { Map->OpenMap(); }
			else if (Op == TEXT("close")) { Map->CloseMap(); }
			else if (Op == TEXT("floor")) { Map->CycleFloor(FMath::RoundToInt(Num(1))); }
			else if (Op == TEXT("hide")) { Map->ToggleHideOtherFloors(); }
			else if (Op == TEXT("reset")) { Map->ResetView(); }
			else if (Op == TEXT("rotate")) { Map->GetCamera().Rotate(Num(1), Num(2)); }
			else if (Op == TEXT("zoom")) { Map->GetCamera().ZoomBy(Num(1)); }
			else if (Op == TEXT("pan")) { Map->GetCamera().PanByScreen(FVector2D(Num(1), Num(2))); }
			else if (Op == TEXT("reveal")) { Map->SetRevealAll(Num(1) != 0.f); }
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdMenuMove(TEXT("lf.Player.MenuMove"),
		TEXT("lf.Player.MenuMove <delta> : 端末メニューの選択を動かす"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UFloorInteractionComponent* Interaction = FindInteraction(World))
			{
				Interaction->MoveSelection(Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 1);
			}
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdWalkTo(TEXT("lf.Player.WalkTo"),
		TEXT("lf.Player.WalkTo <x> <y> [timeout] : 移動入力で (x,y) へ直進する（壁・扉・シャッターで止まる。入力ロック中は動かない）"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
			TWeakObjectPtr<APawn> Pawn = PC ? PC->GetPawn() : nullptr;
			if (!Pawn.IsValid() || Args.Num() < 2)
			{
				return;
			}
			const FVector2D Target(FCString::Atof(*Args[0]), FCString::Atof(*Args[1]));
			const double Deadline = FPlatformTime::Seconds() + (Args.Num() > 2 ? FCString::Atof(*Args[2]) : 8.0);
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Pawn, Target, Deadline](float)
			{
				if (!Pawn.IsValid())
				{
					return false;
				}
				const FVector2D Here(Pawn->GetActorLocation());
				const bool bArrived = FVector2D::Distance(Here, Target) < 30.f;
				if (bArrived || FPlatformTime::Seconds() > Deadline)
				{
					UE_LOG(LogFloorStructure, Display, TEXT("[lf.Player.WalkTo] Target=(%.0f,%.0f) Result=%s Location=(%.0f,%.0f)"), Target.X, Target.Y, bArrived ? TEXT("Arrived") : TEXT("Stopped"), Here.X, Here.Y);
					return false;
				}
				Pawn->AddMovementInput(FVector((Target - Here).GetSafeNormal(), 0.f));
				return true;
			}));
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdTeleport(TEXT("lf.Player.Teleport"),
		TEXT("lf.Player.Teleport <x> <y> [yaw] [z] : プレイヤーを足元位置 (x,y,z) へ移す（z の既定は 0）"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
			APawn* Pawn = PC ? PC->GetPawn() : nullptr;
			if (!Pawn || Args.Num() < 2)
			{
				return;
			}
			const float FootZ = Args.Num() > 3 ? FCString::Atof(*Args[3]) : 0.f;
			Pawn->TeleportTo(FVector(FCString::Atof(*Args[0]), FCString::Atof(*Args[1]), FootZ + 100.f), FRotator::ZeroRotator);
			if (Args.Num() > 2)
			{
				PC->SetControlRotation(FRotator(-30.f, FCString::Atof(*Args[2]), 0.f));
			}
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdSequence(TEXT("lf.Debug.Sequence"),
		TEXT("lf.Debug.Sequence cmd1; wait 2; cmd2 ... : コマンドを時間差で順に実行する（-ExecCmds からの自動確認用）"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			TArray<FString> Steps;
			FString::Join(Args, TEXT(" ")).ParseIntoArray(Steps, TEXT(";"), true);
			float Delay = 0.f;
			TWeakObjectPtr<UWorld> WeakWorld(World);
			for (FString Step : Steps)
			{
				Step.TrimStartAndEndInline();
				if (Step.StartsWith(TEXT("wait ")))
				{
					Delay += FCString::Atof(*Step.RightChop(5));
					continue;
				}
				FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakWorld, Step](float)
				{
					if (WeakWorld.IsValid() && GEngine)
					{
						UE_LOG(LogFloorStructure, Display, TEXT("[Sequence] %s"), *Step);
						// HighResShot などビューポート側のコマンドも通るよう、プレイヤーがいればその経路で実行する
						if (APlayerController* PC = WeakWorld->GetFirstPlayerController())
						{
							PC->ConsoleCommand(Step);
						}
						else
						{
							GEngine->Exec(WeakWorld.Get(), *Step);
						}
					}
					return false;
				}), Delay);
			}
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdAnchorSet(TEXT("lf.Anchor.Set"),
		TEXT("lf.Anchor.Set <ModuleId> <0/1> : モジュールを固定・解除する（LF-ANC-004）"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() < 2)
			{
				UE_LOG(LogFloorStructure, Warning, TEXT("Usage: lf.Anchor.Set <ModuleId> <0/1>"));
				return;
			}
			const FName ModuleId(*Args[0]);
			const bool bOn = FCString::Atoi(*Args[1]) != 0;
			ForEachManager(World, [&](AFloorStructureManager* Manager)
			{
				if (Manager->FindModule(ModuleId))
				{
					const bool bOk = bOn ? Manager->AnchorModule(ModuleId) : Manager->ReleaseAnchor(ModuleId);
					UE_LOG(LogFloorStructure, Display, TEXT("[lf.Anchor.Set] Zone=%s Module=%s On=%d Result=%s"), *Manager->ZoneId.ToString(), *ModuleId.ToString(), bOn ? 1 : 0, bOk ? TEXT("OK") : TEXT("Refused"));
				}
			});
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdPuzzleReset(TEXT("lf.Puzzle.Reset"),
		TEXT("lf.Puzzle.Reset [ZoneId] : 区画を初期状態へ戻す（省略時は全区画）"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const FName ZoneFilter = Args.Num() > 0 ? FName(*Args[0]) : NAME_None;
			ForEachManager(World, [&](AFloorStructureManager* Manager)
			{
				if (ZoneFilter.IsNone() || Manager->ZoneId == ZoneFilter)
				{
					UE_LOG(LogFloorStructure, Display, TEXT("[lf.Puzzle.Reset] Zone=%s Result=%s"),
						*Manager->ZoneId.ToString(), Manager->ResetPuzzle() ? TEXT("OK") : TEXT("Rejected"));
				}
			});
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdFailNextMove(TEXT("lf.Debug.FailNextMove"),
		TEXT("lf.Debug.FailNextMove : 次の構造変更を移動途中で失敗させる（ロールバック検証, LF-TST-006）"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ForEachManager(World, [](AFloorStructureManager* Manager) { Manager->bFailNextMove = true; });
			UE_LOG(LogFloorStructure, Display, TEXT("[lf.Debug.FailNextMove] armed"));
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdDrawConnectors(TEXT("lf.Debug.Connectors"),
		TEXT("lf.Debug.Connectors <0/1> : 接続口・法線・接続結果・通行可否を描画する"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			bDrawConnectors = ParseToggle(Args, bDrawConnectors);
			RefreshTick(World);
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdDrawPower(TEXT("lf.Debug.Power"),
		TEXT("lf.Debug.Power <0/1> : Power Graph を描画する"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			bDrawPower = ParseToggle(Args, bDrawPower);
			RefreshTick(World);
		}));

	static FAutoConsoleCommandWithWorldAndArgs CmdDrawOccupancy(TEXT("lf.Debug.Occupancy"),
		TEXT("lf.Debug.Occupancy <0/1> : 占有セル・安全領域・掃引セル・Waypoint を描画する"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			bDrawOccupancy = ParseToggle(Args, bDrawOccupancy);
			RefreshTick(World);
		}));
}

void AFloorStructureManager::DrawDebug() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const FFloorGridSpec Grid = GetGridSpec();
	const FVector Up(0.f, 0.f, 20.f);

	if (FloorDebug::bDrawConnectors)
	{
		// 緑 = 接続・通行可 / 黄 = 接続・通行不可 / 赤 = 未接続
		const TArray<FFloorConnectorDesc>& Connectors = CurrentState.Connectors;
		for (int32 I = 0; I < Connectors.Num(); ++I)
		{
			const FFloorConnectorDesc& C = Connectors[I];
			const int32 Partner = CurrentState.Physical.GetConnectedPartner(I);
			const bool bPassable = CurrentState.ConnectorPassable.IsValidIndex(I) && CurrentState.ConnectorPassable[I];
			const FColor Color = Partner == INDEX_NONE ? FColor::Red : (bPassable ? FColor::Green : FColor::Yellow);
			DrawDebugSphere(World, C.Location + Up, 15.f, 8, Color, false, -1.f, SDPG_Foreground);
			DrawDebugDirectionalArrow(World, C.Location + Up, C.Location + Up + C.Normal * 80.f, 20.f, Color, false, -1.f, SDPG_Foreground, 2.f);
			DrawDebugString(World, C.Location + Up * 4.f, FString::Printf(TEXT("%s.%s"), *C.ModuleId.ToString(), *C.ConnectorId.ToString()), nullptr, Color, 0.f, true);
		}
		for (const FFloorConnection& Connection : CurrentState.Traversal.GetConnections())
		{
			const FVector A = Connectors[Connection.ConnectorA].Location + Up * 2.f;
			const FColor Color = (Connection.bTraversableAToB || Connection.bTraversableBToA) ? FColor::Green : FColor::Yellow;
			DrawDebugLine(World, A, A + FVector(0, 0, 250.f), Color, false, -1.f, SDPG_Foreground, 4.f);
		}
	}

	if (FloorDebug::bDrawPower)
	{
		TMap<FName, FVector> NodeLocations;
		for (const TPair<FName, TObjectPtr<UFloorPowerNodeComponent>>& Pair : PowerNodes)
		{
			if (const UFloorPowerNodeComponent* Node = Pair.Value)
			{
				const FVector Location = Node->MakeDesc().Location + FVector(0, 0, 150.f);
				NodeLocations.Add(Pair.Key, Location);
				const FColor Color = CurrentState.Power.IsPowered(Pair.Key) ? FColor::Yellow : FColor(90, 90, 90);
				DrawDebugBox(World, Location, FVector(12.f), Color, false, -1.f, SDPG_Foreground, 2.f);
				DrawDebugString(World, Location + FVector(0, 0, 30.f), FString::Printf(TEXT("%s [%s]%s"), *Pair.Key.ToString(),
					*StaticEnum<EFloorPowerNodeType>()->GetNameStringByValue((int64)Node->NodeType), Node->IsOn() ? TEXT(" ON") : TEXT("")),
					nullptr, Color, 0.f, true);
			}
		}
		for (const TPair<FName, FName>& Link : CurrentState.Power.GetLinks())
		{
			const FVector* A = NodeLocations.Find(Link.Key);
			const FVector* B = NodeLocations.Find(Link.Value);
			if (A && B)
			{
				const bool bPowered = CurrentState.Power.IsPowered(Link.Key) && CurrentState.Power.IsPowered(Link.Value);
				DrawDebugLine(World, *A, *B, bPowered ? FColor::Yellow : FColor(90, 90, 90), false, -1.f, SDPG_Foreground, 3.f);
			}
		}
	}

	if (FloorDebug::bDrawOccupancy)
	{
		const FVector HalfCell(Grid.HorizontalSlotSize * 0.5f, Grid.HorizontalSlotSize * 0.5f, Grid.VerticalSlotPitch * 0.5f);
		for (const TPair<FName, TObjectPtr<AFloorModule>>& Pair : Modules)
		{
			FIntVector Slot;
			int32 Yaw = 0;
			GetCurrentPlacement(Pair.Value, Slot, Yaw);
			for (const FIntVector& Cell : Pair.Value->GetOccupiedCells(Slot, Yaw))
			{
				DrawDebugBox(World, Grid.SlotToWorld(Cell) + FVector(0, 0, HalfCell.Z), HalfCell * 0.98f, FColor::Cyan, false, -1.f, SDPG_World, 1.f);
			}
		}
		// 境界安全領域（接続面 ±BoundarySafeDistance）
		for (const FFloorConnectorDesc& C : CurrentState.Connectors)
		{
			const FVector Extent(BoundarySafeDistance, C.OpeningSize.X * 0.5f + PlayerCapsuleRadius, (C.OpeningSize.Y + 150.f) * 0.5f);
			DrawDebugBox(World, C.Location + FVector(0, 0, Extent.Z - 50.f), Extent, C.Normal.ToOrientationQuat(), FColor::Orange, false, -1.f, SDPG_World, 1.f);
		}
		// 実行中の掃引セルと Waypoint
		for (const FFloorResolvedMove& Move : ActivePlan.Moves)
		{
			if (ChangeStep == EFloorChangeStep::Idle)
			{
				break;
			}
			for (const FIntVector& Cell : Move.SweptCells)
			{
				DrawDebugBox(World, Grid.SlotToWorld(Cell) + FVector(0, 0, HalfCell.Z), HalfCell * 0.9f, FColor::Magenta, false, -1.f, SDPG_World, 2.f);
			}
			for (int32 I = 1; I < Move.PathSlots.Num(); ++I)
			{
				DrawDebugLine(World, Grid.SlotToWorld(Move.PathSlots[I - 1]) + Up * 5.f, Grid.SlotToWorld(Move.PathSlots[I]) + Up * 5.f, FColor::Magenta, false, -1.f, SDPG_Foreground, 4.f);
			}
		}
		FVector Foot;
		if (GetPlayerFootLocation(Foot))
		{
			DrawDebugSphere(World, Foot + Up, 25.f, 8, FColor::White, false, -1.f, SDPG_Foreground);
		}
	}
}

#endif // !UE_BUILD_SHIPPING

#if UE_BUILD_SHIPPING
void AFloorStructureManager::DrawDebug() const
{
}
#endif
