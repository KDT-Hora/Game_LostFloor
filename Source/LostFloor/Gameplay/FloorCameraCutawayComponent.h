// LOST FLOOR - カメラと自キャラの間の壁を切り欠いて表示する（Phase 2 / P2-01）
// 参照仕様: LF-PLY-001（探索対象を隠しすぎない）、05_仕様確認事項 Q-24
// 400cm グリッドの狭い部屋でも三人称追従カメラのまま自キャラが見えるようにする。当たり判定は変えない。

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "FloorCameraCutawayComponent.generated.h"

UCLASS(ClassGroup = (LostFloor), meta = (BlueprintSpawnableComponent))
class LOSTFLOOR_API UFloorCameraCutawayComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UFloorCameraCutawayComponent();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	bool bEnabled = true;

	/** 自キャラ側の線分の端点（Pawn の位置からの高さ） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera")
	float TargetHeightOffset = 40.f;

	/** カメラ位置 → 注視点 の線分で全モジュールの切り欠きを更新する。切り欠いた壁の総数を返す */
	int32 UpdateCutaway(const FVector& CameraLocation, const FVector& TargetLocation);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
};
