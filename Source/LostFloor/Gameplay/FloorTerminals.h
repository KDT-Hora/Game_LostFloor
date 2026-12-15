// LOST FLOOR - 構造制御端末・電源端末・到達判定（Phase 1 プロトタイプ）
// 参照仕様: LF-PUZ-012/015/016, LF-LAY-004〜006/015, LF-SAV-012、03_初期パズル詳細設計 §3 / §7

#pragma once

#include "CoreMinimal.h"
#include "Gameplay/FloorInteractable.h"
#include "Structure/FloorTypes.h"
#include "FloorTerminals.generated.h"

class UFloorLayoutData;
class UBoxComponent;

/**
 * 構造制御端末 (LF-PUZ-015)。Layout を選んでプレビュー（分類・拒否理由）を見て実行する。最後の項目は「パズルを初期化」。
 * 固定モジュールに置く（移動しない）。電力は不要（決定書 §2, Q-12）。
 */
UCLASS(Blueprintable)
class LOSTFLOOR_API AFloorStructureTerminal : public AFloorInteractable
{
	GENERATED_BODY()

public:
	/** 選べる Layout。空なら Manager の AvailableLayouts 全部 (LF-LAY-004) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terminal")
	TArray<TObjectPtr<UFloorLayoutData>> Layouts;

	/** 「パズルを初期化」を出す (LF-SAV-012) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terminal")
	bool bAllowPuzzleReset = true;

	virtual bool OpensMenu() const override { return true; }

	int32 GetEntryCount() const;
	bool IsResetEntry(int32 Index) const;
	const UFloorLayoutData* GetEntryLayout(int32 Index) const;
	FText GetEntryLabel(int32 Index) const;

	/** 項目のプレビュー。初期化項目は常に実行可 */
	FFloorValidationResult PreviewEntry(int32 Index) const;

	/** 項目を実行する。開始できたら true */
	bool ExecuteEntry(int32 Index, FFloorValidationResult& OutResult);
};

/** 電源端末 (LF-PUZ-016)。電源・スイッチノードを切り替える */
UCLASS(Blueprintable)
class LOSTFLOOR_API AFloorPowerTerminal : public AFloorInteractable
{
	GENERATED_BODY()

public:
	/** 操作する Source / Switch ノード（例: PS_C） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terminal")
	FName NodeId;

	/** 一度 ON にしたら切れない（初期パズルの電源端末は ON にするだけ） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terminal")
	bool bOneWay = false;

	bool IsNodeOn() const;

	virtual bool CanInteract(const APawn* Pawn) const override;
	virtual FText Interact(APlayerController* Controller) override;
	virtual FText GetPromptLabel() const override;
};

/** 構造固定端末 (LF-ANC-004 / LF-ANC-006)。モジュールの固定・解除を切り替える。固定上限を超えると拒否 */
UCLASS(Blueprintable)
class LOSTFLOOR_API AFloorAnchorTerminal : public AFloorInteractable
{
	GENERATED_BODY()

public:
	/** 固定するモジュール */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terminal")
	FName ModuleId;

	virtual bool CanInteract(const APawn* Pawn) const override;
	virtual FText Interact(APlayerController* Controller) override;
	virtual FText GetPromptLabel() const override;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnFloorGoalReached, AFloorGoal*, Goal);

/** 到達判定 (LF-PUZ-012)。プレイヤーが領域に入ったら完了 */
UCLASS(Blueprintable)
class LOSTFLOOR_API AFloorGoal : public AActor
{
	GENERATED_BODY()

public:
	AFloorGoal();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Goal")
	FName ZoneId;

	/** 画面上の目的表示（String Table 参照） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Goal")
	FText ObjectiveText;

	UPROPERTY(BlueprintAssignable, Category = "Goal")
	FOnFloorGoalReached OnGoalReached;

	UFUNCTION(BlueprintPure, Category = "Goal")
	bool IsCompleted() const { return bCompleted; }

	/** パズル初期化で未完了に戻す */
	UFUNCTION(BlueprintCallable, Category = "Goal")
	void ResetGoal() { bCompleted = false; }

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Goal")
	TObjectPtr<UBoxComponent> Area;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Goal")
	TObjectPtr<UStaticMeshComponent> Marker;

	bool bCompleted = false;
};

/** 整備端末（MAIN SHAFT, LF-SAV-015）。手動保存する。保存先は今のスロット（未選択ならスロット 1）。構造変更中などは拒否 */
UCLASS(Blueprintable)
class LOSTFLOOR_API AFloorMaintenanceTerminal : public AFloorInteractable
{
	GENERATED_BODY()

public:
	virtual FText Interact(APlayerController* Controller) override;
};

/** 設備の起動盤（LF-AUT-001 の設備起動トリガー）。操作すると自動構造変更 Event を発生させる。2 回目以降は「起動済み」 */
UCLASS(Blueprintable)
class LOSTFLOOR_API AFloorEventDevice : public AFloorInteractable
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Terminal")
	TObjectPtr<class AFloorStructureEvent> Event;

	virtual FText Interact(APlayerController* Controller) override;
	virtual FText GetPromptLabel() const override;
};
