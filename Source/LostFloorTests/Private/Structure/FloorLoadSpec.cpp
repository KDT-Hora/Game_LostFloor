// LOST FLOOR - 構造変更負荷の計測（P3-10, LF-TST-017）
// 08 §8.5 の 1 区画の上限（16 モジュール、うち移動 8）で計測する:
//   南の列 y=0 に固定 8 個（東西に連結）、北の列 y=1 に移動 8 個（東西に連結、許可スロットは y=1 / y=2）。
//   Layout UP で移動 8 個を同時に 1 スロット北へ（固定の列と切れる）、DOWN で戻す。
//   全接続口に電力ノードを付け、x=0 の固定モジュールの電源から全体へ給電する（電力グラフも最大に近い形）。
// 計測: (1) 接続 → 電力 → 扉 → 通行の再計算 1 回（目標 2ms 以下）、(2) Layout 検証（プレビュー）1 回、
//       (3) 8 個同時移動中の 1 フレーム（テストワールド全体の Tick, 目標 60fps = 16.6ms 以下）。
// 値は AddInfo とログ（[Perf]）に出し、docs/phase3/P3-10_負荷計測.md に記録する。

#include "Misc/AutomationTest.h"
#include "Fixtures/FloorTestZone.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorLayoutData.h"
#include "Power/FloorPowerNodeComponent.h"
#include "HAL/PlatformTime.h"

namespace FloorLoadTest
{
	const FName ZoneId(TEXT("TLOAD"));
	constexpr int32 Columns = 8;
	constexpr float Half = 200.f;

	FName FixedId(int32 X) { return FName(*FString::Printf(TEXT("TLOAD_F%d"), X)); }
	FName MovableId(int32 X) { return FName(*FString::Printf(TEXT("TLOAD_M%d"), X)); }

	/** 接続口と、その接続口に結んだ電力ノード（同じモジュール内のノードは全て相互に連結） */
	void AddPort(AFloorModule* Module, const TCHAR* Dir, const FVector& Local, float Yaw, TArray<FName>& OutNodes)
	{
		FloorTestBuild::AddConnector(Module, Dir, Local, Yaw);
		OutNodes.Add(FName(*FString::Printf(TEXT("PC_%s_%s"), *Module->ModuleId.ToString(), Dir)));
	}

	void AddPowerNodes(AFloorModule* Module, const TArray<FName>& Nodes, const TArray<FString>& Dirs)
	{
		for (int32 Index = 0; Index < Nodes.Num(); ++Index)
		{
			TArray<FName> Links = Nodes;
			Links.RemoveAt(Index);
			FloorTestBuild::AddPowerNode(Module, Nodes[Index], EFloorPowerNodeType::Connector, false, Links, FName(*Dirs[Index]));
		}
	}

	struct FStats
	{
		double AvgMs = 0.0;
		double MaxMs = 0.0;
		int32 Samples = 0;

		void Add(double Ms)
		{
			AvgMs += Ms;
			MaxMs = FMath::Max(MaxMs, Ms);
			++Samples;
		}
		void Finish() { AvgMs = Samples > 0 ? AvgMs / Samples : 0.0; }
		FString ToString() const { return FString::Printf(TEXT("avg %.3f ms / max %.3f ms (%d samples)"), AvgMs, MaxMs, Samples); }
	};
}

BEGIN_DEFINE_SPEC(FFloorLoadSpec, "LostFloor.Perf.StructureLoad",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	TUniquePtr<FFloorTestWorld> TestWorld;
	AFloorStructureManager* Manager = nullptr;
	UFloorLayoutData* Up = nullptr;
	UFloorLayoutData* Down = nullptr;

	void Report(const TCHAR* Label, const FloorLoadTest::FStats& Stats)
	{
		const FString Line = FString::Printf(TEXT("[Perf] %s: %s"), Label, *Stats.ToString());
		AddInfo(Line);
		UE_LOG(LogTemp, Display, TEXT("%s"), *Line);
	}
END_DEFINE_SPEC(FFloorLoadSpec)

void FFloorLoadSpec::Define()
{
	using namespace FloorLoadTest;

	BeforeEach([this]()
	{
		TestWorld = MakeUnique<FFloorTestWorld>();
		UWorld* World = TestWorld->Get();
		TArray<TPair<FName, FIntVector>> UpTargets, DownTargets;
		for (int32 X = 0; X < Columns; ++X)
		{
			// 固定（南の列）: W / E / N。x=0 に電源
			AFloorModule* F = FloorTestBuild::SpawnModule(World, ZoneId, FixedId(X), FIntVector(X, 0, 0), false);
			TArray<FName> FNodes;
			TArray<FString> FDirs;
			if (X > 0) { AddPort(F, TEXT("W"), FVector(-Half, 0, 0), 180.f, FNodes); FDirs.Add(TEXT("W")); }
			if (X < Columns - 1) { AddPort(F, TEXT("E"), FVector(Half, 0, 0), 0.f, FNodes); FDirs.Add(TEXT("E")); }
			AddPort(F, TEXT("N"), FVector(0, Half, 0), 90.f, FNodes); FDirs.Add(TEXT("N"));
			AddPowerNodes(F, FNodes, FDirs);
			if (X == 0)
			{
				FloorTestBuild::AddPowerNode(F, TEXT("PS_LOAD"), EFloorPowerNodeType::Source, true, FNodes);
			}

			// 移動（北の列）: W / E / S。y=1 ⇄ y=2
			AFloorModule* M = FloorTestBuild::SpawnModule(World, ZoneId, MovableId(X), FIntVector(X, 1, 0), true, { FIntVector(X, 1, 0), FIntVector(X, 2, 0) });
			TArray<FName> MNodes;
			TArray<FString> MDirs;
			if (X > 0) { AddPort(M, TEXT("W"), FVector(-Half, 0, 0), 180.f, MNodes); MDirs.Add(TEXT("W")); }
			if (X < Columns - 1) { AddPort(M, TEXT("E"), FVector(Half, 0, 0), 0.f, MNodes); MDirs.Add(TEXT("E")); }
			AddPort(M, TEXT("S"), FVector(0, -Half, 0), -90.f, MNodes); MDirs.Add(TEXT("S"));
			AddPowerNodes(M, MNodes, MDirs);

			UpTargets.Add({ MovableId(X), FIntVector(X, 2, 0) });
			DownTargets.Add({ MovableId(X), FIntVector(X, 1, 0) });
		}
		Up = FloorTestBuild::MakeLayout(TEXT("TLOAD_UP"), ZoneId, UpTargets);
		Down = FloorTestBuild::MakeLayout(TEXT("TLOAD_DOWN"), ZoneId, DownTargets);

		FActorSpawnParameters Params;
		Params.bDeferConstruction = true;
		Manager = World->SpawnActor<AFloorStructureManager>(AFloorStructureManager::StaticClass(), FTransform::Identity, Params);
		Manager->ZoneId = ZoneId;
		Manager->AvailableLayouts = { Up, Down };
		Manager->PlayerFootLocationOverride = FVector(0.f, -2000.f, 0.f); // 区画の外（安全確認で止めない）
		Manager->FinishSpawning(FTransform::Identity);
	});
	AfterEach([this]()
	{
		Manager = nullptr;
		TestWorld.Reset();
	});

	// 計測条件どおりの区画になっていること
	It(TEXT("ZoneAtUpperLimit"), [this]()
	{
		TestEqual(TEXT("modules"), Manager->GetModules().Num(), 16);
		int32 Movable = 0;
		for (const TPair<FName, TObjectPtr<AFloorModule>>& Pair : Manager->GetModules())
		{
			Movable += Pair.Value->bIsMovable ? 1 : 0;
		}
		TestEqual(TEXT("movable"), Movable, 8);
		TestTrue(TEXT("power reaches the far movable"), Manager->IsPowerNodePowered(TEXT("PC_TLOAD_M7_W")));
		TestTrue(TEXT("connected"), Manager->IsModuleReachable(FixedId(0), MovableId(Columns - 1)));
		TestTrue(TEXT("up is valid"), Manager->PreviewLayout(Up).IsExecutable());
	});

	// (1) 再計算 1 回（LF-TST-017 目標 2ms 以下）
	It(TEXT("RecomputeUnder2ms"), [this]()
	{
		for (int32 Warmup = 0; Warmup < 10; ++Warmup)
		{
			Manager->RecomputeGraphs(true);
		}
		FStats Stats;
		for (int32 Index = 0; Index < 200; ++Index)
		{
			const double Start = FPlatformTime::Seconds();
			Manager->RecomputeGraphs(true);
			Stats.Add((FPlatformTime::Seconds() - Start) * 1000.0);
		}
		Stats.Finish();
		Report(TEXT("Recompute (16 modules / 8 movable)"), Stats);
		TestTrue(*FString::Printf(TEXT("recompute avg %.3f ms <= 2 ms"), Stats.AvgMs), Stats.AvgMs <= 2.0);
	});

	// (2) Layout 検証（端末のプレビュー。目標は再計算と同じ 2ms 以下）
	It(TEXT("PreviewUnder2ms"), [this]()
	{
		FStats Stats;
		for (int32 Index = 0; Index < 100; ++Index)
		{
			const double Start = FPlatformTime::Seconds();
			const FFloorValidationResult Result = Manager->PreviewLayout(Up);
			Stats.Add((FPlatformTime::Seconds() - Start) * 1000.0);
			TestTrue(TEXT("valid"), Result.IsExecutable());
		}
		Stats.Finish();
		Report(TEXT("PreviewLayout (8 moves)"), Stats);
		TestTrue(*FString::Printf(TEXT("preview avg %.3f ms <= 2 ms"), Stats.AvgMs), Stats.AvgMs <= 2.0);
	});

	// (3) 8 個同時移動中のフレーム（目標 60fps 維持 = 1 フレーム 16.6ms 以下）。往復 3 回
	It(TEXT("MovingFramesKeep60fps"), [this]()
	{
		constexpr float Step = 1.f / 60.f;
		FStats Stats;
		for (int32 Round = 0; Round < 6; ++Round)
		{
			const UFloorLayoutData* Layout = (Round % 2 == 0) ? Up : Down;
			if (!TestTrue(TEXT("started"), Manager->RequestApplyLayout(Layout).IsExecutable()))
			{
				return;
			}
			int32 Frames = 0;
			while (Manager->IsStructureChanging() && Frames < 60 * 20)
			{
				const double Start = FPlatformTime::Seconds();
				TestWorld->Tick(Step, Step);
				Stats.Add((FPlatformTime::Seconds() - Start) * 1000.0);
				++Frames;
			}
			TestFalse(TEXT("finished"), Manager->IsStructureChanging());
			TestEqual(TEXT("layout"), Manager->GetCurrentLayoutId(), Layout->LayoutId);
		}
		Stats.Finish();
		Report(TEXT("World tick while 8 modules move"), Stats);
		TestTrue(*FString::Printf(TEXT("moving frame avg %.3f ms <= 16.6 ms"), Stats.AvgMs), Stats.AvgMs <= 1000.0 / 60.0);
		TestTrue(TEXT("reconnected after down"), Manager->IsModuleReachable(FixedId(0), MovableId(Columns - 1)));
	});
}
