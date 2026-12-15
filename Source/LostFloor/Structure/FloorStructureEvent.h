// LOST FLOOR - 自動構造変更（基本, P3-05）
// 参照仕様: LF-AUT-001（イベント駆動）、002（予兆）、003 / 013（占有・境界の確認）、004（延期と理由表示・1 回だけ再評価）、
//           005（安全地点への誘導が成立しなければ保留）、006（手動と同じ検証）、008（停止できないが回避できる）、
//           009（発生履歴）、011（固定競合は Pending・自動解除しない）、LF-UI-009、05 Q-27 / Q-31、08 §2.3 / §6.3 / §9.3
// 対象外（Phase 4）: 優先順位、敵の移送（LF-AUT-012）、段階演出（LF-AUT-007）
//
// 状態: Idle →(トリガー) Warning →(予兆の時間が経過) 実行判定 → Running → Completed
//                                                      └ 条件不成立 → Deferred / Pending（固定競合）→ 成立したら 1 回だけ実行
// 構造の変更は AFloorStructureManager::RequestApplyLayout 経由のみ（LF-TEC-002）。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FloorStructureEvent.generated.h"

class AFloorStructureManager;
class UFloorLayoutData;

UENUM(BlueprintType)
enum class EFloorEventTrigger : uint8
{
	/** Trigger() を呼ぶ（設備起動 AFloorEventDevice・BP・目的達成） */
	Manual,
	/** プレイヤーが TriggerModule に入る */
	EnterModule,
};

UENUM(BlueprintType)
enum class EFloorEventState : uint8
{
	Idle,
	/** 予兆中（LF-AUT-002） */
	Warning,
	/** 安全条件が成立せず延期中（LF-AUT-004） */
	Deferred,
	/** 固定中モジュールを動かすため保留中。固定の解除を待つ（LF-AUT-011） */
	Pending,
	Running,
	Completed,
};

UENUM(BlueprintType)
enum class EFloorEventBlockReason : uint8
{
	None,
	/** 移動するモジュールの中にいる（LF-AUT-003） */
	PlayerOnMovingModule,
	/** 接続口の境界安全領域にいる（LF-AUT-013） */
	PlayerAtBoundary,
	/** 変更後に孤立する区画にいる（08 §9.3 UnsafeModules, LF-AUT-005） */
	PlayerInUnsafeModule,
	/** 固定中のモジュールを動かす（LF-AUT-011） */
	AnchorConflict,
	/** 別の構造変更が進行中 */
	StructureBusy,
	/** 配置検証に通らない・失敗してロールバックした */
	Invalid,
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnFloorEventStateChanged, AFloorStructureEvent*, Event, EFloorEventState, NewState);

UCLASS(Blueprintable)
class LOSTFLOOR_API AFloorStructureEvent : public AActor
{
	GENERATED_BODY()

public:
	AFloorStructureEvent();

	/** 発生履歴に残す ID（LF-AUT-009）。例: EV_A01_P04_EXIT_LINK */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event")
	FName EventId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event")
	FName ZoneId;

	/** 適用する Layout（事前定義, LF-AUT-006）。端末には出さない */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event")
	TObjectPtr<UFloorLayoutData> Layout;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event")
	EFloorEventTrigger TriggerType = EFloorEventTrigger::Manual;

	/** EnterModule のとき、入ったら発生するモジュール */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event", meta = (EditCondition = "TriggerType == EFloorEventTrigger::EnterModule"))
	FName TriggerModule;

	/** 予兆の秒数（LF-AUT-002: イベントごとに調整） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event", meta = (ClampMin = "0"))
	float WarningSeconds = 4.f;

	/** 変更後に孤立するなど、プレイヤーがいてはいけないモジュール（移動するモジュールは自動で含む） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event")
	TArray<FName> UnsafeModules;

	/** 予兆の文（String Table, LF-UI-009）。例: 「移送区画が北へ移動します」 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event")
	FText WarningText;

	/** 発生（予兆の開始）で立てる進行フラグ（目的文の切り替え用）。None なら立てない */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event")
	FName TriggeredFlag;

	/** 完了で立てる進行フラグ（目的文・チェックポイントの条件, 08 §2.3 / §6.3） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event")
	FName CompletedFlag;

	/** 完了したときに出す文（String Table。例: MSG_A01_CommLost） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event")
	FText CompletedMessage;

	/** 延期・保留中に条件を確かめ直す間隔（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event", meta = (ClampMin = "0.01"))
	float ReevaluateInterval = 0.25f;

	/** 状態が変わった（BP: 警告灯・音などの演出） */
	UPROPERTY(BlueprintAssignable, Category = "Event")
	FOnFloorEventStateChanged OnEventStateChanged;

	/** 発生させる。Idle のときだけ受け付け、予兆を始めて true */
	UFUNCTION(BlueprintCallable, Category = "Event")
	bool Trigger();

	UFUNCTION(BlueprintPure, Category = "Event")
	EFloorEventState GetState() const { return State; }

	UFUNCTION(BlueprintPure, Category = "Event")
	EFloorEventBlockReason GetBlockReason() const { return BlockReason; }

	UFUNCTION(BlueprintPure, Category = "Event")
	float GetWarningRemaining() const { return WarningRemaining; }

	/** 今の状態で実行を妨げる理由（None なら実行できる） */
	EFloorEventBlockReason EvaluateBlockReason() const;

	/**
	 * 発生履歴（セーブ）に完了とあれば Completed にし、区画の開始状態へ Layout を含める（ロード時, LF-SAV-005 / Q-31）。
	 * 構造そのものはセーブのスナップショットで戻る。完了扱いにしたら true
	 */
	bool SyncFromHistory();

	/** HUD に出す文（予兆・延期・保留のとき） */
	FText GetHudText() const;

	/** HUD に出すべきイベント（予兆・延期・保留中のもの）。無ければ nullptr */
	static AFloorStructureEvent* FindDisplayed(const UWorld* World);

	AFloorStructureManager* GetManager() const;

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

	void SetState(EFloorEventState NewState);
	/** 実行を試みる。始まれば Running、だめなら Deferred / Pending */
	void TryExecute();
	void Complete();

	UFUNCTION()
	void HandleLayoutApplied(const UFloorLayoutData* AppliedLayout);

	UFUNCTION()
	void HandleRolledBack(const UFloorLayoutData* RolledBackLayout);

	/** パズル初期化・緊急復帰（LF-SAV-012 / 013）: 未完了なら待機に戻す（進入トリガーは入り直せば再び発生） */
	void HandlePuzzleReset();

	EFloorEventState State = EFloorEventState::Idle;
	EFloorEventBlockReason BlockReason = EFloorEventBlockReason::None;
	float WarningRemaining = 0.f;
	float ReevaluateElapsed = 0.f;
	bool bBound = false;

	mutable TWeakObjectPtr<AFloorStructureManager> CachedManager;
};
