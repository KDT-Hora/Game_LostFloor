// LOST FLOOR - 歩行・走行・しゃがみ

#include "Gameplay/FloorPlayerMovementComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Components/CapsuleComponent.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"

UFloorPlayerMovementComponent::UFloorPlayerMovementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

ACharacter* UFloorPlayerMovementComponent::GetCharacter() const
{
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	return PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
}

void UFloorPlayerMovementComponent::SetupInput(UInputComponent* InputComponent)
{
	if (!MappingContext)
	{
		RunAction = NewObject<UInputAction>(this, TEXT("IA_Run"));
		RunAction->ValueType = EInputActionValueType::Boolean;
		CrouchAction = NewObject<UInputAction>(this, TEXT("IA_Crouch"));
		CrouchAction->ValueType = EInputActionValueType::Boolean;
		MappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_FloorMovement"));
		MappingContext->MapKey(RunAction, EKeys::LeftShift);
		MappingContext->MapKey(RunAction, EKeys::Gamepad_LeftThumbstick);
		MappingContext->MapKey(CrouchAction, EKeys::C);
		MappingContext->MapKey(CrouchAction, EKeys::LeftControl);
		MappingContext->MapKey(CrouchAction, EKeys::Gamepad_RightThumbstick);
	}
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	if (PC && PC->GetLocalPlayer())
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			Subsystem->AddMappingContext(MappingContext, 1);
		}
	}
	if (UEnhancedInputComponent* Enhanced = Cast<UEnhancedInputComponent>(InputComponent))
	{
		// 走行は押している間だけ（LF-PLY-003「入力中に走行」）
		Enhanced->BindAction(RunAction, ETriggerEvent::Started, this, &UFloorPlayerMovementComponent::HandleRunStarted);
		Enhanced->BindAction(RunAction, ETriggerEvent::Completed, this, &UFloorPlayerMovementComponent::HandleRunCompleted);
		Enhanced->BindAction(CrouchAction, ETriggerEvent::Started, this, &UFloorPlayerMovementComponent::ToggleCrouch);
	}
}

void UFloorPlayerMovementComponent::ConfigureCharacter(ACharacter* Character)
{
	if (!Character)
	{
		return;
	}
	UCharacterMovementComponent* Move = Character->GetCharacterMovement();
	Move->GetNavAgentPropertiesRef().bCanCrouch = true;
	Move->SetCrouchedHalfHeight(CrouchedHalfHeight);
	ApplySpeed();
}

void UFloorPlayerMovementComponent::SetRunning(bool bInRunning)
{
	bRunning = bInRunning;
	ApplySpeed();
}

void UFloorPlayerMovementComponent::ToggleCrouch()
{
	ACharacter* Character = GetCharacter();
	if (!Character)
	{
		return;
	}
	if (Character->bIsCrouched)
	{
		Character->UnCrouch(); // 頭上に余裕がなければ立たない（CharacterMovement が判定）
	}
	else
	{
		Character->Crouch();
	}
}

void UFloorPlayerMovementComponent::SetSpeedModifier(FName Key, float Multiplier)
{
	SpeedModifiers.Add(Key, Multiplier);
	ApplySpeed();
}

float UFloorPlayerMovementComponent::GetTargetSpeed() const
{
	const ACharacter* Character = GetCharacter();
	float Speed = (Character && Character->bIsCrouched) ? CrouchSpeed : (bRunning ? RunSpeed : WalkSpeed);
	for (const TPair<FName, float>& Pair : SpeedModifiers)
	{
		Speed *= Pair.Value;
	}
	return Speed;
}

void UFloorPlayerMovementComponent::ApplySpeed()
{
	if (ACharacter* Character = GetCharacter())
	{
		UCharacterMovementComponent* Move = Character->GetCharacterMovement();
		const float Target = GetTargetSpeed();
		Move->MaxWalkSpeed = Target;
		Move->MaxWalkSpeedCrouched = Target;
	}
}

void UFloorPlayerMovementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ApplySpeed(); // しゃがみの切替（CharacterMovement 側で遅れて確定する）にも追従する
}
