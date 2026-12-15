// LOST FLOOR - チェックポイント（Phase 2 / P2-07）
// 参照仕様: GR-14（復帰時は構造・電力・扉・アンカーをスナップショットへ戻す）、LF-HZD-010
// 範囲に入ると UFloorRespawnComponent がこの位置と区画のスナップショットを記録する。見た目は BP で差し替える（Q-20）。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FloorCheckpoint.generated.h"

class UBoxComponent;
class UStaticMeshComponent;

UCLASS(Blueprintable)
class LOSTFLOOR_API AFloorCheckpoint : public AActor
{
	GENERATED_BODY()

public:
	AFloorCheckpoint();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Checkpoint")
	FName CheckpointId;

	/** 落下判定の高さを上書きする（この高さより下で落下扱い）。false なら「最後に立っていた高さ − FallDistanceLimit」 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Checkpoint")
	bool bOverrideFallLimit = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Checkpoint", meta = (EditCondition = "bOverrideFallLimit"))
	float FallLimitZ = -1000.f;

	/** 足元の位置がこのチェックポイントの範囲内か */
	/** この進行フラグが立つまで有効にならない（例: 分断イベントの完了後, 08 §8.1）。None なら常に */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Checkpoint")
	FName RequiredFlag;

	bool ContainsFoot(const FVector& FootLocation) const;

	/** 復帰位置（床の上、向きはアクターの向き） */
	FTransform GetRespawnTransform() const;

	UBoxComponent* GetTrigger() const { return Trigger; }

protected:
	UPROPERTY(VisibleAnywhere, Category = "Checkpoint")
	TObjectPtr<UBoxComponent> Trigger;

	/** 仮の目印（ブロックアウト） */
	UPROPERTY(VisibleAnywhere, Category = "Checkpoint")
	TObjectPtr<UStaticMeshComponent> Marker;
};
