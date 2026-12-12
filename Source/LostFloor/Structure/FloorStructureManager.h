// LOST FLOOR - 構造管理マネージャ
// 参照仕様: LF-TEC-002 / 07_構造パターン / 08_構造固定 / 23_移動安全・占有

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Structure/FloorTypes.h"
#include "Structure/FloorZoneSimulator.h"
#include "Facility/FloorDoorTypes.h"
#include "FloorStructureManager.generated.h"

class AFloorModule;

/** 接続口の識別子（所有モジュールID, 接続口ID） */
using FFloorConnectorKey = TPair<FName, FName>;
class UFloorLayoutData;
class UFloorPowerNodeComponent;
class AFloorDoor;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnFloorLayoutApplied, const UFloorLayoutData*, Layout);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnFloorGraphsRecomputed);

/**
 * 構造変更の唯一の窓口 (LF-TEC-002)。パズル区画ごとに1つ配置する。
 * Phase 1 で実装予定: 接続グラフ / 到達性 / トランザクション / 占有確認 / 掃引検証。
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

	/** 同時固定数の上限（初期1, 強化で2, LF-ANC-004） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Structure|Anchor", meta = (ClampMin = "1", ClampMax = "2"))
	int32 MaxAnchorCount = 1;

	UPROPERTY(BlueprintAssignable, Category = "Structure")
	FOnFloorLayoutApplied OnLayoutApplied;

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

	/** ID重複・未設定IDなどのデータ検証 (LF-MOD-012 / LF-TST-001)。エラー件数を返す。 */
	UFUNCTION(BlueprintCallable, Category = "Structure|Debug")
	int32 ValidateModules() const;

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

	/** 現在の安定状態の計算結果（デバッグ描画・テスト用） */
	const FFloorZoneSimResult& GetCurrentState() const { return CurrentState; }

	/** 現在配置で接続 → 電力 → 扉 → 通行を再計算し、各コンポーネントへ反映する */
	void RecomputeGraphs(bool bImmediate = false);

	UFUNCTION(BlueprintPure, Category = "Structure|Door")
	AFloorDoor* FindDoor(FName DoorId) const;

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
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<AFloorModule>> Modules;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UFloorPowerNodeComponent>> PowerNodes;

	UPROPERTY(Transient)
	TSet<FName> AnchoredModules;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<AFloorDoor>> Doors;

	bool bRecomputing = false;

	FFloorZoneSimResult CurrentState;

	bool bStructureChanging = false;
};
