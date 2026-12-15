// LOST FLOOR - パズル解法の自動検証（P3-02）
// 参照仕様: LF-TST-018（意図した解法でクリアでき、誤操作から復帰できる＝詰みなし）、LF-LAY-015、LF-SAV-012
// ワールドに依存しない素のC++クラス。区画の「配置 × 電源/スイッチ × 扉 × プレイヤーのいるモジュール」を全探索する。
//
// プレイヤーの操作（1 手）:
//   - 構造制御端末で Layout を実行（端末のあるモジュールへ歩いて行ける ∧ 端末のモジュールが動かない ∧ 配置検証に合格）
//   - 構造制御端末で「パズルを初期化」（開始状態へ戻る）
//   - 電源端末で電源/スイッチを切り替える（端末のあるモジュールへ歩いて行ける）
// 歩行は 0 手として数える（通行グラフで到達できるモジュールへ移る）。
// 判定は区画の接続・電力・扉の計算（FFloorZoneSimulator）と配置検証（FFloorPlacementValidator）をそのまま使う。

#pragma once

#include "CoreMinimal.h"
#include "Structure/FloorPlacementValidator.h"
#include "Structure/FloorZoneSimulator.h"
#include "Structure/FloorOccupancy.h"

/** 構造制御端末（置かれたモジュールと、選べる Layout） */
struct LOSTFLOOR_API FFloorPuzzleStructureControl
{
	FName ModuleId;
	/** 選べる Layout の ID（FFloorPuzzleModel::Layouts の LayoutId） */
	TArray<FName> LayoutIds;
	bool bAllowReset = true;
};

/** 電源端末（置かれたモジュールと、切り替えるノード） */
struct LOSTFLOOR_API FFloorPuzzlePowerControl
{
	FName ModuleId;
	FName NodeId;
	/** ON にしかできない（AFloorPowerTerminal::bOneWay） */
	bool bOneWay = false;
};

struct LOSTFLOOR_API FFloorPuzzleLayout
{
	FName LayoutId;
	TArray<FFloorModulePlacement> Placements;
};

/** 区画の解法検証の入力 */
struct LOSTFLOOR_API FFloorPuzzleModel
{
	FName ZoneId;
	/** 開始時の配置（CurrentSlot / CurrentYawSteps が開始状態）。固定中は扱わない（AREA01 は固定なし） */
	TArray<FFloorModulePlacementDesc> Modules;
	/** 開始配置での接続口・電力ノード・扉（ワールド座標）。電源/スイッチの bOn と扉の State が開始状態 */
	FFloorZoneSimInput StartInput;
	FFloorGridSpec Grid;
	TArray<FFloorPuzzleLayout> Layouts;
	TArray<FFloorPuzzleStructureControl> StructureControls;
	TArray<FFloorPuzzlePowerControl> PowerControls;
	/** プレイヤーの開始モジュール */
	FName StartModule;
	/** 到達すればクリアのモジュール */
	FName GoalModule;
};

/** 1 手（歩行を除く） */
struct LOSTFLOOR_API FFloorPuzzleStep
{
	enum class EKind : uint8 { ApplyLayout, ResetPuzzle, SetPower };
	EKind Kind = EKind::ApplyLayout;
	/** ApplyLayout: LayoutId / SetPower: NodeId */
	FName Id;
	/** SetPower: 操作後の ON/OFF */
	bool bOn = false;
	/** 操作した端末のモジュール */
	FName AtModule;

	FString ToString() const;
};

struct LOSTFLOOR_API FFloorPuzzleSolveResult
{
	/** 開始状態からクリアできるか */
	bool bSolvable = false;
	/** 最短の手順（歩行を除く手数が最小） */
	TArray<FFloorPuzzleStep> Solution;
	/** 開始状態から到達できた状態の数 */
	int32 StateCount = 0;
	/** 状態数の上限に達して探索を打ち切ったか */
	bool bTruncated = false;
	/** 詰み状態: 開始状態から到達できるが、そこからはもうクリアできない状態の説明（LF-TST-018）。解けない区画では空 */
	TArray<FString> DeadEnds;
	/** 詰み状態に入る最短の手順の例（DeadEnds[0] への手順。歩行も含めて文字列で） */
	TArray<FString> DeadEndPathExample;

	bool IsSound() const { return bSolvable && DeadEnds.Num() == 0 && !bTruncated; }
	FString Summary() const;
};

class LOSTFLOOR_API FFloorPuzzleSolver
{
public:
	static constexpr int32 DefaultMaxStates = 100000;

	static FFloorPuzzleSolveResult Solve(const FFloorPuzzleModel& Model, int32 MaxStates = DefaultMaxStates);
};
