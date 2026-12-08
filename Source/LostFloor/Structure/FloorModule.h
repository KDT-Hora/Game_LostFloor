// LOST FLOOR - 構造モジュールActor
// 参照仕様: LF-TEC-003 / 05_モジュール仕様

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Structure/FloorTypes.h"
#include "FloorModule.generated.h"

class UFloorConnectorComponent;

/**
 * 施設を構成する部屋・通路の基本単位。種別は固定/移動の2種類のみ (GR-03 / LF-MOD-002)。
 * Transformの書き換えは AFloorStructureManager のみが行う (LF-TEC-002)。
 */
UCLASS(Blueprintable)
class LOSTFLOOR_API AFloorModule : public AActor
{
	GENERATED_BODY()

public:
	AFloorModule();

	/** 内部ID。全モジュールで一意 (LF-MOD-001) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Module")
	FName ModuleId;

	/** プレイヤー向け表示名（String Table参照, LF-REL-004） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Module")
	FText DisplayName;

	/** 移動モジュールか (LF-MOD-014) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Module")
	bool bIsMovable = false;

	/** 構造固定装置の固定ポイントを持つか (LF-ANC-002) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Module|Anchor", meta = (EditCondition = "bIsMovable"))
	bool bHasAnchorPoint = false;

	/** 大型モジュール（通常固定不可, LF-ANC-005） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Module|Anchor", meta = (EditCondition = "bIsMovable"))
	bool bIsLarge = false;

	/** 移動を許可されたスロット (LF-MOD-004) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Module|Move", meta = (EditCondition = "bIsMovable"))
	TArray<FIntVector> AllowedSlots;

	/** 許可Yawステップ（0-3, 90度単位, LF-MOD-005） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Module|Move", meta = (EditCondition = "bIsMovable"))
	TArray<int32> AllowedYawSteps = { 0 };

	/** 移送中の敵をモジュールと一緒に運べるか (GR-06) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Module|Move", meta = (EditCondition = "bIsMovable"))
	bool bAllowsActorTransport = true;

	UFUNCTION(BlueprintPure, Category = "Module")
	EFloorModuleState GetModuleState() const { return ModuleState; }

	UFUNCTION(BlueprintPure, Category = "Module")
	TArray<UFloorConnectorComponent*> GetConnectors() const;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Module")
	TObjectPtr<USceneComponent> ModuleRoot;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Module")
	EFloorModuleState ModuleState = EFloorModuleState::Normal;

private:
	friend class AFloorStructureManager;
	void SetModuleState(EFloorModuleState NewState) { ModuleState = NewState; }
};
