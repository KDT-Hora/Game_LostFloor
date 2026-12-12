// LOST FLOOR - 端末などインタラクト対象の基底（Phase 1 プロトタイプ）
// 参照仕様: LF-PUZ-015/016, LF-MOV-014、05_仕様確認事項 Q-20
// 端末の判断は Manager の公開APIを呼ぶだけにする（構造の書き換えは Manager 経由, LF-TEC-002）。見た目は BP 子クラスで差し替える。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FloorInteractable.generated.h"

class AFloorStructureManager;
class UStaticMeshComponent;
class APlayerController;

UCLASS(Abstract, Blueprintable)
class LOSTFLOOR_API AFloorInteractable : public AActor
{
	GENERATED_BODY()

public:
	AFloorInteractable();

	/** 所属パズル区画（同じ ZoneId の Manager を使う） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interact")
	FName ZoneId;

	/** 表示名（String Table 参照, LF-REL-004） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interact")
	FText DisplayName;

	/** インタラクトできる距離 cm */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interact", meta = (ClampMin = "50"))
	float InteractRadius = 220.f;

	/** 操作対象が重なったときの優先度。大きい方を選ぶ（LF-PLY-007） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interact")
	int32 InteractPriority = 0;

	/** 区画の Manager（初回に ZoneId で探してキャッシュ） */
	UFUNCTION(BlueprintPure, Category = "Interact")
	AFloorStructureManager* GetManager() const;

	/** 今インタラクトできるか。構造変更中は不可 (LF-MOV-014) */
	virtual bool CanInteract(const APawn* Pawn) const;

	/** 操作して、画面に出す結果の文言を返す。メニューを開く端末は何もしない（UFloorInteractionComponent がメニューを扱う） */
	virtual FText Interact(APlayerController* Controller) { return FText::GetEmpty(); }

	/** 操作メニュー（構造制御端末）を開く対象か */
	virtual bool OpensMenu() const { return false; }

	/** 画面に出す名前（状態付き） */
	virtual FText GetPromptLabel() const { return DisplayName; }

protected:
	/** BP 演出用 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Interact", meta = (DisplayName = "On Interacted"))
	void K2_OnInteracted(APlayerController* Controller);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Interact")
	TObjectPtr<USceneComponent> Root;

	/** ブロックアウト用の操作盤 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Interact")
	TObjectPtr<UStaticMeshComponent> PanelMesh;

	mutable TWeakObjectPtr<AFloorStructureManager> CachedManager;
};

/** 操作対象の選び方（LF-PLY-007）: 優先度 → 正面にあるか → 距離 */
struct FFloorInteractCandidate
{
	int32 Priority = 0;
	/** 向いている方向と対象方向の内積（水平） */
	float FacingDot = 0.f;
	float Distance = 0.f;

	/** 正面とみなす内積の下限（約 ±60°） */
	static constexpr float FacingThreshold = 0.5f;

	bool IsFacing() const { return FacingDot >= FacingThreshold; }

	/** this の方が良い候補か */
	bool IsBetterThan(const FFloorInteractCandidate& Other) const
	{
		if (Priority != Other.Priority)
		{
			return Priority > Other.Priority;
		}
		if (IsFacing() != Other.IsFacing())
		{
			return IsFacing();
		}
		return Distance < Other.Distance;
	}
};
