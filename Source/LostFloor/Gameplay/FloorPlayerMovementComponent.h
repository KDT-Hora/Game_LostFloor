// LOST FLOOR - 歩行・走行・しゃがみ（Phase 2 / P2-01）
// 参照仕様: LF-PLY-002/003/005, LF-ART-004（カプセル 半径42 / 高さ190・しゃがみ130）
// PlayerController に付け、操作中の Character の CharacterMovement を設定する。入力は実行時に作る Enhanced Input アクション。

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "FloorPlayerMovementComponent.generated.h"

class ACharacter;
class UInputAction;
class UInputMappingContext;

UCLASS(ClassGroup = (LostFloor), meta = (BlueprintSpawnableComponent))
class LOSTFLOOR_API UFloorPlayerMovementComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UFloorPlayerMovementComponent();

	/** 歩行速度 cm/s（LF-PLY-002。プレイテストで調整） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "0"))
	float WalkSpeed = 350.f;

	/** 走行速度 cm/s（LF-PLY-003） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "0"))
	float RunSpeed = 600.f;

	/** しゃがみ移動速度 cm/s（LF-PLY-005） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "0"))
	float CrouchSpeed = 200.f;

	/** しゃがみ時のカプセル半分の高さ cm（130cm / 2, LF-ART-004） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement", meta = (ClampMin = "40"))
	float CrouchedHalfHeight = 65.f;

	/** 入力を登録する（PlayerController::SetupInputComponent から呼ぶ） */
	void SetupInput(UInputComponent* InputComponent);

	/** 操作中の Character にしゃがみ設定を入れる（Possess 時） */
	void ConfigureCharacter(ACharacter* Character);

	UFUNCTION(BlueprintCallable, Category = "Movement")
	void SetRunning(bool bInRunning);

	UFUNCTION(BlueprintCallable, Category = "Movement")
	void ToggleCrouch();

	UFUNCTION(BlueprintPure, Category = "Movement")
	bool IsRunning() const { return bRunning; }

	/** 速度倍率（スキャン中の減速など, LF-SCN-002）。Key ごとに掛け合わせる */
	void SetSpeedModifier(FName Key, float Multiplier);
	void ClearSpeedModifier(FName Key) { SpeedModifiers.Remove(Key); }

	/** 今の状態での最大速度（テスト用） */
	float GetTargetSpeed() const;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	ACharacter* GetCharacter() const;
	void HandleRunStarted() { SetRunning(true); }
	void HandleRunCompleted() { SetRunning(false); }
	void ApplySpeed();

	bool bRunning = false;
	TMap<FName, float> SpeedModifiers;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> MappingContext;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> RunAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> CrouchAction;
};
