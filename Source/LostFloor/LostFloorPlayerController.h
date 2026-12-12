// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "LostFloorPlayerController.generated.h"

class UInputMappingContext;
class UUserWidget;
class UFloorInteractionComponent;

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

	/** 見下ろしカメラ: 壁（高さ400）越しに構造変化が見えるよう、アーム長とピッチ範囲を上書きする（ブロックアウト用, 05_仕様確認事項 Q-20） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LostFloor|Camera")
	bool bOverrideCamera = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LostFloor|Camera", meta = (EditCondition = "bOverrideCamera"))
	float CameraArmLength = 900.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "LostFloor|Camera", meta = (EditCondition = "bOverrideCamera"))
	FVector2D CameraPitchRange = FVector2D(-88.f, -62.f);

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
