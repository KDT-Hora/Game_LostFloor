// LOST FLOOR - 接続口コンポーネント
// 参照仕様: LF-TEC-004 / LF-MOD-006 / LF-CON-001〜004 / LF-DR-003、決定書 §7（全接続口に安全シャッター, Q-09）

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Structure/FloorTypes.h"
#include "FloorConnectorComponent.generated.h"

struct FFloorConnectorDesc;
class UStaticMeshComponent;

/** 安全シャッターの状態 (LF-DR-003) */
UENUM(BlueprintType)
enum class EFloorShutterState : uint8
{
	Closed,
	Opening,
	Open,
	Closing
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnFloorShutterChanged, UFloorConnectorComponent*, Connector, EFloorShutterState, NewState);

/**
 * モジュールの通路接続口。ローカルTransformで位置を持ち、Forward(X+)を外向き法線とする。
 * 位置はセル境界面上の開口下端中央に置く（決定書 §6）。例: 1セルの東接続口 = (200,0,0), Yaw 0。
 * 電力接続はこのコンポーネントでは扱わない（Power Connectorとして別管理, LF-CON-004）。
 *
 * 全ての接続口が安全シャッターを持つ。初期状態は閉、開閉は AFloorStructureManager のみが指示する。
 * 見た目は実行時に生成する箱メッシュ（Phase 1 のブロックアウト）。BP は OnShutterChanged で演出を足せる。
 */
UCLASS(ClassGroup = (LostFloor), meta = (BlueprintSpawnableComponent))
class LOSTFLOOR_API UFloorConnectorComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UFloorConnectorComponent();

	/** モジュール内で一意な接続口ID */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Connector")
	FName ConnectorId;

	/** 物理コネクタの種別（同種別同士のみ接続候補になる）。標準扉開口は Std（決定書 §6） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Connector")
	FName ConnectorType = TEXT("Std");

	/** 開口寸法 (幅, 高さ) cm。Std = 240×300 (LF-ART-003) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Connector")
	FVector2D OpeningSize = FVector2D(240.f, 300.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Connector")
	EFloorTraversalDirection TraversalDirection = EFloorTraversalDirection::Bidirectional;

	/**
	 * 区画間ゲート（08 §9.1 / 05 Q-30）。固定モジュールにだけ付ける。相手は別区画のモジュールで、構造変更・電力・スナップショットの対象外。
	 * 安全シャッターは常に開。スキャン・マップでは「区画の出入口」と表示し、未接続として扱わない
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Connector")
	bool bZoneGate = false;

	/** シャッター開閉時間 秒（仮値 0.5, 決定書 §8） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Connector|Shutter", meta = (ClampMin = "0.01"))
	float ShutterDuration = 0.5f;

	/** 実行時にシャッターの箱メッシュを生成するか（BP で独自の見た目にする場合は false） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Connector|Shutter")
	bool bSpawnShutterMesh = true;

	UPROPERTY(BlueprintAssignable, Category = "Connector|Shutter")
	FOnFloorShutterChanged OnShutterChanged;

	/** 外向き法線（ワールド） */
	UFUNCTION(BlueprintPure, Category = "Connector")
	FVector GetWorldNormal() const { return GetForwardVector(); }

	UFUNCTION(BlueprintPure, Category = "Connector|Shutter")
	EFloorShutterState GetShutterState() const { return ShutterState; }

	/** 完全に開いていて通れるか */
	UFUNCTION(BlueprintPure, Category = "Connector|Shutter")
	bool IsShutterOpen() const { return ShutterState == EFloorShutterState::Open; }

	/** 完全に閉じたか（閉鎖完了前に移動を始めない, LF-DR-003） */
	UFUNCTION(BlueprintPure, Category = "Connector|Shutter")
	bool IsShutterClosed() const { return ShutterState == EFloorShutterState::Closed; }

	/** グラフ構築用の記述子を作る（ModuleId は所有 AFloorModule から取得） */
	FFloorConnectorDesc MakeDesc(bool bPassable = true) const;

	/** 物理接続候補か判定する (LF-CON-001〜004)。位置一致・法線が向き合う・高さ差・種別/寸法一致を確認する */
	UFUNCTION(BlueprintPure, Category = "Connector")
	bool IsPhysicallyCompatibleWith(const UFloorConnectorComponent* Other, float PositionTolerance = 10.f, float HeightTolerance = 10.f) const;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;

private:
	friend class AFloorStructureManager;
	/** シャッターの開閉を指示する。bImmediate なら補間せずに確定（初期化・復元用） */
	void SetShutterOpen(bool bOpen, bool bImmediate = false);
	void SetShutterState(EFloorShutterState NewState);
	void UpdateShutterVisual();

	UPROPERTY(VisibleInstanceOnly, Category = "Connector|Shutter")
	EFloorShutterState ShutterState = EFloorShutterState::Closed;

	/** 0 = 閉, 1 = 開 */
	float ShutterAlpha = 0.f;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> ShutterMesh;
};
