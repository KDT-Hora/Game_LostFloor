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

	/** 移動軌道Waypoint（ワールド相対の論理スロット座標） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layout|Move")
	TArray<FIntVector> WaypointSlots;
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

	bool IsExecutable() const { return Result == EFloorPreviewResult::Executable || Result == EFloorPreviewResult::ConnectedButLocked; }
};
