// LOST FLOOR - 構造管理マネージャ
// 参照仕様: LF-TEC-002 / 07_構造パターン / 08_構造固定 / 23_移動安全・占有

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Structure/FloorTypes.h"
#include "Structure/FloorZoneSimulator.h"
#include "Facility/FloorDoorTypes.h"
#include "Structure/FloorPlacementValidator.h"
#include "Structure/FloorMapTypes.h"
#include "FloorStructureManager.generated.h"

class AFloorModule;

/** 接続口の識別子（所有モジュールID, 接続口ID） */
using FFloorConnectorKey = TPair<FName, FName>;
class UFloorLayoutData;
class UFloorPowerNodeComponent;
class AFloorDoor;


DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnFloorLayoutApplied, const UFloorLayoutData*, Layout);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnFloorGraphsRecomputed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnFloorStructureChangeStarted, const UFloorLayoutData*, Layout);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnFloorStructureChangeRolledBack, const UFloorLayoutData*, Layout);

/** 構造変更トランザクションの段階（技術設計書 §3） */
UENUM(BlueprintType)
enum class EFloorChangeStep : uint8
{
	Idle,
	/** 対象接続口のシャッター閉鎖待ち (LF-DR-003) */
	ClosingShutters,
	/** MovePhase 順の補間移動 (LF-MOD-009/010) */
	Moving
};

/** 移動中に Physics を止めた小物 (LF-MOV-009) */
struct FFloorPausedProp
{
	TWeakObjectPtr<UPrimitiveComponent> Body;
	FVector LinearVelocity = FVector::ZeroVector;
	FVector AngularVelocity = FVector::ZeroVector;
};

/**
 * 構造変更の唯一の窓口 (LF-TEC-002)。パズル区画ごとに1つ配置する。
 * 検証（PreviewLayout）・トランザクション（RequestApplyLayout → Tick）・接続/電力/扉/通行の再計算を受け持つ。
 */
UCLASS(Blueprintable)
class LOSTFLOOR_API AFloorStructureManager : public AActor
{
	GENERATED_BODY()

public:
	AFloorStructureManager();

	/** 管理するパズル区画。同じ ZoneId の AFloorModule だけを登録する（決定書 §3） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Structure")
	FName ZoneId;

	/** 既定の移動速度 cm/s（仮値 200 = 1スロット2秒, 決定書 §5） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Structure|Move", meta = (ClampMin = "1"))
	float DefaultMoveSpeed = 200.f;

	/** 接続口の位置・高さ許容差 cm (LF-CON-003) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Structure|Connection", meta = (ClampMin = "0"))
	float ConnectorTolerance = 10.f;

	/** 境界安全領域：接続面から各側の距離 cm (LF-MOV-001) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Structure|Safety", meta = (ClampMin = "0"))
	float BoundarySafeDistance = 120.f;

	/** プレイヤーカプセル半径 cm（境界安全領域の横幅に加える, 決定書 §6） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Structure|Safety", meta = (ClampMin = "0"))
	float PlayerCapsuleRadius = 42.f;

	/** 水平スロット寸法 cm（ブロックアウト用仮値, A-01） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Structure|Grid")
	float HorizontalSlotSize = 400.f;

	/** 垂直ピッチ cm（ブロックアウト用仮値, A-01） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Structure|Grid")
	float VerticalSlotPitch = 450.f;

	/** スロット座標の原点 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Structure|Grid")
	FVector GridOrigin = FVector::ZeroVector;

	/** この区画で選択できるLayout (LF-LAY-004) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Structure")
	TArray<TObjectPtr<UFloorLayoutData>> AvailableLayouts;

	/** 区画の入口（緊急復帰の戻り先, LF-SAV-013）。固定モジュールを指定する。None なら最初に登録された固定モジュール */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Structure|Entrance")
	FName EntranceModule;

	/** 入口モジュールのピボット（床面中心）からの位置 cm と向き */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Structure|Entrance")
	FVector EntranceLocalOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Structure|Entrance")
	float EntranceYaw = 0.f;

	/** パズル初期化（端末・緊急復帰）が行われた。自動イベントは未完了なら待機に戻る */
	FSimpleMulticastDelegate OnPuzzleReset;

	/** 入口の足元位置と向き（ワールド）。入口が決められなければ false */
	bool GetEntranceTransform(FTransform& OutTransform) const;

	/** 同時固定数の上限（初期1, 強化で2, LF-ANC-004） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Structure|Anchor", meta = (ClampMin = "1", ClampMax = "2"))
	int32 MaxAnchorCount = 1;

	/** BeginPlay で ValidateZone を実行する（故意に不正な Layout を置くテストマップでは false） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Structure|Debug")
	bool bValidateOnBeginPlay = true;

	UPROPERTY(BlueprintAssignable, Category = "Structure")
	FOnFloorLayoutApplied OnLayoutApplied;

	/** 構造変更の開始（入力ロック開始, LF-MOV-014）。BP は演出の開始に使う */
	UPROPERTY(BlueprintAssignable, Category = "Structure")
	FOnFloorStructureChangeStarted OnStructureChangeStarted;

	/** 構造変更が失敗して旧配置へ戻した (LF-LAY-008) */
	UPROPERTY(BlueprintAssignable, Category = "Structure")
	FOnFloorStructureChangeRolledBack OnStructureChangeRolledBack;

	/** シャッター閉鎖を待つ最大秒数。超えたら失敗としてロールバックする */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Structure|Move", meta = (ClampMin = "0.1"))
	float ShutterTimeout = 5.f;

	/** 次の構造変更を移動途中で失敗させる（lf.Debug.FailNextMove, LF-TST-006） */
	bool bFailNextMove = false;

	/** 接続・電力・扉・通行を再計算した後（UI・デバッグ表示の更新用） */
	UPROPERTY(BlueprintAssignable, Category = "Structure")
	FOnFloorGraphsRecomputed OnGraphsRecomputed;

	/** プレイヤーのアクセス権限（権限ロック扉の判定, LF-DR-005）。Phase 1 は固定値 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Structure|Door", meta = (ClampMin = "0"))
	int32 PlayerAccessLevel = 0;

	/** 設定するとプレイヤー位置の代わりに使う（足元位置。自動テスト・デバッグ用） */
	TOptional<FVector> PlayerFootLocationOverride;

	UFUNCTION(BlueprintPure, Category = "Structure")
	AFloorModule* FindModule(FName ModuleId) const;

	UFUNCTION(BlueprintPure, Category = "Structure|Grid")
	FVector SlotToWorld(const FIntVector& Slot) const;

	/** ワールド位置を最寄りのスロットへ変換する */
	UFUNCTION(BlueprintPure, Category = "Structure|Grid")
	FIntVector WorldToSlot(const FVector& WorldLocation) const;

	/** モジュールの現在のスロットとYawステップ */
	void GetCurrentPlacement(const AFloorModule* Module, FIntVector& OutSlot, int32& OutYawSteps) const;

	/** Layout適用前の検証・プレビュー (LF-LAY-005〜007) */
	UFUNCTION(BlueprintCallable, Category = "Structure")
	FFloorValidationResult PreviewLayout(const UFloorLayoutData* Layout) const;

	/** Layoutを適用する。検証失敗時は何もしない (LF-LAY-008) */
	UFUNCTION(BlueprintCallable, Category = "Structure")
	FFloorValidationResult RequestApplyLayout(const UFloorLayoutData* Layout);

	/** 構造固定 (LF-ANC-004 / LF-ANC-006) */
	UFUNCTION(BlueprintCallable, Category = "Structure|Anchor")
	bool AnchorModule(FName ModuleId);

	UFUNCTION(BlueprintCallable, Category = "Structure|Anchor")
	bool ReleaseAnchor(FName ModuleId);

	UFUNCTION(BlueprintPure, Category = "Structure|Anchor")
	bool IsAnchored(FName ModuleId) const { return AnchoredModules.Contains(ModuleId); }

	UFUNCTION(BlueprintPure, Category = "Structure")
	bool IsStructureChanging() const { return bStructureChanging; }

	UFUNCTION(BlueprintPure, Category = "Structure")
	EFloorChangeStep GetChangeStep() const { return ChangeStep; }

	/** 最後に適用に成功した Layout（初期状態は None） */
	UFUNCTION(BlueprintPure, Category = "Structure")
	FName GetCurrentLayoutId() const { return CurrentLayoutId; }

	virtual void Tick(float DeltaSeconds) override;

	/** 変更中か、デバッグ描画が有効なときだけ Tick する */
	void UpdateTickEnabled();

	/** lf.Debug.* の描画（Shipping では何もしない, LF-DEV-007） */
	void DrawDebug() const;

	/** 現在の安定状態を取り出す（技術設計書 §9）。構造変更中は直前の安定状態ではなく無効値を返す */
	UFUNCTION(BlueprintCallable, Category = "Structure|Snapshot")
	FFloorZoneSnapshot CaptureSnapshot() const;

	/** 安定状態を復元する。構造変更中・区画違いは false。モジュールは補間せずに置き直す */
	UFUNCTION(BlueprintCallable, Category = "Structure|Snapshot")
	bool RestoreSnapshot(const FFloorZoneSnapshot& Snapshot);

	/** パズルを開始状態へ戻す（構造制御端末の「パズルを初期化」, LF-SAV-012） */
	UFUNCTION(BlueprintCallable, Category = "Structure|Snapshot")
	bool ResetPuzzle();

	/** BeginPlay 時に取った開始状態 */
	const FFloorZoneSnapshot& GetInitialSnapshot() const { return InitialSnapshot; }

	/**
	 * 区画データの一括検証（エディタの詳細パネルのボタン, LF-DEV-005 / LF-TEC-014 / LF-TST-001）。
	 * ID重複・未定義接続口・許可外/格子外の配置・Layout 検証（全開始配置からの最終配置/掃引）・到達不能・Power Graph 断線を調べ、
	 * 1件1行でログに出す。不備の件数を返す。
	 */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Structure|Debug")
	int32 ValidateZone();

	/** ValidateZone の本体。ログを出さずに不備の一覧を返す（自動テスト用） */
	TArray<FFloorDataIssueEntry> CollectZoneIssues();

	/**
	 * セーブから読んだスナップショットがこの区画に適用できるか検証する（P3-04, LF-SAV-004 / 008, LF-TST-015）。
	 * 存在しないモジュール・電力ノード・扉、欠けたモジュール、古い Layout ID、固定の矛盾（存在しない・固定ポイントなし・上限超過）、
	 * 固定モジュールの移動・許可外の位置/向き・セルの重なりを調べる。空なら適用してよい。
	 */
	TArray<FFloorDataIssueEntry> ValidateSnapshot(const FFloorZoneSnapshot& Snapshot) const;

	/** この区画の Layout として知っている ID か（使える Layout・自動イベントの Layout・開始時の Layout。None は開始時の配置として可） */
	bool IsKnownLayoutId(FName LayoutId) const;

	/** 自動イベント専用の Layout を登録する（端末には出さない。セーブ検証で既知として扱う, P3-05） */
	void RegisterEventLayout(UFloorLayoutData* Layout);

	/**
	 * 完了した自動イベントの Layout を区画の開始状態に含める（05 Q-31）。
	 * パズル初期化・緊急復帰・セーブ検証の復旧先がこの開始状態になる。配置だけを変え、電力・扉は元の開始状態のまま
	 */
	void ApplyLayoutToStartState(const UFloorLayoutData* Layout);

	/** プレイヤーのいるモジュール（現在配置のセルで判定）。モジュール外なら None */
	UFUNCTION(BlueprintPure, Category = "Structure")
	FName GetPlayerModule() const;

	/**
	 * 電源・スイッチの ON/OFF を切り替え、電力 → 扉 → 通行を再計算する（技術設計書 §5.3, LF-PWR-002/005）。
	 * 構造変更中は false（LF-PWR-008: 確定後に一括更新）。
	 */
	UFUNCTION(BlueprintCallable, Category = "Structure|Power")
	bool SetPowerNodeOn(FName NodeId, bool bOn);

	UFUNCTION(BlueprintPure, Category = "Structure|Power")
	bool IsPowerNodePowered(FName NodeId) const;

	UFUNCTION(BlueprintPure, Category = "Structure|Power")
	UFloorPowerNodeComponent* FindPowerNode(FName NodeId) const;

	/** 現在の安定状態での通行到達性 */
	UFUNCTION(BlueprintPure, Category = "Structure")
	bool IsModuleReachable(FName From, FName To) const;

	UFUNCTION(BlueprintPure, Category = "Structure")
	bool IsModulePhysicallyConnected(FName A, FName B) const;

	/** 現在の安定状態のマップ（LF-UI-004/005/007） */
	FFloorMapState GetMapState() const;

	/**
	 * Layout を適用した後のマップ（現在 / 変更後比較, LF-UI-006）。固定上書き後の実際の配置で計算する。
	 * 検証結果（拒否理由など）を OutResult に返す。Layout が不正で配置が決まらないモジュールは現在位置のまま。
	 */
	FFloorMapState GetPreviewMapState(const UFloorLayoutData* Layout, FFloorValidationResult* OutResult = nullptr) const;

	/** 登録済みのモジュール */
	const TMap<FName, TObjectPtr<AFloorModule>>& GetModules() const { return Modules; }

	/** 現在の安定状態での全接続口の状態（スキャン表示・構造マップ用, LF-SCN-004 / LF-UI-004/005） */
	TArray<FFloorConnectorStatus> GetConnectorStatuses() const { return CurrentState.DescribeConnectors(); }

	/** モジュールの稼働状態（LF-SCN-003）: 電力ノードの数と、そのうち給電されている数 */
	void GetModulePower(FName ModuleId, int32& OutNodes, int32& OutPowered) const;

	/** 現在の安定状態の計算結果（デバッグ描画・テスト用） */
	const FFloorZoneSimResult& GetCurrentState() const { return CurrentState; }

	/** 現在配置で接続 → 電力 → 扉 → 通行を再計算し、各コンポーネントへ反映する */
	void RecomputeGraphs(bool bImmediate = false);

	UFUNCTION(BlueprintPure, Category = "Structure|Door")
	AFloorDoor* FindDoor(FName DoorId) const;

	/**
	 * 解法検証（P3-02, LF-TST-018）の入力のうち、区画の構造データを埋める: モジュールと現在配置、接続口・電力ノード・扉、格子、
	 * AvailableLayouts。端末・開始/目的モジュールは呼び出し側（FloorPuzzleAudit::BuildModel）が足す。
	 */
	void FillPuzzleModel(struct FFloorPuzzleModel& Out) const;

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void HandleDoorStateChanged(AFloorDoor* Door, EFloorDoorState NewState);

	/** レベル内の AFloorModule と所属する電力ノードを収集して登録する */
	void RegisterModules();

	/** 登録モジュールの現在配置を検証用の記述子にする */
	TArray<struct FFloorModulePlacementDesc> MakePlacementDescs() const;

	/**
	 * 計算入力を集める。FinalPlacements を渡すとその配置へ動かした場合の座標に変換する（プレビュー, 技術設計書 §4-9）。
	 */
	FFloorZoneSimInput GatherSimInput(const TMap<FName, TPair<FIntVector, int32>>* FinalPlacements) const;

	/** モジュールを指定スロット・Yaw に置いたときのワールドTransform */
	FTransform MakeModuleTransform(const FIntVector& Slot, int32 YawSteps) const;

	/** Layout を評価する（PreviewLayout の本体）。実行時は移動計画と、閉じるべき接続口の集合も受け取る */
	FFloorValidationResult EvaluateLayout(const UFloorLayoutData* Layout, struct FFloorPlacementCheck* OutCheck, TSet<FFloorConnectorKey>* OutAffected) const;

	/** 構造変更でシャッターを閉じる接続口: 移動モジュールの接続口と、その現在・変更後の相手（決定書 §7） */
	TSet<FFloorConnectorKey> CollectAffectedConnectors(const struct FFloorPlacementCheck& Check, const FFloorZoneSimResult& Target) const;

	/** プレイヤーの足元位置。プレイヤーがいなければ false */
	bool GetPlayerFootLocation(FVector& OutLocation) const;

	struct FFloorGridSpec GetGridSpec() const;

private:

	/** トランザクション: シャッター閉鎖待ち → 移動開始 */
	void TickClosingShutters(float DeltaSeconds);
	/** トランザクション: フェーズ内のモジュールを補間し、全フェーズ完了で確定 */
	void TickMoving(float DeltaSeconds);
	void BeginMovePhase(int32 PhaseIndex);
	/** 補間位置（Alpha 0〜1）のモジュールTransform */
	FTransform EvaluateMoveTransform(const FFloorResolvedMove& Move, float Alpha) const;
	float GetMoveDuration(const FFloorResolvedMove& Move) const;

	/** 確定: 目標へスナップ → 再計算 → シャッター開 → 入力ロック解除 → OnLayoutApplied */
	void FinishChange();
	/** 失敗: 全モジュールを旧配置へ戻して再計算し、入力ロックを解除する (LF-LAY-008) */
	void RollbackChange(const TCHAR* Reason);
	/** 移動対象モジュールの状態・小物・入力ロックを元に戻す（確定・ロールバック共通） */
	void EndChangeCommon();

	/** 移動対象モジュール内の物理小物を止めて Attach する (LF-MOV-009 / LF-MOD-016) */
	void PausePropsInModule(AFloorModule* Module);
	void ResumePausedProps();

	void SetPlayerInputLocked(bool bLocked);
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<AFloorModule>> Modules;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UFloorPowerNodeComponent>> PowerNodes;

	UPROPERTY(Transient)
	TSet<FName> AnchoredModules;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UFloorLayoutData>> EventLayouts;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<AFloorDoor>> Doors;

	bool bRecomputing = false;

	FFloorZoneSimResult CurrentState;

	bool bStructureChanging = false;

	EFloorChangeStep ChangeStep = EFloorChangeStep::Idle;

	/** 実行中の変更 */
	UPROPERTY(Transient)
	TObjectPtr<const UFloorLayoutData> ActiveLayout;
	FFloorPlacementCheck ActivePlan;
	TSet<FFloorConnectorKey> ActiveAffectedConnectors;
	/** 開始時の全移動モジュールの Transform（ロールバック用） */
	TMap<FName, FTransform> ActiveStartTransforms;
	TArray<int32> ActivePhases;
	int32 ActivePhaseIndex = 0;
	float StepElapsed = 0.f;
	bool bFailInjectedForActive = false;
	bool bInputLocked = false;
	TArray<FFloorPausedProp> PausedProps;

	FName CurrentLayoutId;
	FFloorZoneSnapshot InitialSnapshot;
	int32 NextChangeId = 1;
	int32 ActiveChangeId = 0;
};
