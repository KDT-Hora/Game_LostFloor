// Copyright Epic Games, Inc. All Rights Reserved.


#include "LostFloorPlayerController.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "InputMappingContext.h"
#include "Blueprint/UserWidget.h"
#include "LostFloor.h"
#include "Gameplay/FloorInteractionComponent.h"
#include "Gameplay/FloorPlayerMovementComponent.h"
#include "Gameplay/FloorCameraCutawayComponent.h"
#include "Gameplay/FloorScannerComponent.h"
#include "Gameplay/FloorMapComponent.h"
#include "Gameplay/FloorRespawnComponent.h"
#include "Gameplay/FloorScreenFlowComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/SpringArmComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Widgets/Input/SVirtualJoystick.h"

ALostFloorPlayerController::ALostFloorPlayerController()
{
	Interaction = CreateDefaultSubobject<UFloorInteractionComponent>(TEXT("Interaction"));
	Movement = CreateDefaultSubobject<UFloorPlayerMovementComponent>(TEXT("Movement"));
	CameraCutaway = CreateDefaultSubobject<UFloorCameraCutawayComponent>(TEXT("CameraCutaway"));
	Scanner = CreateDefaultSubobject<UFloorScannerComponent>(TEXT("Scanner"));
	Map = CreateDefaultSubobject<UFloorMapComponent>(TEXT("Map"));
	Respawn = CreateDefaultSubobject<UFloorRespawnComponent>(TEXT("Respawn"));
	ScreenFlow = CreateDefaultSubobject<UFloorScreenFlowComponent>(TEXT("ScreenFlow"));
}

void ALostFloorPlayerController::BeginPlay()
{
	Super::BeginPlay();

	// only spawn touch controls on local player controllers
	if (ShouldUseTouchControls() && IsLocalPlayerController())
	{
		// spawn the mobile controls widget
		MobileControlsWidget = CreateWidget<UUserWidget>(this, MobileControlsWidgetClass);

		if (MobileControlsWidget)
		{
			// add the controls to the player screen
			MobileControlsWidget->AddToPlayerScreen(0);

		} else {

			UE_LOG(LogLostFloor, Error, TEXT("Could not spawn mobile controls widget."));

		}

	}
}

void ALostFloorPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	// only add IMCs for local player controllers
	if (IsLocalPlayerController())
	{
		// Add Input Mapping Contexts
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
		{
			for (UInputMappingContext* CurrentContext : DefaultMappingContexts)
			{
				Subsystem->AddMappingContext(CurrentContext, 0);
			}

			// only add these IMCs if we're not using mobile touch input
			if (!ShouldUseTouchControls())
			{
				for (UInputMappingContext* CurrentContext : MobileExcludedMappingContexts)
				{
					Subsystem->AddMappingContext(CurrentContext, 0);
				}
			}
		}

		Interaction->SetupInput(InputComponent);
		Movement->SetupInput(InputComponent);
		Scanner->SetupInput(InputComponent);
	}
}

bool ALostFloorPlayerController::ShouldUseTouchControls() const
{
	// are we on a mobile platform? Should we force touch?
	return SVirtualJoystick::ShouldDisplayTouchInterface() || bForceTouchControls;
}

void ALostFloorPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	Movement->ConfigureCharacter(Cast<ACharacter>(InPawn));
	if (!bOverrideCamera || !InPawn)
	{
		return;
	}
	if (USpringArmComponent* Boom = InPawn->FindComponentByClass<USpringArmComponent>())
	{
		Boom->TargetArmLength = CameraArmLength;
		Boom->bDoCollisionTest = false; // 遮る壁は切り欠きで見せる（05 Q-24）
	}
	if (PlayerCameraManager)
	{
		PlayerCameraManager->ViewPitchMin = CameraPitchRange.X;
		PlayerCameraManager->ViewPitchMax = CameraPitchRange.Y;
	}
	SetControlRotation(FRotator(InitialCameraPitch, InPawn->GetActorRotation().Yaw, 0.f));
}
