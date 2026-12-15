// LOST FLOOR - 構造マップ画面

#include "Gameplay/FloorMapComponent.h"
#include "Gameplay/SFloorStructureMap.h"
#include "Gameplay/FloorExplorationSubsystem.h"
#include "Gameplay/FloorInteractionComponent.h"
#include "Gameplay/FloorScreenFlowComponent.h"
#include "Gameplay/FloorText.h"
#include "Structure/FloorStructureManager.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "EngineUtils.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"

UFloorMapComponent::UFloorMapComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bTickEvenWhenPaused = true;
}

void UFloorMapComponent::BeginPlay()
{
	Super::BeginPlay();
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	if (bShowDefaultWidget && PC && PC->IsLocalPlayerController() && GetWorld()->GetGameViewport())
	{
		TWeakObjectPtr<UFloorMapComponent> Weak(this);
		Widget = SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.01f, 0.015f, 0.03f, 1.f))
			.Visibility_Lambda([Weak]() { return Weak.IsValid() && Weak->IsMapOpen() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SNew(SFloorStructureMap)
					.Scene_Lambda([Weak]() { return Weak.IsValid() ? &Weak->GetScene() : nullptr; })
					.Camera_Lambda([Weak]() { return Weak.IsValid() ? &Weak->GetCamera() : nullptr; })
				]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(24.f)
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 13))
					.Text_Lambda([Weak]() { return Weak.IsValid() ? Weak->GetHeaderText() : FText::GetEmpty(); })
				]
			];
		GetWorld()->GetGameViewport()->AddViewportWidgetContent(Widget.ToSharedRef(), 20);
	}
}

void UFloorMapComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CloseMap(); // 入力停止を残さない（LF-PLY-008）
	if (Widget.IsValid() && GetWorld() && GetWorld()->GetGameViewport())
	{
		GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(Widget.ToSharedRef());
	}
	Widget.Reset();
	Super::EndPlay(EndPlayReason);
}

AFloorStructureManager* UFloorMapComponent::FindManager() const
{
	AFloorStructureManager* First = nullptr;
	for (TActorIterator<AFloorStructureManager> It(GetWorld()); It; ++It)
	{
		if (!It->GetPlayerModule().IsNone())
		{
			return *It; // プレイヤーのいる区画を優先
		}
		First = First ? First : *It;
	}
	return First;
}

void UFloorMapComponent::OpenMap()
{
	if (bOpen)
	{
		return;
	}
	APlayerController* PC = Cast<APlayerController>(GetOwner());
	const UFloorInteractionComponent* Interaction = GetOwner()->FindComponentByClass<UFloorInteractionComponent>();
	if (Interaction && Interaction->IsMenuOpen())
	{
		return; // 端末操作中は開かない
	}
	UFloorScreenFlowComponent* ScreenFlow = GetOwner()->FindComponentByClass<UFloorScreenFlowComponent>();
	if (ScreenFlow && ScreenFlow->IsFrontEndOpen())
	{
		return; // タイトル・ロード中は開かない
	}
	if (ScreenFlow)
	{
		ScreenFlow->AddPauseReason(TEXT("Map")); // マップを開いても世界は進まない（LF-FLW-005）
	}
	bOpen = true;
	RefreshScene();
	// プレイヤーのいる階層・位置を中心に開く
	if (Scene.PlayerLocation.IsSet())
	{
		Camera.Focus = Scene.PlayerLocation.GetValue();
	}
	if (const FFloorMapViewModule* Here = Scene.Modules.FindByPredicate([](const FFloorMapViewModule& M) { return M.bPlayerHere; }))
	{
		Camera.SeparationPivotFloor = Here->Floor;
	}
	if (PC && !bIgnoringInput)
	{
		PC->SetIgnoreMoveInput(true);
		PC->SetIgnoreLookInput(true);
		bIgnoringInput = true;
	}
}

void UFloorMapComponent::CloseMap()
{
	bOpen = false;
	if (UFloorScreenFlowComponent* ScreenFlow = GetOwner() ? GetOwner()->FindComponentByClass<UFloorScreenFlowComponent>() : nullptr)
	{
		ScreenFlow->RemovePauseReason(TEXT("Map"));
	}
	APlayerController* PC = Cast<APlayerController>(GetOwner());
	if (bIgnoringInput)
	{
		if (PC)
		{
			PC->SetIgnoreMoveInput(false);
			PC->SetIgnoreLookInput(false);
		}
		bIgnoringInput = false;
	}
}

void UFloorMapComponent::ToggleMap()
{
	bOpen ? CloseMap() : OpenMap();
}

void UFloorMapComponent::CycleFloor(int32 Delta)
{
	Filter.SelectedFloor = FFloorMapPresenter::CycleFloor(Scene.Floors, Filter.SelectedFloor, Delta);
	ApplyCameraFilter();
	RefreshScene();
}

void UFloorMapComponent::ToggleHideOtherFloors()
{
	Filter.bHideOtherFloors = !Filter.bHideOtherFloors;
	ApplyCameraFilter();
	RefreshScene();
}

void UFloorMapComponent::ApplyCameraFilter()
{
	// 階層を選んだら選択階層を基準に上下を広げる（LF-UI-013）
	Camera.FloorSeparation = Filter.SelectedFloor == INDEX_NONE ? 0.f : FloorSeparation;
	if (Filter.SelectedFloor != INDEX_NONE)
	{
		Camera.SeparationPivotFloor = Filter.SelectedFloor;
		Camera.Focus.Z = Scene.Grid.Origin.Z + Filter.SelectedFloor * Scene.Grid.VerticalSlotPitch;
	}
}

void UFloorMapComponent::ResetView()
{
	Camera.ResetNorth();
	if (Scene.PlayerLocation.IsSet())
	{
		Camera.Focus = Scene.PlayerLocation.GetValue();
	}
}

void UFloorMapComponent::RefreshScene()
{
	AFloorStructureManager* Manager = FindManager();
	if (!Manager)
	{
		Scene = FFloorMapViewScene();
		return;
	}
	Filter.PlayerModule = Manager->GetPlayerModule();
	const UFloorExplorationSubsystem* Exploration = GetWorld()->GetSubsystem<UFloorExplorationSubsystem>();
	Scene = FFloorMapPresenter::Build(Manager->GetMapState(),
		[Exploration](FName Id) { return Exploration ? Exploration->GetDiscovery(Id) : FFloorModuleDiscovery(); }, Filter);
	Camera.VerticalSlotPitch = Scene.Grid.VerticalSlotPitch;
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	if (const APawn* Pawn = PC ? PC->GetPawn() : nullptr)
	{
		Scene.PlayerLocation = Pawn->GetActorLocation() - FVector(0.f, 0.f, Pawn->GetDefaultHalfHeight());
	}
}

FText UFloorMapComponent::GetHeaderText() const
{
	const FText Floor = Filter.SelectedFloor == INDEX_NONE
		? FloorText::Get(TEXT("MAP_AllFloors"))
		: FText::Format(FloorText::Get(TEXT("MAP_Floor")), FText::AsNumber(Filter.SelectedFloor + 1));
	const FText Mode = FloorText::Get(Filter.bHideOtherFloors ? TEXT("MAP_ModeHide") : TEXT("MAP_ModeFade"));
	return FText::Format(FloorText::Get(TEXT("MAP_Header")), Floor, Mode);
}

void UFloorMapComponent::HandleInput(float DeltaTime)
{
	APlayerController* PC = Cast<APlayerController>(GetOwner());
	if (!PC || !PC->PlayerInput)
	{
		return;
	}
	auto Pressed = [PC](const FKey& Key) { return PC->WasInputKeyJustPressed(Key); };

	if (Pressed(EKeys::M) || Pressed(EKeys::Tab) || Pressed(EKeys::Gamepad_Special_Left))
	{
		ToggleMap();
		return;
	}
	if (!bOpen)
	{
		return;
	}
	if (Pressed(EKeys::Escape) || Pressed(EKeys::Gamepad_FaceButton_Right))
	{
		CloseMap();
		return;
	}

	// 階層・表示切替（LF-UI-012 / LF-UI-013）
	if (Pressed(EKeys::E) || Pressed(EKeys::Gamepad_DPad_Up)) { CycleFloor(1); }
	if (Pressed(EKeys::Q) || Pressed(EKeys::Gamepad_DPad_Down)) { CycleFloor(-1); }
	if (Pressed(EKeys::R) || Pressed(EKeys::Gamepad_RightThumbstick)) { ResetView(); }
	if (Pressed(EKeys::X) || Pressed(EKeys::Gamepad_FaceButton_Left)) { ToggleHideOtherFloors(); }

	// マウス: 右ドラッグ 回転 / 中ドラッグ パン / ホイール ズーム
	float MouseX = 0.f, MouseY = 0.f;
	PC->GetInputMouseDelta(MouseX, MouseY);
	const float PixelScale = 10.f; // マウス差分（約 1/10 px 単位）→ px
	if (PC->IsInputKeyDown(EKeys::RightMouseButton))
	{
		Camera.Rotate(MouseX * PixelScale * MouseRotateSpeed, MouseY * PixelScale * MouseRotateSpeed);
	}
	if (PC->IsInputKeyDown(EKeys::MiddleMouseButton))
	{
		Camera.PanByScreen(FVector2D(MouseX, -MouseY) * PixelScale);
	}
	if (Pressed(EKeys::MouseScrollUp)) { Camera.ZoomBy(1.15f); }
	if (Pressed(EKeys::MouseScrollDown)) { Camera.ZoomBy(1.f / 1.15f); }

	// パッド: 右スティック 回転 / 左スティック パン / トリガー ズーム
	const float RX = PC->GetInputAnalogKeyState(EKeys::Gamepad_RightX);
	const float RY = PC->GetInputAnalogKeyState(EKeys::Gamepad_RightY);
	Camera.Rotate(RX * StickRotateSpeed * DeltaTime, RY * StickRotateSpeed * DeltaTime);
	const float LX = PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftX);
	const float LY = PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftY);
	Camera.PanByScreen(FVector2D(-LX, LY) * StickPanSpeed * DeltaTime);
	// キーボードのパン（WASD）
	const FVector2D Keys(
		(PC->IsInputKeyDown(EKeys::D) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::A) ? 1.f : 0.f),
		(PC->IsInputKeyDown(EKeys::W) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::S) ? 1.f : 0.f));
	Camera.PanByScreen(FVector2D(-Keys.X, Keys.Y) * StickPanSpeed * DeltaTime);
	const float Zoom = PC->GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis) - PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftTriggerAxis);
	if (!FMath::IsNearlyZero(Zoom))
	{
		Camera.ZoomBy(FMath::Pow(2.f, Zoom * DeltaTime));
	}
}

void UFloorMapComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	HandleInput(DeltaTime);
	if (bOpen)
	{
		RefreshScene();
	}
}
