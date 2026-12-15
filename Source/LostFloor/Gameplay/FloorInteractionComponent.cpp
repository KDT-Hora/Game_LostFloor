// LOST FLOOR - プレイヤーの端末操作・画面表示の状態

#include "Gameplay/FloorInteractionComponent.h"
#include "Gameplay/FloorInteractable.h"
#include "Gameplay/FloorTerminals.h"
#include "Gameplay/FloorText.h"
#include "Gameplay/FloorProgress.h"
#include "Gameplay/FloorScannerComponent.h"
#include "Gameplay/FloorMapComponent.h"
#include "Gameplay/SFloorStructureMap.h"
#include "Widgets/SBoxPanel.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorLayoutData.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "EngineUtils.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Save/FloorSaveSubsystem.h"
#include "Structure/FloorStructureEvent.h"
#include "Styling/CoreStyle.h"

namespace
{
	/** 既定 HUD（Slate）。表示の中身は UFloorInteractionComponent から毎フレーム引く */
	TSharedRef<SWidget> MakeDefaultHud(UFloorInteractionComponent* Owner)
	{
		TWeakObjectPtr<UFloorInteractionComponent> Weak(Owner);
		auto Font = [](int32 Size) { return FCoreStyle::GetDefaultFontStyle("Regular", Size); };
		auto Visible = [Weak](TFunction<bool(const UFloorInteractionComponent&)> Pred)
		{
			return TAttribute<EVisibility>::CreateLambda([Weak, Pred]()
			{
				return Weak.IsValid() && Pred(*Weak) ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
			});
		};
		auto TextOf = [Weak](FText (UFloorInteractionComponent::*Getter)() const)
		{
			return TAttribute<FText>::CreateLambda([Weak, Getter]() { return Weak.IsValid() ? ((*Weak).*Getter)() : FText::GetEmpty(); });
		};
		const FSlateBrush* Panel = FCoreStyle::Get().GetBrush("WhiteBrush");
		const FLinearColor PanelColor(0.f, 0.f, 0.f, 0.6f);

		return SNew(SOverlay).Visibility(EVisibility::HitTestInvisible)
			// 目的
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(32.f)
			[
				SNew(STextBlock).Font(Font(16)).ShadowOffset(FVector2D(1, 1)).Text(TextOf(&UFloorInteractionComponent::GetObjectiveText))
			]
			// 構造変更中 (LF-MOV-014)
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.f, 32.f)
			[
				SNew(SBorder).BorderImage(Panel).BorderBackgroundColor(FLinearColor(0.6f, 0.35f, 0.f, 0.75f)).Padding(16.f, 8.f)
				.Visibility(Visible([](const UFloorInteractionComponent& C) { return C.IsAnyStructureChanging(); }))
				[
					SNew(STextBlock).Font(Font(18)).Text(FloorText::Get(TEXT("UI_StructureChanging")))
				]
			]
			// 構造制御端末のメニュー (LF-LAY-015)
			+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(48.f)
			[
				SNew(SBorder).BorderImage(Panel).BorderBackgroundColor(PanelColor).Padding(20.f)
				.Visibility(Visible([](const UFloorInteractionComponent& C) { return C.IsMenuOpen(); }))
				[
					SNew(SBox).MinDesiredWidth(520.f).MaxDesiredWidth(640.f)
					[
						SNew(SVerticalBox)
						// 現在 / 変更後の比較マップ（LF-UI-006 / LF-UI-007）
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 12.f, 0.f)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(STextBlock).Font(Font(12)).Text(FloorText::Get(TEXT("MAP_Current")))
								]
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(SBorder).BorderImage(Panel).BorderBackgroundColor(FLinearColor(0.01f, 0.015f, 0.03f, 1.f)).Padding(0.f)
									[
										SNew(SBox).WidthOverride(UFloorInteractionComponent::PreviewMapWidth).HeightOverride(UFloorInteractionComponent::PreviewMapHeight)
										[
											SNew(SFloorStructureMap).ShowLegend(false)
											.Scene_Lambda([Weak]() { return Weak.IsValid() ? &Weak->GetPreviewCurrent() : nullptr; })
											.Camera_Lambda([Weak]() { return Weak.IsValid() ? &Weak->GetPreviewCamera() : nullptr; })
										]
									]
								]
							]
							+ SHorizontalBox::Slot().AutoWidth()
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(STextBlock).Font(Font(12)).Text(TextOf(&UFloorInteractionComponent::GetPreviewAfterCaption))
								]
								+ SVerticalBox::Slot().AutoHeight()
								[
									SNew(SBorder).BorderImage(Panel).BorderBackgroundColor(FLinearColor(0.01f, 0.015f, 0.03f, 1.f)).Padding(0.f)
									[
										SNew(SBox).WidthOverride(UFloorInteractionComponent::PreviewMapWidth).HeightOverride(UFloorInteractionComponent::PreviewMapHeight)
										[
											SNew(SFloorStructureMap).ShowLegend(false)
											.Scene_Lambda([Weak]() { return Weak.IsValid() && Weak->HasAfterPreview() ? &Weak->GetPreviewAfter() : nullptr; })
											.Camera_Lambda([Weak]() { return Weak.IsValid() ? &Weak->GetPreviewCamera() : nullptr; })
										]
									]
								]
							]
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Font(Font(16)).AutoWrapText(true).Text(TextOf(&UFloorInteractionComponent::GetMenuText))
						]
					]
				]
			]
			// スキャン結果（LF-SCN-003/004）
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(32.f)
			[
				SNew(SBorder).BorderImage(Panel).BorderBackgroundColor(PanelColor).Padding(16.f)
				.Visibility(Visible([](const UFloorInteractionComponent& C) { return !C.GetScanResultText().IsEmpty() && !C.IsMenuOpen(); }))
				[
					SNew(SBox).MaxDesiredWidth(460.f)
					[
						SNew(STextBlock).Font(Font(13)).AutoWrapText(true).Text(TextOf(&UFloorInteractionComponent::GetScanResultText))
					]
				]
			]
			// スキャン中
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0.f, 120.f, 0.f, 0.f)
			[
				SNew(STextBlock).Font(Font(18)).ShadowOffset(FVector2D(1, 1)).Text(TextOf(&UFloorInteractionComponent::GetScanProgressText))
			]
			// 一時メッセージ
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0.f, 0.f, 0.f, 160.f)
			[
				SNew(STextBlock).Font(Font(18)).ShadowOffset(FVector2D(1, 1)).Text(TextOf(&UFloorInteractionComponent::GetMessageText))
			]
			// 操作表示
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0.f, 0.f, 0.f, 96.f)
			[
				SNew(SBorder).BorderImage(Panel).BorderBackgroundColor(PanelColor).Padding(16.f, 8.f)
				.Visibility(Visible([](const UFloorInteractionComponent& C) { return !C.GetPromptText().IsEmpty(); }))
				[
					SNew(STextBlock).Font(Font(18)).Text(TextOf(&UFloorInteractionComponent::GetPromptText))
				]
			]
			// 自動構造変更の予兆・延期（LF-AUT-002 / 004, LF-UI-009）
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.f, 96.f)
			[
				SNew(SBorder).BorderImage(Panel).BorderBackgroundColor(FLinearColor(0.55f, 0.3f, 0.f, 0.85f)).Padding(16.f, 8.f)
				.Visibility(Visible([](const UFloorInteractionComponent& C) { return AFloorStructureEvent::FindDisplayed(C.GetWorld()) != nullptr; }))
				[
					SNew(STextBlock).Font(Font(18)).Text(TAttribute<FText>::CreateLambda([Weak]()
					{
						const AFloorStructureEvent* Event = Weak.IsValid() ? AFloorStructureEvent::FindDisplayed(Weak->GetWorld()) : nullptr;
						return Event ? Event->GetHudText() : FText::GetEmpty();
					}))
				]
			]
			// 保存通知（LF-SAV-009: 小さく右上に 2 秒）
			+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(32.f)
			[
				SNew(SBorder).BorderImage(Panel).BorderBackgroundColor(PanelColor).Padding(12.f, 6.f)
				.Visibility(Visible([](const UFloorInteractionComponent& C)
				{
					const UFloorSaveSubsystem* Save = C.GetWorld() ? C.GetWorld()->GetSubsystem<UFloorSaveSubsystem>() : nullptr;
					return Save && Save->GetSecondsSinceLastSave() < 2.f;
				}))
				[
					SNew(STextBlock).Font(Font(14)).Text(FloorText::Get(TEXT("UI_Saved")))
				]
			]
			// 完了 (LF-PUZ-012)
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBorder).BorderImage(Panel).BorderBackgroundColor(FLinearColor(0.f, 0.25f, 0.1f, 0.7f)).Padding(40.f, 20.f)
				.Visibility(Visible([](const UFloorInteractionComponent& C) { return C.IsCompleted(); }))
				[
					SNew(STextBlock).Font(Font(32)).Justification(ETextJustify::Center)
					.Text(FText::Format(FText::FromString(TEXT("{0}\n{1}")), FloorText::Get(TEXT("UI_Complete")), FloorText::Get(TEXT("UI_CompleteSub"))))
				]
			];
	}
}

UFloorInteractionComponent::UFloorInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

APawn* UFloorInteractionComponent::GetPawn() const
{
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	return PC ? PC->GetPawn() : nullptr;
}

void UFloorInteractionComponent::BeginPlay()
{
	Super::BeginPlay();
	BindWorldEvents();

	APlayerController* PC = Cast<APlayerController>(GetOwner());
	if (bShowDefaultHud && PC && PC->IsLocalPlayerController() && GetWorld()->GetGameViewport())
	{
		HudWidget = MakeDefaultHud(this);
		GetWorld()->GetGameViewport()->AddViewportWidgetContent(HudWidget.ToSharedRef(), 10);
	}
}

void UFloorInteractionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CloseMenu(); // 移動ロックを残さない（LF-PLY-008）
	if (HudWidget.IsValid() && GetWorld() && GetWorld()->GetGameViewport())
	{
		GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(HudWidget.ToSharedRef());
	}
	HudWidget.Reset();
	Super::EndPlay(EndPlayReason);
}

void UFloorInteractionComponent::BindWorldEvents()
{
	for (TActorIterator<AFloorStructureManager> It(GetWorld()); It; ++It)
	{
		It->OnLayoutApplied.AddUniqueDynamic(this, &UFloorInteractionComponent::HandleLayoutApplied);
		It->OnStructureChangeRolledBack.AddUniqueDynamic(this, &UFloorInteractionComponent::HandleRolledBack);
	}
	for (TActorIterator<AFloorGoal> It(GetWorld()); It; ++It)
	{
		It->OnGoalReached.AddUniqueDynamic(this, &UFloorInteractionComponent::HandleGoalReached);
	}
}

void UFloorInteractionComponent::CreateInputObjects()
{
	if (MappingContext)
	{
		return;
	}
	auto MakeAction = [this](const TCHAR* Name)
	{
		UInputAction* Action = NewObject<UInputAction>(this, Name);
		Action->ValueType = EInputActionValueType::Boolean;
		return Action;
	};
	InteractAction = MakeAction(TEXT("IA_Interact"));
	MenuUpAction = MakeAction(TEXT("IA_MenuUp"));
	MenuDownAction = MakeAction(TEXT("IA_MenuDown"));
	CancelAction = MakeAction(TEXT("IA_MenuCancel"));

	MappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_FloorInteract"));
	MappingContext->MapKey(InteractAction, EKeys::E);
	MappingContext->MapKey(InteractAction, EKeys::Gamepad_FaceButton_Left);
	MappingContext->MapKey(MenuUpAction, EKeys::Up);
	MappingContext->MapKey(MenuUpAction, EKeys::MouseScrollUp);
	MappingContext->MapKey(MenuUpAction, EKeys::Gamepad_DPad_Up);
	MappingContext->MapKey(MenuDownAction, EKeys::Down);
	MappingContext->MapKey(MenuDownAction, EKeys::MouseScrollDown);
	MappingContext->MapKey(MenuDownAction, EKeys::Gamepad_DPad_Down);
	MappingContext->MapKey(CancelAction, EKeys::Q);
	MappingContext->MapKey(CancelAction, EKeys::Escape);
	MappingContext->MapKey(CancelAction, EKeys::Gamepad_FaceButton_Right);
}

void UFloorInteractionComponent::SetupInput(UInputComponent* InputComponent)
{
	CreateInputObjects();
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
		Enhanced->BindAction(InteractAction, ETriggerEvent::Started, this, &UFloorInteractionComponent::Interact);
		Enhanced->BindAction(MenuUpAction, ETriggerEvent::Started, this, &UFloorInteractionComponent::HandleMenuUp);
		Enhanced->BindAction(MenuDownAction, ETriggerEvent::Started, this, &UFloorInteractionComponent::HandleMenuDown);
		Enhanced->BindAction(CancelAction, ETriggerEvent::Started, this, &UFloorInteractionComponent::CloseMenu);
	}
}

void UFloorInteractionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (MessageRemaining > 0.f)
	{
		MessageRemaining -= DeltaTime;
		if (MessageRemaining <= 0.f)
		{
			MessageText = FText::GetEmpty();
		}
	}

	UpdateFocus();

	if (AFloorStructureTerminal* Terminal = MenuTerminal.Get())
	{
		// 離れた・変更が始まったら閉じる
		if (Focused.Get() != Terminal)
		{
			CloseMenu();
		}
		else
		{
			SelectedIndex = FMath::Clamp(SelectedIndex, 0, FMath::Max(0, Terminal->GetEntryCount() - 1));
			SelectedPreview = Terminal->PreviewEntry(SelectedIndex);
			UpdateMapPreview();
		}
	}
}

void UFloorInteractionComponent::UpdateFocus()
{
	const APawn* Pawn = GetPawn();
	AFloorInteractable* Best = nullptr;
	if (Pawn)
	{
		const FVector From = Pawn->GetActorLocation();
		// 向き: プレイヤーが操作しているカメラの向き（なければ Pawn の向き）
		const AController* Controller = Pawn->GetController();
		const FVector Facing = FRotator(0.f, Controller ? Controller->GetControlRotation().Yaw : Pawn->GetActorRotation().Yaw, 0.f).Vector();
		FFloorInteractCandidate BestScore;
		for (TActorIterator<AFloorInteractable> It(GetWorld()); It; ++It)
		{
			AFloorInteractable* Candidate = *It;
			const FVector To = Candidate->GetActorLocation() + FVector(0.f, 0.f, 90.f);
			const float Dist = FVector::Dist2D(From, To);
			if (Dist > Candidate->InteractRadius || FMath::Abs(From.Z - To.Z) > 200.f)
			{
				continue;
			}
			// 壁越しには操作できない
			FHitResult Hit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(FloorInteract), false, Pawn);
			Params.AddIgnoredActor(Candidate);
			if (GetWorld()->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Params))
			{
				continue;
			}
			FFloorInteractCandidate Score;
			Score.Priority = Candidate->InteractPriority;
			Score.FacingDot = FVector::DotProduct(Facing, (To - From).GetSafeNormal2D());
			Score.Distance = Dist;
			if (!Best || Score.IsBetterThan(BestScore))
			{
				Best = Candidate;
				BestScore = Score;
			}
		}
	}
	Focused = Best;
}

void UFloorInteractionComponent::Interact()
{
	const UFloorMapComponent* Map = GetOwner()->FindComponentByClass<UFloorMapComponent>();
	if (Map && Map->IsMapOpen())
	{
		return; // マップ表示中の E は階層切替（LF-UI-012）
	}
	APawn* Pawn = GetPawn();
	APlayerController* PC = Cast<APlayerController>(GetOwner());
	if (AFloorStructureTerminal* Terminal = MenuTerminal.Get())
	{
		FFloorValidationResult Result;
		const bool bReset = Terminal->IsResetEntry(SelectedIndex);
		if (Terminal->ExecuteEntry(SelectedIndex, Result))
		{
			CloseMenu();
			if (bReset)
			{
				bCompleted = false;
				ShowMessage(FloorText::Get(TEXT("MSG_PuzzleReset")));
			}
		}
		else
		{
			ShowMessage(Result.Reasons.Num() > 0 ? FloorText::ForEnum(TEXT("REASON_"), Result.Reasons[0]) : FloorText::Get(TEXT("MSG_Rejected")));
		}
		return;
	}

	AFloorInteractable* Target = Focused.Get();
	if (!Target)
	{
		return;
	}
	if (!Target->CanInteract(Pawn))
	{
		const AFloorStructureManager* Manager = Target->GetManager();
		if (Manager && Manager->IsStructureChanging())
		{
			ShowMessage(FloorText::Get(TEXT("MSG_PowerBusy")));
		}
		return;
	}
	if (Target->OpensMenu())
	{
		MenuTerminal = Cast<AFloorStructureTerminal>(Target);
		SelectedIndex = 0;
		if (PC && !bMenuIgnoringMove)
		{
			PC->SetIgnoreMoveInput(true);
			bMenuIgnoringMove = true;
		}
		return;
	}
	const FText Feedback = Target->Interact(PC);
	if (!Feedback.IsEmpty())
	{
		ShowMessage(Feedback);
	}
}

void UFloorInteractionComponent::MoveSelection(int32 Delta)
{
	const AFloorStructureTerminal* Terminal = MenuTerminal.Get();
	if (!Terminal || Terminal->GetEntryCount() == 0)
	{
		return;
	}
	const int32 Count = Terminal->GetEntryCount();
	SelectedIndex = ((SelectedIndex + Delta) % Count + Count) % Count;
	SelectedPreview = Terminal->PreviewEntry(SelectedIndex);
	UpdateMapPreview();
}

void UFloorInteractionComponent::CloseMenu()
{
	MenuTerminal.Reset();
	if (bMenuIgnoringMove)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetOwner()))
		{
			PC->SetIgnoreMoveInput(false);
		}
		bMenuIgnoringMove = false;
	}
}

void UFloorInteractionComponent::ShowMessage(const FText& Text)
{
	MessageText = Text;
	MessageRemaining = MessageDuration;
}

bool UFloorInteractionComponent::IsAnyStructureChanging() const
{
	for (TActorIterator<AFloorStructureManager> It(GetWorld()); It; ++It)
	{
		if (It->IsStructureChanging())
		{
			return true;
		}
	}
	return false;
}

FText UFloorInteractionComponent::GetPromptText() const
{
	const AFloorInteractable* Target = Focused.Get();
	if (!Target || IsMenuOpen() || !Target->CanInteract(GetPawn()))
	{
		return FText::GetEmpty();
	}
	return FText::Format(FloorText::Get(TEXT("UI_Prompt")), Target->GetPromptLabel());
}

FText UFloorInteractionComponent::GetObjectiveText() const
{
	// エリアの目的文の連鎖（P3-08）があればそれを出す
	if (const AFloorAreaSettings* Area = AFloorAreaSettings::Find(GetWorld()))
	{
		const FText Objective = Area->GetCurrentObjective();
		if (!Objective.IsEmpty())
		{
			return Objective;
		}
	}
	for (TActorIterator<AFloorGoal> It(GetWorld()); It; ++It)
	{
		if (!It->ObjectiveText.IsEmpty())
		{
			return It->ObjectiveText;
		}
	}
	return FText::GetEmpty();
}

FText UFloorInteractionComponent::GetMenuText() const
{
	const AFloorStructureTerminal* Terminal = MenuTerminal.Get();
	if (!Terminal)
	{
		return FText::GetEmpty();
	}
	const AFloorStructureManager* Manager = Terminal->GetManager();
	TArray<FText> Lines;
	Lines.Add(Terminal->DisplayName);
	Lines.Add(FloorText::Get(TEXT("UI_MenuHelp")));
	Lines.Add(FText::GetEmpty());
	for (int32 i = 0; i < Terminal->GetEntryCount(); ++i)
	{
		const UFloorLayoutData* Layout = Terminal->GetEntryLayout(i);
		const bool bCurrent = Layout && Manager && Manager->GetCurrentLayoutId() == Layout->LayoutId;
		Lines.Add(FText::Format(FText::FromString(TEXT("{0} {1} {2}")),
			FText::FromString(i == SelectedIndex ? TEXT("▶") : TEXT("  ")), Terminal->GetEntryLabel(i),
			bCurrent ? FloorText::Get(TEXT("UI_MenuCurrent")) : FText::GetEmpty()));
	}
	Lines.Add(FText::GetEmpty());

	const FFloorValidationResult& Preview = SelectedPreview;
	Lines.Add(FText::Format(FloorText::Get(TEXT("UI_MenuPreview")), FloorText::ForEnum(TEXT("PREVIEW_"), Preview.Result)));
	for (const EFloorRejectReason Reason : Preview.Reasons)
	{
		Lines.Add(FText::Format(FloorText::Get(TEXT("UI_MenuReason")), FloorText::ForEnum(TEXT("REASON_"), Reason)));
	}
	for (const FName& Id : Preview.UnreachableDestinations)
	{
		Lines.Add(FText::Format(FloorText::Get(TEXT("UI_MenuUnreachable")), FloorText::ForModule(Id)));
	}
	for (const FName& Id : Preview.LockedDestinations)
	{
		Lines.Add(FText::Format(FloorText::Get(TEXT("UI_MenuLocked")), FloorText::ForModule(Id)));
	}
	for (const FName& Id : Preview.IsolatedModules)
	{
		Lines.Add(FText::Format(FloorText::Get(TEXT("UI_MenuIsolated")), FloorText::ForModule(Id)));
	}
	return FText::Join(FText::FromString(TEXT("\n")), Lines);
}

void UFloorInteractionComponent::HandleLayoutApplied(const UFloorLayoutData* Layout)
{
	ShowMessage(FloorText::Get(TEXT("MSG_LayoutApplied")));
}

void UFloorInteractionComponent::HandleRolledBack(const UFloorLayoutData* Layout)
{
	ShowMessage(FloorText::Get(TEXT("MSG_RolledBack")));
}

void UFloorInteractionComponent::HandleGoalReached(AFloorGoal* Goal)
{
	bCompleted = true;
}

FText UFloorInteractionComponent::GetScanProgressText() const
{
	const UFloorScannerComponent* Scanner = GetOwner()->FindComponentByClass<UFloorScannerComponent>();
	if (!Scanner || !Scanner->IsScanning())
	{
		return FText::GetEmpty();
	}
	return FText::Format(FloorText::Get(TEXT("UI_Scanning")), FText::AsPercent(Scanner->GetScanProgress()));
}

FText UFloorInteractionComponent::GetScanResultText() const
{
	const UFloorMapComponent* Map = GetOwner()->FindComponentByClass<UFloorMapComponent>();
	if (Map && Map->IsMapOpen())
	{
		return FText::GetEmpty();
	}
	const UFloorScannerComponent* Scanner = GetOwner()->FindComponentByClass<UFloorScannerComponent>();
	return Scanner ? Scanner->GetResultText() : FText::GetEmpty();
}

void UFloorInteractionComponent::UpdateMapPreview()
{
	const AFloorStructureTerminal* Terminal = MenuTerminal.Get();
	const AFloorStructureManager* Manager = Terminal ? Terminal->GetManager() : nullptr;
	if (!Manager)
	{
		PreviewCurrent = FFloorMapViewScene();
		PreviewAfter = FFloorMapViewScene();
		bHasAfterPreview = false;
		return;
	}
	// 端末は区画の構造データを持つので、探索状態に関係なく区画全体を見せる（05 Q-25）
	FFloorMapFilter Filter;
	Filter.bRevealAll = true;
	Filter.PlayerModule = Manager->GetPlayerModule();
	auto NoDiscovery = [](FName) { return FFloorModuleDiscovery(); };
	PreviewCurrent = FFloorMapPresenter::Build(Manager->GetMapState(), NoDiscovery, Filter);

	const UFloorLayoutData* Layout = Terminal->GetEntryLayout(SelectedIndex);
	bHasAfterPreview = Layout != nullptr && !Terminal->IsResetEntry(SelectedIndex);
	PreviewAfter = bHasAfterPreview
		? FFloorMapPresenter::Build(Manager->GetPreviewMapState(Layout), NoDiscovery, Filter)
		: FFloorMapViewScene();

	if (const APawn* Pawn = GetPawn())
	{
		PreviewCurrent.PlayerLocation = Pawn->GetActorLocation() - FVector(0.f, 0.f, Pawn->GetDefaultHalfHeight());
		PreviewAfter.PlayerLocation = PreviewCurrent.PlayerLocation;
	}
	// 両方が同じ縮尺で収まるようにする（比較しやすさ）
	PreviewCamera = FFloorMapCamera();
	PreviewCamera.Pitch = 65.f;
	const FFloorMapViewScene* Scenes[] = { &PreviewCurrent, &PreviewAfter };
	PreviewCamera.FitToScenes(Scenes, FVector2D(PreviewMapWidth, PreviewMapHeight));
}

FText UFloorInteractionComponent::GetPreviewAfterCaption() const
{
	const AFloorStructureTerminal* Terminal = MenuTerminal.Get();
	if (Terminal && Terminal->IsResetEntry(SelectedIndex))
	{
		return FloorText::Get(TEXT("MAP_AfterReset"));
	}
	return FloorText::Get(SelectedPreview.Result == EFloorPreviewResult::NotExecutable ? TEXT("MAP_AfterRejected") : TEXT("MAP_After"));
}
