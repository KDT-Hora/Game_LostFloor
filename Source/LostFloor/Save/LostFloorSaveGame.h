// LOST FLOOR - セーブデータ（P3-03）
// 参照仕様: LF-SAV-002（保存対象）、LF-SAV-003 / 011（安定した構造状態・チェックポイントのスナップショット）、
//           LF-SAV-005（イベント履歴）、LF-SAV-010（データバージョン）、LF-SAV-014（永続収集と一時パズル状態を分ける）、05 Q-29
//
// 保存するのは「最新チェックポイントのスナップショット」と「現在の永続情報」。
// ロードはチェックポイント復帰と同じ状態になる（構造・電力・扉はチェックポイント時点、記録・探索は最新, LF-SAV-014）。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Structure/FloorTypes.h"
#include "Gameplay/FloorExplorationSubsystem.h"
#include "LostFloorSaveGame.generated.h"

/** チェックポイントへ戻しても消えない進行情報（LF-SAV-014） */
USTRUCT(BlueprintType)
struct LOSTFLOOR_API FFloorPersistentProgress
{
	GENERATED_BODY()

	/** 主要進行フラグ（例: A01_P02_Cleared, A01_Cleared） */
	UPROPERTY(BlueprintReadOnly, Category = "Save")
	TArray<FName> Flags;

	/** アクセス権限の段階（LF-SCN-007） */
	UPROPERTY(BlueprintReadOnly, Category = "Save")
	int32 AccessLevel = 0;

	/** 装備強化（LF-SCN-010） */
	UPROPERTY(BlueprintReadOnly, Category = "Save")
	TArray<FName> Upgrades;

	/** 取得済みの記録（LF-CNT-012） */
	UPROPERTY(BlueprintReadOnly, Category = "Save")
	TArray<FName> Records;

	/** 完了した 1 回だけの自動イベント（LF-SAV-005 / LF-AUT-009） */
	UPROPERTY(BlueprintReadOnly, Category = "Save")
	TArray<FName> CompletedEvents;
};

UCLASS()
class LOSTFLOOR_API ULostFloorSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	/** データ形式の版。形式を変えたら上げ、古い版の読み替えを P3-04 の検証に足す（LF-SAV-010） */
	static constexpr int32 CurrentDataVersion = 1;

	UPROPERTY()
	int32 DataVersion = CurrentDataVersion;

	/** 準拠する仕様書の版 */
	UPROPERTY()
	FString SpecVersion = TEXT("ver3");

	UPROPERTY()
	FDateTime SavedAt;

	/** レベルのパッケージ名（例: /Game/Maps/Lvl_A01_Maintenance） */
	UPROPERTY()
	FString MapName;

	/** エリア（例: AREA01）。スロット一覧の表示用 */
	UPROPERTY()
	FName AreaId;

	UPROPERTY()
	FName CheckpointId;

	/** 復帰位置（足元） */
	UPROPERTY()
	FTransform CheckpointTransform;

	UPROPERTY()
	FFloorPersistentProgress Progress;

	/** 探索状態（進入済み・スキャン済み）。永続（REV-017） */
	UPROPERTY()
	TMap<FName, FFloorModuleDiscovery> Exploration;

	/** チェックポイント時点の各区画のスナップショット（LF-SAV-011） */
	UPROPERTY()
	TArray<FFloorZoneSnapshot> Zones;

	/** 累計プレイ時間（秒） */
	UPROPERTY()
	float PlaySeconds = 0.f;
};
