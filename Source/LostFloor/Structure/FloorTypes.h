// LOST FLOOR - 構造システム共通型
// 参照仕様: 05_モジュール仕様 / 06_接続判定 / 07_構造パターン

#pragma once

#include "CoreMinimal.h"
#include "FloorTypes.generated.h"

DECLARE_LOG_CATEGORY_EXTERN(LogFloorStructure, Log, All);

/** モジュール稼働状態 (LF-MOD-007)。状態遷移は AFloorStructureManager 経由で行う。 */
UENUM(BlueprintType)
enum class EFloorModuleState : uint8
{
	Normal,
	Moving,
	Locked,
	Disabled
};

/** 接続口の通行方向 (LF-CON-007) */
UENUM(BlueprintType)
enum class EFloorTraversalDirection : uint8
{
	Bidirectional,
	OutgoingOnly,
	IncomingOnly
};

/** 論理スロット規約（決定書 §6）: +X=東, +Y=北, +Z=上。ピボットは占有セルの床面中心 */
namespace FloorGrid
{
	/** フットプリント（ピボット基準の相対セル）を Yaw ステップ分回転してワールドセルへ変換する */
	inline FIntVector RotateCell(const FIntVector& Cell, int32 YawSteps)
	{
		switch (((YawSteps % 4) + 4) % 4)
		{
		case 1:  return FIntVector(-Cell.Y, Cell.X, Cell.Z);
		case 2:  return FIntVector(-Cell.X, -Cell.Y, Cell.Z);
		case 3:  return FIntVector(Cell.Y, -Cell.X, Cell.Z);
		default: return Cell;
		}
	}
}

/** プレビュー結果の分類 (LF-LAY-015) */
UENUM(BlueprintType)
enum class EFloorPreviewResult : uint8
{
	Executable,
	NotExecutable,
	ConnectedButLocked,
	DestinationUnreachable
};

/** 構造変更の拒否理由 (LF-LAY-007 / LF-TST-016) */
UENUM(BlueprintType)
enum class EFloorRejectReason : uint8
{
	None,
	AlreadyMoving,
	NoPermission,
	NoPower,
	PlayerOccupied,
	BoundaryOccupied,
	NonTransportableOccupant,
	FinalPlacementOverlap,
	SweptVolumeCollision,
	AnchorConflict,
	InvalidData
};

/** Layout Data 内の1モジュール分の配置 (LF-LAY-003 / LF-TEC-019) */
USTRUCT(BlueprintType)
struct FFloorModulePlacement
{
	GENERATED_BODY()

	/** 対象モジュールID (LF-MOD-001) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layout")
	FName ModuleId;

	/** 目標スロット座標（論理スロット単位, GR-12） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layout")
	FIntVector TargetSlot = FIntVector::ZeroValue;

	/** 目標Yaw（90度単位のステップ数, LF-MOD-005） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layout", meta = (ClampMin = "0", ClampMax = "3"))
	int32 TargetYawSteps = 0;

	/** 移動フェーズ。同一フェーズ内で掃引領域が交差してはならない (LF-MOD-010) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layout|Move")
	int32 MovePhase = 0;

	/**
	 * 移動軌道Waypoint（論理スロット座標。開始・終点は含めない）。
	 * 各区間は軸平行であること（決定書 §5）。空なら開始→終点の直線。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layout|Move")
	TArray<FIntVector> WaypointSlots;

	/** 移動所要時間の上書き（秒）。0以下なら Manager の DefaultMoveSpeed から算出 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layout|Move", meta = (ClampMin = "0"))
	float MoveDurationOverride = 0.f;
};

/** 構造変更の検証結果 */
USTRUCT(BlueprintType)
struct FFloorValidationResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Validation")
	EFloorPreviewResult Result = EFloorPreviewResult::NotExecutable;

	UPROPERTY(BlueprintReadOnly, Category = "Validation")
	TArray<EFloorRejectReason> Reasons;

	/** 問題のあったモジュールID（UI・診断ログ用） */
	UPROPERTY(BlueprintReadOnly, Category = "Validation")
	TArray<FName> OffendingModules;

	/** 変更後に物理的にも繋がらない必須目的地（DestinationUnreachable の理由, LF-LAY-006） */
	UPROPERTY(BlueprintReadOnly, Category = "Validation")
	TArray<FName> UnreachableDestinations;

	/** 物理的には繋がるが意図的ロック（電力・権限）で通れない必須目的地（ConnectedButLocked の理由） */
	UPROPERTY(BlueprintReadOnly, Category = "Validation")
	TArray<FName> LockedDestinations;

	/** 孤立許可に無いのに孤立するモジュール（警告のみ, LF-CON-012） */
	UPROPERTY(BlueprintReadOnly, Category = "Validation")
	TArray<FName> IsolatedModules;

	/** NotExecutable 以外は実行可（DestinationUnreachable は警告付きで実行可, 決定書 §2.3） */
	bool IsExecutable() const { return Result != EFloorPreviewResult::NotExecutable; }
};

/** モジュール1つの安定配置 */
USTRUCT(BlueprintType)
struct FFloorModuleSnapshot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Snapshot")
	FIntVector Slot = FIntVector::ZeroValue;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Snapshot")
	int32 YawSteps = 0;
};

/**
 * 区画の安定状態（技術設計書 §9, LF-SAV-003 / LF-SAV-011）。演出途中の中間Transformは含めない。
 * パズル初期化・ロールバック・チェックポイント（Phase 2-3）で共通に使う。
 */
USTRUCT(BlueprintType)
struct FFloorZoneSnapshot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Snapshot")
	FName ZoneId;

	/** 最後に適用した Layout（初期状態は None） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Snapshot")
	FName LayoutId;

	/** 全モジュールのスロット・Yaw */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Snapshot")
	TMap<FName, FFloorModuleSnapshot> Modules;

	/** 電源・スイッチの ON/OFF（NodeId → On） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Snapshot")
	TMap<FName, bool> PowerSwitches;

	/** 扉の状態（DoorId → EFloorDoorState の値） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Snapshot")
	TMap<FName, uint8> Doors;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Snapshot")
	TArray<FName> AnchoredModules;

	bool IsValid() const { return !ZoneId.IsNone() && Modules.Num() > 0; }
};
