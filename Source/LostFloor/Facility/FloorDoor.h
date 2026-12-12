// LOST FLOOR - 扉Actor
// 参照仕様: LF-DR-001〜005, LF-PWR-007/009, LF-MOD-015、決定書 §7（所有は固定モジュール側, Q-10 / Q-11 / Q-19）

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Facility/FloorDoorTypes.h"
#include "FloorDoor.generated.h"

class UStaticMeshComponent;
class AFloorModule;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnFloorDoorStateChanged, AFloorDoor*, Door, EFloorDoorState, NewState);

/**
 * 接続口に付く扉。所有モジュールに Attach して置き、ConnectorId で接続口を指定する。
 * 開閉条件（給電・接続・権限）の判断は AFloorStructureManager が FFloorDoorRules で行い、扉は指示された状態へ動くだけ。
 * Manual 扉だけはプレイヤーが RequestToggle で開閉できる。見た目は C++ の箱メッシュ（BP で差し替え可, GR-13）。
 */
UCLASS(Blueprintable)
class LOSTFLOOR_API AFloorDoor : public AActor
{
	GENERATED_BODY()

public:
	AFloorDoor();

	/** 区画内で一意な扉ID（例: DOOR_CD） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door")
	FName DoorId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door")
	EFloorDoorType DoorType = EFloorDoorType::Manual;

	/** 扉が付く接続口（所有モジュールの UFloorConnectorComponent::ConnectorId） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door")
	FName ConnectorId;

	/** Powered のみ: 給電を参照する Consumer ノードID (LF-PWR-007) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door", meta = (EditCondition = "DoorType == EFloorDoorType::Powered"))
	FName PowerConsumerNodeId;

	/** 必要アクセス権限（0 = 不要, LF-DR-005） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door", meta = (ClampMin = "0"))
	int32 RequiredAccessLevel = 0;

	/** 給電停止時の動作（既定 Hold, Q-11） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door", meta = (EditCondition = "DoorType == EFloorDoorType::Powered"))
	EFloorDoorFailState FailState = EFloorDoorFailState::Hold;

	/** 初期状態（パズル初期化でこの状態に戻る） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door")
	EFloorDoorState InitialState = EFloorDoorState::Closed;

	/** 開閉時間 秒 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door", meta = (ClampMin = "0.01"))
	float OpenDuration = 0.8f;

	UPROPERTY(BlueprintAssignable, Category = "Door")
	FOnFloorDoorStateChanged OnDoorStateChanged;

	UFUNCTION(BlueprintPure, Category = "Door")
	EFloorDoorState GetDoorState() const { return State; }

	/** 現在の状態で通れるか（LF-DR-004 / Q-19） */
	UFUNCTION(BlueprintPure, Category = "Door")
	bool IsPassable() const { return FFloorDoorRules::IsPassable(DoorType, State); }

	/** Manual 扉の開閉要求。開閉中・ロック中・Manual 以外は false（開閉演出中の連続入力は無効, LF-DR-002） */
	UFUNCTION(BlueprintCallable, Category = "Door")
	bool RequestToggle();

	AFloorModule* GetOwningModule() const;

	/** グラフ計算用の記述子 */
	FFloorDoorDesc MakeDesc(int32 PlayerAccessLevel) const;

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void OnConstruction(const FTransform& Transform) override;

	/** BP 演出用 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Door", meta = (DisplayName = "On State Changed"))
	void K2_OnStateChanged(EFloorDoorState NewState);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door")
	TObjectPtr<USceneComponent> DoorRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door")
	TObjectPtr<UStaticMeshComponent> PanelMesh;

private:
	friend class AFloorStructureManager;
	/** Manager が決めた状態へ向かう。bImmediate なら補間しない（初期化・復元用） */
	void SetTargetState(EFloorDoorState Target, bool bImmediate = false);
	void SetState(EFloorDoorState NewState);
	void UpdateVisual();

	UPROPERTY(VisibleInstanceOnly, Category = "Door")
	EFloorDoorState State = EFloorDoorState::Closed;

	/** 0 = 閉, 1 = 開 */
	float OpenAlpha = 0.f;
};
