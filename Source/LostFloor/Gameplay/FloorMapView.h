// LOST FLOOR - 構造マップの表示モデル（投影・階層フィルタ・探索状態・凡例の線種）
// 参照仕様: LF-UI-002/003/004/005/007/012/013/014, LF-SCN-001、05_仕様確認事項 Q-23（Slate の立体投影）
// ワールドに依存しない。SFloorStructureMap が描き、自動テストが直接検証する。

#pragma once

#include "CoreMinimal.h"
#include "Structure/FloorMapTypes.h"
#include "Gameplay/FloorExplorationSubsystem.h"

/** 階層の強調（LF-UI-013） */
enum class EFloorMapEmphasis : uint8
{
	/** 全階層表示中、または選択階層 */
	Normal,
	/** 選択外の階層（半透明） */
	Faded,
	/** 選択外の階層（分離表示で非表示） */
	Hidden,
};

/** 線種（色に頼らない区別, LF-UI-005 / LF-UI-014） */
enum class EFloorMapLineStyle : uint8
{
	/** 物理接続のみ分かっている（スキャン前）: 細い実線 */
	PhysicalOnly,
	/** 通行可能: 太い実線 */
	Solid,
	/** 扉閉鎖・権限不足: 破線 */
	Dashed,
	/** 電力不足: 点線 */
	Dotted,
};

/** 接続の上に重ねるアイコン（LF-UI-005 / LF-UI-007 / LF-UI-014） */
enum class EFloorMapIcon : uint8
{
	None,
	/** 片方向（矢印） */
	Arrow,
	/** 扉閉鎖（横棒） */
	Bar,
	/** 電力不足（稲妻） */
	Power,
	/** 権限不足・構造固定（錠） */
	Lock,
	/** 未接続（×） */
	Cut,
};

/** 探索状態の表示（LF-UI-003 / LF-UI-014） */
enum class EFloorMapKnowledge : uint8
{
	/** 進入済み: 輪郭と名前だけ */
	Entered,
	/** スキャン済み: 塗りと詳細 */
	Scanned,
};

/** 表示するモジュール。未発見のモジュールは含めない（LF-SCN-001） */
struct LOSTFLOOR_API FFloorMapViewModule
{
	FName ModuleId;
	int32 Floor = 0;
	TArray<FIntVector> Cells;
	EFloorMapKnowledge Knowledge = EFloorMapKnowledge::Entered;
	EFloorMapEmphasis Emphasis = EFloorMapEmphasis::Normal;
	/** スキャン済みのときだけ分かる */
	bool bMovable = false;
	bool bAnchored = false;
	/** プレビューで動く（LF-UI-006） */
	bool bMoves = false;
	/** プレイヤーがいる */
	bool bPlayerHere = false;
};

/** 表示する接続（両端とも発見済み、または片側がスキャン済み） */
struct LOSTFLOOR_API FFloorMapViewLink
{
	FName ModuleA;
	FName ModuleB;
	FVector Location = FVector::ZeroVector;
	int32 Floor = 0;
	EFloorMapLineStyle Style = EFloorMapLineStyle::PhysicalOnly;
	EFloorMapIcon Icon = EFloorMapIcon::None;
	EFloorMapEmphasis Emphasis = EFloorMapEmphasis::Normal;
	/** 片方向のとき A→B に通れるなら true */
	bool bForwardAToB = true;
	/** B が未発見（A のスキャンで接続口の状態だけ分かっている）。A 側から接続口までを描く */
	bool bOtherEndUnknown = false;
};

/** 未接続の接続口（スキャン済みモジュールのもの） */
struct LOSTFLOOR_API FFloorMapViewOpenEnd
{
	FName ModuleId;
	FName ConnectorId;
	FVector Location = FVector::ZeroVector;
	int32 Floor = 0;
	EFloorMapEmphasis Emphasis = EFloorMapEmphasis::Normal;
};

struct LOSTFLOOR_API FFloorMapViewScene
{
	FFloorGridSpec Grid;
	TArray<FFloorMapViewModule> Modules;
	TArray<FFloorMapViewLink> Links;
	TArray<FFloorMapViewOpenEnd> OpenEnds;
	/** 表示対象に含まれる階層（昇順） */
	TArray<int32> Floors;
	/** プレイヤーの位置（いれば） */
	TOptional<FVector> PlayerLocation;

	const FFloorMapViewModule* FindModule(FName ModuleId) const
	{
		return Modules.FindByPredicate([ModuleId](const FFloorMapViewModule& M) { return M.ModuleId == ModuleId; });
	}
};

/** 表示の選択（階層・分離表示） */
struct LOSTFLOOR_API FFloorMapFilter
{
	/** INDEX_NONE = 全階層 */
	int32 SelectedFloor = INDEX_NONE;
	/** 選択外の階層を隠す（false なら半透明, LF-UI-013） */
	bool bHideOtherFloors = false;
	/** 探索状態を無視して全部見せる（端末プレビュー・デバッグ用） */
	bool bRevealAll = false;
	/** プレイヤーのいるモジュール */
	FName PlayerModule;

	EFloorMapEmphasis EmphasisOf(int32 Floor) const
	{
		if (SelectedFloor == INDEX_NONE || Floor == SelectedFloor)
		{
			return EFloorMapEmphasis::Normal;
		}
		return bHideOtherFloors ? EFloorMapEmphasis::Hidden : EFloorMapEmphasis::Faded;
	}
};

/** 立体投影のカメラ（LF-UI-002 / LF-UI-012） */
struct LOSTFLOOR_API FFloorMapCamera
{
	/** 水平回転（度）。0 = 北（+Y）が画面上、+90 = 東が画面上（時計回り） */
	float Yaw = 0.f;
	/** 見下ろし角（度）。90 = 真上 */
	float Pitch = 55.f;
	/** 注視点（ワールド cm） */
	FVector Focus = FVector::ZeroVector;
	/** 1 = 基本倍率 */
	float Zoom = 1.f;
	/** 基本倍率（px / cm） */
	float BaseScale = 0.3f;
	/** 分離表示で選択階層の上下を広げる量（cm） */
	float FloorSeparation = 0.f;
	int32 SeparationPivotFloor = 0;
	float VerticalSlotPitch = 450.f;

	static constexpr float MinPitch = 20.f;
	static constexpr float MaxPitch = 90.f;
	static constexpr float MinZoom = 0.25f;
	static constexpr float MaxZoom = 4.f;

	/** ワールド座標 → 画面座標（ViewSize の中心が Focus）。OutDepth は大きいほど手前 */
	FVector2D Project(const FVector& World, const FVector2D& ViewSize, float* OutDepth = nullptr) const;

	/** 画面上の移動量 → 注視点の移動（地面に沿って, 回転を考慮） */
	void PanByScreen(const FVector2D& ScreenDelta);
	void Rotate(float DeltaYaw, float DeltaPitch);
	void ZoomBy(float Factor);
	/** 北向きリセット（LF-UI-012: R）。注視点とズームは保つ */
	void ResetNorth();

	/** シーン群の全セルが ViewSize に収まるよう注視点とズームを合わせる（端末プレビュー用） */
	void FitToScenes(TArrayView<const FFloorMapViewScene* const> Scenes, const FVector2D& ViewSize, float Margin = 0.85f);

	float GetScale() const { return BaseScale * Zoom; }
};

class LOSTFLOOR_API FFloorMapPresenter
{
public:
	/** マップ状態と探索状態から表示モデルを作る */
	static FFloorMapViewScene Build(const FFloorMapState& State, TFunctionRef<FFloorModuleDiscovery(FName)> Discovery, const FFloorMapFilter& Filter);

	/** 接続状態 → 線種とアイコン */
	static void StyleOf(EFloorLinkState State, EFloorMapLineStyle& OutStyle, EFloorMapIcon& OutIcon);

	/** 次の階層（Delta=+1 上 / −1 下）。全階層 → 最下階 → … → 最上階 → 全階層 と巡回する */
	static int32 CycleFloor(const TArray<int32>& Floors, int32 Current, int32 Delta);
};
