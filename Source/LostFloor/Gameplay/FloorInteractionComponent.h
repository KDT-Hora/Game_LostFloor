// LOST FLOOR - プレイヤーの端末操作・画面表示の状態（Phase 1 プロトタイプ）
// 参照仕様: LF-LAY-015（プレビュー表示）, LF-MOV-014（変更中の操作ロック）, LF-PUZ-012/015/016、05_仕様確認事項 Q-20
// PlayerController に付ける。入力は実行時に作る Enhanced Input アクション（E=操作 / ↑↓=選択 / Q・Esc=閉じる）。

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Structure/FloorTypes.h"
#include "Gameplay/FloorMapView.h"
#include "FloorInteractionComponent.generated.h"

class AFloorInteractable;
class AFloorStructureTerminal;
class AFloorStructureManager;
class AFloorGoal;
class UFloorLayoutData;
class UInputAction;
class UInputMappingContext;
class SWidget;

UCLASS(ClassGroup = (LostFloor), meta = (BlueprintSpawnableComponent))
class LOSTFLOOR_API UFloorInteractionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UFloorInteractionComponent();

	/** Slate の HUD を出す（BP の UI に差し替えるときは false） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interact")
	bool bShowDefaultHud = true;

	/** 一時メッセージの表示秒数 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interact")
	float MessageDuration = 3.f;

	/** 入力を登録する（PlayerController::SetupInputComponent から呼ぶ） */
	void SetupInput(UInputComponent* InputComponent);

	// --- 操作（入力から / テストから）
	UFUNCTION(BlueprintCallable, Category = "Interact")
	void Interact();

	UFUNCTION(BlueprintCallable, Category = "Interact")
	void MoveSelection(int32 Delta);

	UFUNCTION(BlueprintCallable, Category = "Interact")
	void CloseMenu();

	// --- 表示用の状態
	UFUNCTION(BlueprintPure, Category = "Interact")
	AFloorInteractable* GetFocused() const { return Focused.Get(); }

	UFUNCTION(BlueprintPure, Category = "Interact")
	bool IsMenuOpen() const { return MenuTerminal.IsValid(); }

	UFUNCTION(BlueprintPure, Category = "Interact")
	int32 GetSelectedIndex() const { return SelectedIndex; }

	AFloorStructureTerminal* GetMenuTerminal() const { return MenuTerminal.Get(); }

	/** 選択中項目のプレビュー（毎フレーム更新） */
	const FFloorValidationResult& GetSelectedPreview() const { return SelectedPreview; }

	FText GetPromptText() const;
	FText GetMenuText() const;
	FText GetObjectiveText() const;
	FText GetMessageText() const { return MessageText; }
	/** スキャン中の表示とスキャン結果（UFloorScannerComponent から） */
	FText GetScanProgressText() const;
	FText GetScanResultText() const;

	/** 端末メニューの現在 / 変更後の比較マップ（LF-UI-006 / 05 Q-25） */
	const FFloorMapViewScene& GetPreviewCurrent() const { return PreviewCurrent; }
	const FFloorMapViewScene& GetPreviewAfter() const { return PreviewAfter; }
	const FFloorMapCamera& GetPreviewCamera() const { return PreviewCamera; }
	/** 選択中の項目に変更後のマップがあるか（初期化項目は無し） */
	bool HasAfterPreview() const { return bHasAfterPreview; }
	FText GetPreviewAfterCaption() const;
	/** 比較マップを作り直す（メニューを開いている間は毎フレーム） */
	void UpdateMapPreview();

	/** 比較マップ 1 枚の大きさ（px） */
	static constexpr float PreviewMapWidth = 300.f;
	static constexpr float PreviewMapHeight = 200.f;
	bool IsAnyStructureChanging() const;
	bool IsCompleted() const { return bCompleted; }

	/** 一時メッセージを出す */
	void ShowMessage(const FText& Text);

	/** 近くの操作対象を探し直す（テスト用に公開） */
	void UpdateFocus();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION()
	void HandleLayoutApplied(const UFloorLayoutData* Layout);

	UFUNCTION()
	void HandleRolledBack(const UFloorLayoutData* Layout);

	UFUNCTION()
	void HandleGoalReached(AFloorGoal* Goal);

	void HandleMenuUp() { MoveSelection(-1); }
	void HandleMenuDown() { MoveSelection(1); }

	void BindWorldEvents();
	void CreateInputObjects();
	APawn* GetPawn() const;

	TWeakObjectPtr<AFloorInteractable> Focused;
	TWeakObjectPtr<AFloorStructureTerminal> MenuTerminal;
	int32 SelectedIndex = 0;
	FFloorValidationResult SelectedPreview;

	FText MessageText;
	float MessageRemaining = 0.f;
	bool bCompleted = false;
	bool bMenuIgnoringMove = false;

	FFloorMapViewScene PreviewCurrent;
	FFloorMapViewScene PreviewAfter;
	FFloorMapCamera PreviewCamera;
	bool bHasAfterPreview = false;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> MappingContext;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> InteractAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> MenuUpAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> MenuDownAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> CancelAction;

	TSharedPtr<SWidget> HudWidget;
};
