// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "LostFloorPlayerController.generated.h"

class UInputMappingContext;
class UUserWidget;
class UFloorInteractionComponent;
class UFloorPlayerMovementComponent;
class UFloorCameraCutawayComponent;
class UFloorScannerComponent;
class UFloorMapComponent;
class UFloorRespawnComponent;
class UFloorScreenFlowComponent;

/**
 *  Basic PlayerController class for a third person game
 *  Manages input mappings
 */
UCLASS(abstract)
class ALostFloorPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ALostFloorPlayerController();

	/** 端末操作と HUD（LF-PUZ-015/016, LF-LAY-015） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LostFloor")
	TObjectPtr<UFloorInteractionComponent> Interaction;

	/** 歩行・走行・しゃがみ（LF-PLY-002/003/005） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LostFloor")
	TObjectPtr<UFloorPlayerMovementComponent> Movement;

	/** 構造解析装置と探索状態（LF-SCN-001〜004, LF-UI-003） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LostFloor")
	TObjectPtr<UFloorScannerComponent> Scanner;

	/** 構造マップ画面（LF-UI-002/012/013/014） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LostFloor")
	TObjectPtr<UFloorMapComponent> Map;

	/** 落下時のチェックポイント復帰（GR-09 / LF-PLY-011 / GR-14） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LostFloor")
	TObjectPtr<UFloorRespawnComponent> Respawn;

	/** タイトル・スロット・ポーズ・ロード表示・操作ガイドと世界の停止（LF-FLW-001〜005 / 011 / 013） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LostFloor")
	TObjectPtr<UFloorScreenFlowComponent> ScreenFlow;

	/** カメラと自キャラの間の壁を切り欠く（LF-PLY-001, 05 Q-24） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "LostFloor")
	TObjectPtr<UFloorCameraCutawayComponent> CameraCutaway;

	/** 三人称追従カメラの設定を上書きする（LF-PLY-001）。壁はカメラを押し戻さず、遮る壁は切り欠いて見せる */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LostFloor|Camera")
	bool bOverrideCamera = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LostFloor|Camera", meta = (EditCondition = "bOverrideCamera"))
	float CameraArmLength = 500.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LostFloor|Camera", meta = (EditCondition = "bOverrideCamera"))
	FVector2D CameraPitchRange = FVector2D(-75.f, 5.f);

	/** 開始時のカメラピッチ */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LostFloor|Camera", meta = (EditCondition = "bOverrideCamera"))
	float InitialCameraPitch = -30.f;

protected:

	/** Input Mapping Contexts */
	UPROPERTY(EditAnywhere, Category ="Input|Input Mappings")
	TArray<UInputMappingContext*> DefaultMappingContexts;

	/** Input Mapping Contexts */
	UPROPERTY(EditAnywhere, Category="Input|Input Mappings")
	TArray<UInputMappingContext*> MobileExcludedMappingContexts;

	/** Mobile controls widget to spawn */
	UPROPERTY(EditAnywhere, Category="Input|Touch Controls")
	TSubclassOf<UUserWidget> MobileControlsWidgetClass;

	/** Pointer to the mobile controls widget */
	UPROPERTY()
	TObjectPtr<UUserWidget> MobileControlsWidget;

	/** If true, the player will use UMG touch controls even if not playing on mobile platforms */
	UPROPERTY(EditAnywhere, Config, Category = "Input|Touch Controls")
	bool bForceTouchControls = false;

	/** Gameplay initialization */
	virtual void BeginPlay() override;

	virtual void OnPossess(APawn* InPawn) override;

	/** Input mapping context setup */
	virtual void SetupInputComponent() override;

	/** Returns true if the player should use UMG touch controls */
	bool ShouldUseTouchControls() const;

};
