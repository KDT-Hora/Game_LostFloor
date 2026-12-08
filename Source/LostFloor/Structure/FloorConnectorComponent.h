// LOST FLOOR - 接続口コンポーネント
// 参照仕様: LF-TEC-004 / LF-MOD-006 / LF-CON-001〜004

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Structure/FloorTypes.h"
#include "FloorConnectorComponent.generated.h"

struct FFloorConnectorDesc;

/**
 * モジュールの通路接続口。ローカルTransformで位置を持ち、Forward(X+)を外向き法線とする。
 * 位置はセル境界面上の開口下端中央に置く（決定書 §6）。例: 1セルの東接続口 = (200,0,0), Yaw 0。
 * 電力接続はこのコンポーネントでは扱わない（Power Connectorとして別管理, LF-CON-004）。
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

	/** 外向き法線（ワールド） */
	UFUNCTION(BlueprintPure, Category = "Connector")
	FVector GetWorldNormal() const { return GetForwardVector(); }

	/**
	 * 物理接続候補か判定する (LF-CON-001〜003)。
	 * 位置一致・法線が向き合う・高さ差・種別/寸法一致を確認する。
	 */
	/** グラフ構築用の記述子を作る（ModuleId は所有 AFloorModule から取得） */
	FFloorConnectorDesc MakeDesc(bool bPassable = true) const;

	UFUNCTION(BlueprintPure, Category = "Connector")
	bool IsPhysicallyCompatibleWith(const UFloorConnectorComponent* Other, float PositionTolerance = 10.f, float HeightTolerance = 10.f) const;
};
