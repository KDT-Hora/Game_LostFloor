// LOST FLOOR - 構造モジュールActor
// 参照仕様: LF-TEC-003 / 05_モジュール仕様

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Structure/FloorTypes.h"
#include "FloorModule.generated.h"

class UFloorConnectorComponent;
class UInstancedStaticMeshComponent;

/** モジュール内の階段（階層移動, K-10 / LF-PLY-006 の整備用足場）。ブロックアウトで段を作り、上の階の床に穴を空ける */
USTRUCT(BlueprintType)
struct LOSTFLOOR_API FFloorStairDesc
{
	GENERATED_BODY()

	/** 下端の中心（モジュールのローカル cm。Z は下の階の床面） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stair")
	FVector Start = FVector::ZeroVector;

	/** 上る向き（ローカル, 90 度単位 0=+X 1=+Y 2=-X 3=-Y） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stair", meta = (ClampMin = "0", ClampMax = "3"))
	int32 DirectionYawSteps = 0;

	/** 水平の長さ cm（1 階層 450cm を 30cm の段で上る） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stair", meta = (ClampMin = "100"))
	float Length = 780.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stair", meta = (ClampMin = "60"))
	float Width = 170.f;

	/** 上る階層数 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stair", meta = (ClampMin = "1"))
	int32 Levels = 1;

	/** 平面の範囲（ローカル, Min/Max の XY）と上端の高さ */
	FBox2D GetFootprint() const;
	float GetRise() const;
};

/**
 * 施設を構成する部屋・通路の基本単位。種別は固定/移動の2種類のみ (GR-03 / LF-MOD-002)。
 * Transformの書き換えは AFloorStructureManager のみが行う (LF-TEC-002)。
 */
UCLASS(Blueprintable)
class LOSTFLOOR_API AFloorModule : public AActor
{
	GENERATED_BODY()

public:
	AFloorModule();

	/** 内部ID。全モジュールで一意 (LF-MOD-001)。書式 <ZoneId>_<名前>（決定書 §3） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Module")
	FName ModuleId;

	/** 所属パズル区画。同じ ZoneId の AFloorStructureManager が管理する（決定書 §3） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Module")
	FName ZoneId;

	/** 用途（スキャンで表示, LF-SCN-003）。String Table 参照 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Module")
	FText Purpose;

	/** 占有セル（ピボット基準の相対セル, Yaw 0 時）。既定は1セル（決定書 §6） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Module")
	TArray<FIntVector> FootprintCells = { FIntVector::ZeroValue };

	/** プレイヤー向け表示名（String Table参照, LF-REL-004） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Module")
	FText DisplayName;

	/** 移動モジュールか (LF-MOD-014) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Module")
	bool bIsMovable = false;

	/** 構造固定装置の固定ポイントを持つか (LF-ANC-002) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Module|Anchor", meta = (EditCondition = "bIsMovable"))
	bool bHasAnchorPoint = false;

	/** 大型モジュール（通常固定不可, LF-ANC-005） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Module|Anchor", meta = (EditCondition = "bIsMovable"))
	bool bIsLarge = false;

	/** 移動を許可されたスロット (LF-MOD-004) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Module|Move", meta = (EditCondition = "bIsMovable"))
	TArray<FIntVector> AllowedSlots;

	/** 許可Yawステップ（0-3, 90度単位, LF-MOD-005） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Module|Move", meta = (EditCondition = "bIsMovable"))
	TArray<int32> AllowedYawSteps = { 0 };

	/** 内部の敵をモジュールと一緒に移送できるか (GR-06 / LF-MOV-011) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Module|Move", meta = (EditCondition = "bIsMovable"))
	bool bAllowEnemyTransport = true;

	/** ブロックアウト用の床・壁を自動生成する（接続口の位置に開口, 決定書 §6）。本番メッシュに差し替えるときは false */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Module|Blockout")
	bool bGenerateBlockout = true;

	/** 天井も生成する（俯瞰で確認しやすいよう既定は無し） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Module|Blockout", meta = (EditCondition = "bGenerateBlockout"))
	bool bGenerateCeiling = false;

	/** 壁の色。A=0 なら固定=灰 / 移動=青 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Module|Blockout", meta = (EditCondition = "bGenerateBlockout"))
	FLinearColor BlockoutColor = FLinearColor(0.f, 0.f, 0.f, 0.f);

	/** 階段（K-10）。上る先の階の床には、階段の範囲に穴を空ける */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Module|Blockout", meta = (EditCondition = "bGenerateBlockout"))
	TArray<FFloorStairDesc> Stairs;

	/** カメラ遮蔽時に壁を切り欠く高さ cm（LF-PLY-001, 05 Q-24） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Module|Blockout", meta = (EditCondition = "bGenerateBlockout", ClampMin = "0"))
	float CutawayHeight = 60.f;

	/** 線分（ワールド座標）と交差するブロックアウト壁のインスタンス番号 */
	TArray<int32> FindWallsCrossing(const FVector& WorldStart, const FVector& WorldEnd) const;

	/** 線分と交差する壁だけを切り欠き表示にし、それ以外は元に戻す。切り欠いた数を返す（当たり判定は変えない） */
	int32 UpdateCutaway(const FVector& WorldStart, const FVector& WorldEnd);

	/** 切り欠きを全て戻す */
	void ClearCutaway();

	/**
	 * プレイヤーより上の階を隠す（K-07: 上の階の床・壁がカメラに映らないように）。見た目だけで、当たり判定は変えない。
	 * 下端が WorldFootZ + Margin より上にある床・壁と、その高さに取り付けた Actor を隠す。隠した床・壁の数を返す
	 */
	int32 UpdateUpperLevelCut(float WorldFootZ, float Margin);

	/** 上の階の非表示を全て戻す */
	void ClearUpperLevelCut();

	int32 GetHiddenFloorCount() const { return HiddenFloors.Num(); }
	int32 GetHiddenWallCount() const { return HiddenWalls.Num(); }
	int32 GetFloorPieceCount() const { return FloorTransforms.Num(); }
	/** 床の見た目のインスタンス（テスト用: 0 なら隠れている） */
	bool IsFloorPieceVisible(int32 Index) const;

	/** 切り欠き中の壁インスタンス */
	const TSet<int32>& GetCutawayWalls() const { return CutWalls; }

	/** 壁の表示用インスタンスの現在の高さ（テスト用） */
	float GetVisibleWallHeight(int32 Index) const;

	int32 GetWallCount() const { return WallTransforms.Num(); }

	/** ブロックアウトを作り直す（接続口を足した後など） */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Module|Blockout")
	void RebuildBlockout();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	UFUNCTION(BlueprintPure, Category = "Module")
	EFloorModuleState GetModuleState() const { return ModuleState; }

	/** 指定スロット・Yawに置いたときの占有ワールドセル */
	UFUNCTION(BlueprintPure, Category = "Module")
	TArray<FIntVector> GetOccupiedCells(const FIntVector& PivotSlot, int32 YawSteps) const;

	UFUNCTION(BlueprintPure, Category = "Module")
	TArray<UFloorConnectorComponent*> GetConnectors() const;

	/** Actor 自身か、Attach 先を辿って最初に見つかったモジュール（モジュール所属の設備判定, LF-MOD-016 / Q-18） */
	static AFloorModule* FindOwningModule(const AActor* Actor);

	/** モジュール自身と Attach された全Actor（再帰）が持つ T 型コンポーネント（所属設備, 決定書 §7） */
	template <typename T>
	TArray<T*> GetComponentsInModule() const
	{
		TArray<T*> Result;
		GetComponents<T>(Result);
		TArray<AActor*> Attached;
		GetAttachedActors(Attached, true, true);
		for (const AActor* Actor : Attached)
		{
			TArray<T*> Components;
			Actor->GetComponents<T>(Components);
			Result.Append(Components);
		}
		return Result;
	}

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Module")
	TObjectPtr<USceneComponent> ModuleRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Module|Blockout")
	TObjectPtr<UInstancedStaticMeshComponent> BlockoutFloor;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Module|Blockout")
	TObjectPtr<UInstancedStaticMeshComponent> BlockoutWalls;

	/** 床・段の見た目（当たり判定なし）。上の階を隠すときはこちらだけを消す（K-07） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Module|Blockout")
	TObjectPtr<UInstancedStaticMeshComponent> BlockoutFloorVisual;

	/** 壁の見た目（当たり判定なし）。カメラ遮蔽時はこちらだけを切り欠く */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Module|Blockout")
	TObjectPtr<UInstancedStaticMeshComponent> BlockoutWallVisual;

	/** 壁インスタンスの元の配置（ローカル） */
	TArray<FTransform> WallTransforms;

	TSet<int32> CutWalls;

	/** 床・段インスタンスの元の配置（ローカル） */
	TArray<FTransform> FloorTransforms;
	TSet<int32> HiddenFloors;
	TSet<int32> HiddenWalls;
	TArray<TWeakObjectPtr<AActor>> HiddenAttached;

	/** 壁の見た目の今あるべき配置（上の階で隠す > 切り欠き > 元のまま） */
	FTransform GetWallVisualTransform(int32 Index) const;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Module")
	EFloorModuleState ModuleState = EFloorModuleState::Normal;

private:
	friend class AFloorStructureManager;
	void SetModuleState(EFloorModuleState NewState) { ModuleState = NewState; }
};
