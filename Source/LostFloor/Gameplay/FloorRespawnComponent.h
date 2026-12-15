// LOST FLOOR - 重大失敗（落下）からのチェックポイント復帰（Phase 2 / P2-07）
// 参照仕様: GR-09 / LF-PLY-009 / LF-PLY-011（HP なし、重大失敗はチェックポイント復帰、復帰直後に約1.5秒の安全時間）、
//           GR-14（構造・電力・扉・アンカーをスナップショットへ戻し、永続の記録は残す）、LF-HZD-006 / LF-HZD-010
// PlayerController に付ける。最初の Tick でプレイヤーの開始位置を開始チェックポイントとして記録する。

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Structure/FloorTypes.h"
#include "FloorRespawnComponent.generated.h"

class AFloorCheckpoint;
class AFloorStructureManager;

/** 重大失敗の種類（LF-HZD-010）。捕獲は敵の実装（Phase 4）で使う */
UENUM(BlueprintType)
enum class EFloorFailureKind : uint8
{
	Fall,
	Capture,
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnFloorReturnedToCheckpoint, EFloorFailureKind, Kind);

UCLASS(ClassGroup = (LostFloor), meta = (BlueprintSpawnableComponent))
class LOSTFLOOR_API UFloorRespawnComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UFloorRespawnComponent();

	/** 最後に立っていた高さからこれだけ落ちたら落下（cm）。プレイテストで調整 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Respawn", meta = (ClampMin = "0"))
	float FallDistanceLimit = 900.f;

	/** 復帰直後の安全時間（秒, LF-PLY-011）。この間は失敗を判定しない */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Respawn", meta = (ClampMin = "0"))
	float SafeTime = 1.5f;

	UPROPERTY(BlueprintAssignable, Category = "Respawn")
	FOnFloorReturnedToCheckpoint OnReturnedToCheckpoint;

	/** 重大失敗を報告する。安全時間中・チェックポイント未記録なら無視して false（LF-PLY-011） */
	UFUNCTION(BlueprintCallable, Category = "Respawn")
	bool ReportFailure(EFloorFailureKind Kind);

	/** チェックポイントを記録する（位置 + 全区画のスナップショット）。構造変更中は記録できず false */
	UFUNCTION(BlueprintCallable, Category = "Respawn")
	bool ActivateCheckpoint(AFloorCheckpoint* Checkpoint);

	/** 今の位置を開始チェックポイントとして記録する（最初の Tick で自動） */
	bool CaptureStartCheckpoint();

	UFUNCTION(BlueprintPure, Category = "Respawn")
	bool HasCheckpoint() const { return bHasCheckpoint; }

	UFUNCTION(BlueprintPure, Category = "Respawn")
	FName GetCheckpointId() const { return CheckpointId; }

	UFUNCTION(BlueprintPure, Category = "Respawn")
	bool IsInSafeTime() const { return SafeRemaining > 0.f; }
	float GetSafeRemaining() const { return SafeRemaining; }

	const FTransform& GetRespawnTransform() const { return RespawnTransform; }

	/** 記録中のチェックポイントのスナップショット（セーブ用, LF-SAV-011） */
	void GetCheckpointSnapshots(TArray<FFloorZoneSnapshot>& Out) const;

	/**
	 * セーブから読んだチェックポイントを記録し、そこへ戻す（ロード, P3-03）。区画は ZoneId で対応付ける。
	 * 「チェックポイントに戻りました」の表示と OnReturnedToCheckpoint は出さない。対応する区画が無いスナップショットがあれば false
	 */
	bool LoadCheckpoint(FName Id, const FTransform& Transform, const TArray<FFloorZoneSnapshot>& Zones);

	/** 完了した自動イベントの Layout を、記録中のチェックポイントのその区画に含める（05 Q-31: 落下復帰でイベント前に戻さない） */
	void ApplyLayoutToCheckpoint(FName ZoneId, const class UFloorLayoutData* Layout);

	/**
	 * 緊急復帰（ポーズメニュー, LF-SAV-013）。今いるパズル区画（区画外なら最後にいた区画）を開始状態へ戻し（端末の初期化と同じ, LF-SAV-012）、
	 * 区画の入口へ移す。記録・探索・権限は残る（LF-TST-028）。構造変更中・区画が分からないときは false。確認は呼び出し側（UI）で行う
	 */
	UFUNCTION(BlueprintCallable, Category = "Respawn")
	bool EmergencyReturn();

	UFUNCTION(BlueprintPure, Category = "Respawn")
	bool CanEmergencyReturn() const;

	/** 今いる（区画外なら最後にいた）パズル区画 */
	AFloorStructureManager* GetCurrentZoneManager() const;

	/** 構造変更中で戻せなかったスナップショットがある */
	bool HasPendingRestore() const { return PendingRestore.Num() > 0; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	void ReturnToCheckpoint(EFloorFailureKind Kind);
	/** スナップショットの復元と自キャラの移動（復帰とロードで共通） */
	void RestoreAndTeleport();
	void TryRestorePending();
	bool AnyStructureChanging() const;
	bool CaptureAt(const FTransform& Transform, FName Id);
	APawn* GetPawn() const;
	float GetFootZ(const APawn* Pawn) const;

	bool bHasCheckpoint = false;
	FName CheckpointId;
	FTransform RespawnTransform;
	float CheckpointFallLimitZ = 0.f;
	bool bCheckpointOverridesFallLimit = false;
	float LastGroundedZ = 0.f;
	float SafeRemaining = 0.f;

	TMap<TWeakObjectPtr<AFloorStructureManager>, FFloorZoneSnapshot> Snapshots;
	TMap<TWeakObjectPtr<AFloorStructureManager>, FFloorZoneSnapshot> PendingRestore;
	TWeakObjectPtr<AFloorStructureManager> LastZone;
	/** 今いる区画を探して LastZone を更新する */
	void UpdateCurrentZone();
};
