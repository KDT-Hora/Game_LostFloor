// LOST FLOOR - 構造マップ画面（開閉・操作・表示）（Phase 2 / P2-05）
// 参照仕様: LF-UI-002/003/012/013/014, LF-TST-024、05_仕様確認事項 Q-23
// PlayerController に付ける。M / Tab / パッド View で開閉。開いている間は移動・視点入力を止める。
// 操作（LF-UI-012）: 右ドラッグ 回転 / 中ドラッグ パン / ホイール ズーム / Q・E 階層 / R 北向き / X 分離表示
//                    パッド: 右スティック 回転 / 左スティック パン / LT・RT ズーム / 十字↑↓ 階層 / 左ボタン 分離表示 / B 閉じる

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Gameplay/FloorMapView.h"
#include "FloorMapComponent.generated.h"

class AFloorStructureManager;
class SWidget;

UCLASS(ClassGroup = (LostFloor), meta = (BlueprintSpawnableComponent))
class LOSTFLOOR_API UFloorMapComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UFloorMapComponent();

	/** Slate のマップを出す（BP/UMG に差し替えるときは false, Q-20） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Map")
	bool bShowDefaultWidget = true;

	/** マウスドラッグの回転速度（度 / px） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Map")
	float MouseRotateSpeed = 0.3f;

	/** スティックの回転速度（度 / 秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Map")
	float StickRotateSpeed = 120.f;

	/** スティックのパン速度（px / 秒） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Map")
	float StickPanSpeed = 500.f;

	/** 分離表示で上下に広げる量（cm） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Map")
	float FloorSeparation = 500.f;

	UFUNCTION(BlueprintCallable, Category = "Map")
	void OpenMap();

	UFUNCTION(BlueprintCallable, Category = "Map")
	void CloseMap();

	UFUNCTION(BlueprintCallable, Category = "Map")
	void ToggleMap();

	UFUNCTION(BlueprintPure, Category = "Map")
	bool IsMapOpen() const { return bOpen; }

	/** 階層切替（+1 上 / −1 下、全階層を含めて巡回, LF-UI-013） */
	UFUNCTION(BlueprintCallable, Category = "Map")
	void CycleFloor(int32 Delta);

	/** 選択外の階層を隠す / 半透明に戻す（LF-UI-013） */
	UFUNCTION(BlueprintCallable, Category = "Map")
	void ToggleHideOtherFloors();

	/** 北向きリセット（LF-UI-012） */
	UFUNCTION(BlueprintCallable, Category = "Map")
	void ResetView();

	/** 探索状態を無視して全部見せる（デバッグ） */
	void SetRevealAll(bool bReveal) { Filter.bRevealAll = bReveal; RefreshScene(); }

	/** 表示モデルを作り直す（開いている間は毎フレーム） */
	void RefreshScene();

	const FFloorMapViewScene& GetScene() const { return Scene; }
	FFloorMapCamera& GetCamera() { return Camera; }
	const FFloorMapFilter& GetFilter() const { return Filter; }

	/** 見出し（階層・操作説明） */
	FText GetHeaderText() const;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	AFloorStructureManager* FindManager() const;
	void HandleInput(float DeltaTime);
	void ApplyCameraFilter();

	bool bOpen = false;
	bool bIgnoringInput = false;
	FFloorMapViewScene Scene;
	FFloorMapCamera Camera;
	FFloorMapFilter Filter;
	TSharedPtr<SWidget> Widget;
};
