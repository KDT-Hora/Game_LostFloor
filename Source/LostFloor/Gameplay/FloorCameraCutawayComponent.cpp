// LOST FLOOR - カメラ遮蔽の壁切り欠き

#include "Gameplay/FloorCameraCutawayComponent.h"
#include "Structure/FloorModule.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/Character.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/PlayerController.h"
#include "EngineUtils.h"

UFloorCameraCutawayComponent::UFloorCameraCutawayComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork; // カメラ位置が決まった後
}

int32 UFloorCameraCutawayComponent::UpdateCutaway(const FVector& CameraLocation, const FVector& TargetLocation)
{
	int32 Total = 0;
	for (TActorIterator<AFloorModule> It(GetWorld()); It; ++It)
	{
		Total += It->UpdateCutaway(CameraLocation, TargetLocation);
	}
	return Total;
}

int32 UFloorCameraCutawayComponent::UpdateUpperLevels(float WorldFootZ)
{
	int32 Total = 0;
	for (TActorIterator<AFloorModule> It(GetWorld()); It; ++It)
	{
		Total += It->UpdateUpperLevelCut(WorldFootZ, UpperLevelMargin);
	}
	return Total;
}

void UFloorCameraCutawayComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!bEnabled || !Pawn || !PC->PlayerCameraManager)
	{
		UpdateCutaway(FVector::ZeroVector, FVector::ZeroVector);
		UpdateUpperLevels(TNumericLimits<float>::Max() * 0.5f);
		return;
	}
	UpdateCutaway(PC->PlayerCameraManager->GetCameraLocation(), Pawn->GetActorLocation() + FVector(0.f, 0.f, TargetHeightOffset));
	const ACharacter* Character = Cast<ACharacter>(Pawn);
	const float HalfHeight = Character && Character->GetCapsuleComponent() ? Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 0.f;
	UpdateUpperLevels(bHideUpperLevels ? Pawn->GetActorLocation().Z - HalfHeight : TNumericLimits<float>::Max() * 0.5f);
}

void UFloorCameraCutawayComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GetWorld())
	{
		UpdateCutaway(FVector::ZeroVector, FVector::ZeroVector);
		UpdateUpperLevels(TNumericLimits<float>::Max() * 0.5f);
	}
	Super::EndPlay(EndPlayReason);
}
