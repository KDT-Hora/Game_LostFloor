// LOST FLOOR - 構造解析装置（スキャン）と進入判定

#include "Gameplay/FloorScannerComponent.h"
#include "Gameplay/FloorScreenFlowComponent.h"
#include "Gameplay/FloorExplorationSubsystem.h"
#include "Gameplay/FloorPlayerMovementComponent.h"
#include "Gameplay/FloorText.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorModule.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "EngineUtils.h"

namespace
{
	const FName ScanSpeedKey(TEXT("Scan"));
}

UFloorScannerComponent::UFloorScannerComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UFloorScannerComponent::SetupInput(UInputComponent* InputComponent)
{
	if (!MappingContext)
	{
		ScanAction = NewObject<UInputAction>(this, TEXT("IA_Scan"));
		ScanAction->ValueType = EInputActionValueType::Boolean;
		MappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_FloorScan"));
		MappingContext->MapKey(ScanAction, EKeys::F);
		MappingContext->MapKey(ScanAction, EKeys::Gamepad_FaceButton_Top);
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
		Enhanced->BindActionValueLambda(ScanAction, ETriggerEvent::Started, [this](const FInputActionValue&) { StartScan(); });
	}
}

AFloorStructureManager* UFloorScannerComponent::FindManagerOf(FName ModuleId) const
{
	for (TActorIterator<AFloorStructureManager> It(GetWorld()); It; ++It)
	{
		if (It->FindModule(ModuleId))
		{
			return *It;
		}
	}
	return nullptr;
}

FName UFloorScannerComponent::GetCurrentModule(AFloorStructureManager*& OutManager) const
{
	OutManager = nullptr;
	for (TActorIterator<AFloorStructureManager> It(GetWorld()); It; ++It)
	{
		const FName Module = It->GetPlayerModule();
		if (!Module.IsNone())
		{
			OutManager = *It;
			return Module;
		}
	}
	return NAME_None;
}

void UFloorScannerComponent::UpdateEntered()
{
	AFloorStructureManager* Manager = nullptr;
	const FName Current = GetCurrentModule(Manager);
	if (!Current.IsNone())
	{
		GetWorld()->GetSubsystem<UFloorExplorationSubsystem>()->MarkEntered(Current);
	}
}

bool UFloorScannerComponent::StartScan()
{
	if (IsScanning() || UFloorScreenFlowComponent::IsGameplayInputBlocked(Cast<AController>(GetOwner())))
	{
		return false;
	}
	for (TActorIterator<AFloorStructureManager> It(GetWorld()); It; ++It)
	{
		if (It->IsStructureChanging())
		{
			return false; // 構造変更中は接続状態が確定していない（LF-MOV-014）
		}
	}
	ScanRemaining = FMath::Max(ScanDuration, KINDA_SMALL_NUMBER);
	SetSlowdown(true);
	return true;
}

TArray<FName> UFloorScannerComponent::FindScanTargets() const
{
	TArray<FName> Targets;
	AFloorStructureManager* Manager = nullptr;
	const FName Current = GetCurrentModule(Manager);
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (Current.IsNone() || !Manager || !Pawn)
	{
		return Targets;
	}
	for (const TPair<FName, TObjectPtr<AFloorModule>>& Pair : Manager->GetModules())
	{
		const bool bNear = FVector::Dist(Pawn->GetActorLocation(), Pair.Value->GetActorLocation()) <= ScanRadius;
		if (Pair.Key == Current || (bNear && Manager->IsModulePhysicallyConnected(Current, Pair.Key)))
		{
			Targets.Add(Pair.Key);
		}
	}
	return Targets;
}

TArray<FName> UFloorScannerComponent::CompleteScanNow()
{
	ScanRemaining = 0.f;
	SetSlowdown(false);
	LastScanned = FindScanTargets();
	UFloorExplorationSubsystem* Exploration = GetWorld()->GetSubsystem<UFloorExplorationSubsystem>();
	for (const FName& Id : LastScanned)
	{
		Exploration->MarkScanned(Id);
	}
	ResultRemaining = ResultDisplayTime;
	UE_LOG(LogFloorStructure, Log, TEXT("[Scan] Modules=%s"), *FString::JoinBy(LastScanned, TEXT(","), [](const FName& N) { return N.ToString(); }));
	OnScanCompleted.Broadcast(LastScanned);
	return LastScanned;
}

FFloorModuleScanInfo UFloorScannerComponent::DescribeModule(FName ModuleId) const
{
	FFloorModuleScanInfo Info;
	Info.ModuleId = ModuleId;
	const AFloorStructureManager* Manager = FindManagerOf(ModuleId);
	const AFloorModule* Module = Manager ? Manager->FindModule(ModuleId) : nullptr;
	if (!Module)
	{
		return Info;
	}
	Info.Purpose = Module->Purpose;
	Info.bMovable = Module->bIsMovable;
	Info.bAnchored = Manager->IsAnchored(ModuleId);
	Manager->GetModulePower(ModuleId, Info.PowerNodes, Info.PoweredNodes);
	for (const FFloorConnectorStatus& Status : Manager->GetConnectorStatuses())
	{
		if (Status.ModuleId == ModuleId)
		{
			FFloorScannedConnector& Entry = Info.Connectors.AddDefaulted_GetRef();
			Entry.ConnectorId = Status.ConnectorId;
			Entry.State = Status.State;
			Entry.PartnerModule = Status.PartnerModule;
		}
	}
	return Info;
}

FText UFloorScannerComponent::GetResultText() const
{
	if (!IsShowingResult())
	{
		return FText::GetEmpty();
	}
	TArray<FText> Lines;
	Lines.Add(FText::Format(FloorText::Get(TEXT("UI_ScanHeader")), FText::AsNumber(LastScanned.Num())));
	for (const FName& Id : LastScanned)
	{
		const FFloorModuleScanInfo Info = DescribeModule(Id);
		Lines.Add(FText::Format(FloorText::Get(TEXT("UI_ScanModule")), FloorText::ForModule(Id),
			Info.Purpose.IsEmpty() ? FloorText::Get(TEXT("UI_Unknown")) : Info.Purpose));
		const FText Move = Info.bMovable
			? FloorText::Get(Info.bAnchored ? TEXT("UI_MovableAnchored") : TEXT("UI_Movable"))
			: FloorText::Get(TEXT("UI_FixedModule"));
		const FText Power = Info.PowerNodes == 0 ? FloorText::Get(TEXT("UI_PowerNone"))
			: (Info.PoweredNodes > 0 ? FText::Format(FloorText::Get(TEXT("UI_PowerActive")), FText::AsNumber(Info.PoweredNodes), FText::AsNumber(Info.PowerNodes))
				: FloorText::Get(TEXT("UI_PowerInactive")));
		Lines.Add(FText::Format(FloorText::Get(TEXT("UI_ScanState")), Move, Power));
		for (const FFloorScannedConnector& Connector : Info.Connectors)
		{
			const FText State = FloorText::ForEnum(TEXT("LINK_"), Connector.State);
			Lines.Add(Connector.PartnerModule.IsNone()
				? FText::Format(FloorText::Get(TEXT("UI_ScanConnector")), FText::FromName(Connector.ConnectorId), State)
				: FText::Format(FloorText::Get(TEXT("UI_ScanConnectorTo")), FText::FromName(Connector.ConnectorId), State, FloorText::ForModule(Connector.PartnerModule)));
		}
	}
	return FText::Join(FText::FromString(TEXT("\n")), Lines);
}

void UFloorScannerComponent::SetSlowdown(bool bOn)
{
	if (UFloorPlayerMovementComponent* Movement = GetOwner()->FindComponentByClass<UFloorPlayerMovementComponent>())
	{
		if (bOn)
		{
			Movement->SetSpeedModifier(ScanSpeedKey, ScanSpeedMultiplier);
		}
		else
		{
			Movement->ClearSpeedModifier(ScanSpeedKey);
		}
	}
}

void UFloorScannerComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UpdateEntered();
	if (ScanRemaining > 0.f)
	{
		ScanRemaining -= DeltaTime;
		if (ScanRemaining <= 0.f)
		{
			CompleteScanNow();
		}
	}
	if (ResultRemaining > 0.f)
	{
		ResultRemaining -= DeltaTime;
	}
}

void UFloorScannerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	SetSlowdown(false);
	Super::EndPlay(EndPlayReason);
}
