// LOST FLOOR - 画面遷移（簡易, P3-07）
// 参照仕様: LF-FLW-001〜005, 011, 013、LF-SAV-013、05 Q-20 / Q-33

#include "Gameplay/FloorScreenFlowComponent.h"
#include "Gameplay/FloorText.h"
#include "Gameplay/FloorProgress.h"
#include "Gameplay/FloorInteractionComponent.h"
#include "Gameplay/FloorMapComponent.h"
#include "Gameplay/FloorRespawnComponent.h"
#include "Save/FloorSaveSubsystem.h"
#include "Save/LostFloorSaveGame.h"
#include "Structure/FloorTypes.h"
#include "LostFloorGameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/WorldSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/ConfigCacheIni.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"

namespace FloorScreenFlow
{
	const FName ReasonTitle(TEXT("Title"));
	const FName ReasonMenu(TEXT("Menu"));
	const FName ReasonLoading(TEXT("Loading"));
	const FName GuideMove(TEXT("Move"));
	const FName GuideScanMap(TEXT("ScanMap"));
	const FName GuideInteract(TEXT("Interact"));
	const TCHAR* GuideConfigKey = TEXT("Seen");
}

UFloorScreenFlowComponent::UFloorScreenFlowComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bTickEvenWhenPaused = true; // 停止中もメニュー操作を受け付ける
}

UFloorSaveSubsystem* UFloorScreenFlowComponent::GetSave() const
{
	return GetWorld() ? GetWorld()->GetSubsystem<UFloorSaveSubsystem>() : nullptr;
}

// ---------------------------------------------------------------- 開始

void UFloorScreenFlowComponent::BeginPlay()
{
	Super::BeginPlay();
	APlayerController* PC = Cast<APlayerController>(GetOwner());
	UWorld* World = GetWorld();

	if (bShowDefaultWidget && PC && PC->IsLocalPlayerController() && World->GetGameViewport())
	{
		TWeakObjectPtr<UFloorScreenFlowComponent> Weak(this);
		auto Font = [](int32 Size) { return FCoreStyle::GetDefaultFontStyle("Regular", Size); };
		auto Visible = [Weak](TFunction<bool(const UFloorScreenFlowComponent&)> Pred)
		{
			return TAttribute<EVisibility>::CreateLambda([Weak, Pred]()
			{
				return Weak.IsValid() && Pred(*Weak) ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
			});
		};
		auto TextOf = [Weak](FText (UFloorScreenFlowComponent::*Getter)() const)
		{
			return TAttribute<FText>::CreateLambda([Weak, Getter]() { return Weak.IsValid() ? ((*Weak).*Getter)() : FText::GetEmpty(); });
		};
		const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");

		Widget = SNew(SOverlay).Visibility(EVisibility::HitTestInvisible)
			// 背景（タイトル・ロードは不透明、ポーズは半透明）
			+ SOverlay::Slot()
			[
				SNew(SBorder).BorderImage(White)
				.BorderBackgroundColor_Lambda([Weak]()
				{
					const bool bFrontEnd = Weak.IsValid() && Weak->IsFrontEndOpen();
					return FSlateColor(FLinearColor(0.01f, 0.012f, 0.02f, bFrontEnd ? 0.94f : 0.55f));
				})
				.Visibility(Visible([](const UFloorScreenFlowComponent& C)
				{
					const UFloorMapComponent* Map = C.GetOwner()->FindComponentByClass<UFloorMapComponent>();
					return C.GetScreen() != EFloorScreen::None && !(Map && Map->IsMapOpen());
				}))
			]
			// 画面本体（メニュー）
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).MinDesiredWidth(560.f).MaxDesiredWidth(820.f)
				.Visibility(Visible([](const UFloorScreenFlowComponent& C)
				{
					const UFloorMapComponent* Map = C.GetOwner()->FindComponentByClass<UFloorMapComponent>();
					return C.GetScreen() != EFloorScreen::None && C.GetScreen() != EFloorScreen::Loading && !(Map && Map->IsMapOpen());
				}))
				[
					SNew(STextBlock).Font(Font(20)).AutoWrapText(true).Text(TextOf(&UFloorScreenFlowComponent::GetScreenText))
				]
			]
			// ロード表示（LF-FLW-011）
			+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(64.f)
			[
				SNew(STextBlock).Font(Font(18)).Text(TextOf(&UFloorScreenFlowComponent::GetLoadingText))
				.Visibility(Visible([](const UFloorScreenFlowComponent& C) { return C.GetScreen() == EFloorScreen::Loading; }))
			]
			// 操作ガイド（LF-FLW-013: 小さく左下、常時は出さない）
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(32.f, 32.f, 32.f, 140.f)
			[
				SNew(SBorder).BorderImage(White).BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.6f)).Padding(16.f)
				.Visibility(Visible([](const UFloorScreenFlowComponent& C) { return !C.GetActiveGuide().IsNone() && !C.IsFrontEndOpen(); }))
				[
					SNew(SBox).MaxDesiredWidth(460.f)
					[
						SNew(STextBlock).Font(Font(14)).AutoWrapText(true).Text(TextOf(&UFloorScreenFlowComponent::GetGuideText))
					]
				]
			];
		World->GetGameViewport()->AddViewportWidgetContent(Widget.ToSharedRef(), 40);
	}

	// 受け渡し（別マップのセーブを読む・タイトルへ戻る）と起動直後のタイトル
	ULostFloorGameInstance* GameInstance = Cast<ULostFloorGameInstance>(World->GetGameInstance());
	const int32 PendingLoad = GameInstance ? GameInstance->ConsumePendingLoad() : INDEX_NONE;
	if (PendingLoad != INDEX_NONE)
	{
		LoadSlot(PendingLoad);
	}
	else if (GameInstance && GameInstance->ConsumeTitleRequest(World->IsPlayInEditor() ? bShowTitleInPIE : bShowTitleOnBoot))
	{
		ShowTitle();
	}
	else
	{
		BeginGameplay();
	}
}

void UFloorScreenFlowComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	PauseReasons.Reset();
	if (bAppliedPause && GetWorld() && !GetWorld()->bIsTearingDown)
	{
		ApplyPause();
	}
	if (Widget.IsValid() && GetWorld() && GetWorld()->GetGameViewport())
	{
		GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(Widget.ToSharedRef());
	}
	Widget.Reset();
	Super::EndPlay(EndPlayReason);
}

void UFloorScreenFlowComponent::BeginGameplay()
{
	RemovePauseReason(FloorScreenFlow::ReasonTitle);
	RemovePauseReason(FloorScreenFlow::ReasonMenu);
	RemovePauseReason(FloorScreenFlow::ReasonLoading);
	SetScreen(EFloorScreen::None);
	if (!bGameplayStarted)
	{
		bGameplayStarted = true;
		// 操作できるようになった時点で基本操作のガイド（初回だけ）。スキャン・マップはその後
		ShowGuide(FloorScreenFlow::GuideMove);
		if (!HasSeenGuide(FloorScreenFlow::GuideScanMap))
		{
			GuideQueue.AddUnique(FloorScreenFlow::GuideScanMap);
		}
	}
}

// ---------------------------------------------------------------- 世界の停止

void UFloorScreenFlowComponent::AddPauseReason(FName Reason)
{
	PauseReasons.Add(Reason);
	ApplyPause();
}

void UFloorScreenFlowComponent::RemovePauseReason(FName Reason)
{
	PauseReasons.Remove(Reason);
	ApplyPause();
}

bool UFloorScreenFlowComponent::IsWorldPaused() const
{
	return GetWorld() && GetWorld()->IsPaused();
}

void UFloorScreenFlowComponent::ApplyPause()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const bool bWant = PauseReasons.Num() > 0;
	if (bWant == bAppliedPause && bWant == World->IsPaused())
	{
		return;
	}
	APlayerController* PC = Cast<APlayerController>(GetOwner());
	if (AGameModeBase* GameMode = World->GetAuthGameMode())
	{
		if (bWant)
		{
			GameMode->SetPause(PC);
		}
		else
		{
			GameMode->ClearPause();
		}
	}
	else if (AWorldSettings* Settings = World->GetWorldSettings())
	{
		// GameMode の無いワールド（自動テスト）: GameMode::SetPause と同じく止めた人を記録する
		Settings->SetPauserPlayerState(bWant && PC ? PC->PlayerState.Get() : nullptr);
	}
	bAppliedPause = bWant;
}

// ---------------------------------------------------------------- 画面

bool UFloorScreenFlowComponent::IsFrontEndOpen() const
{
	switch (Screen)
	{
	case EFloorScreen::Title:
	case EFloorScreen::SlotSelect:
	case EFloorScreen::Loading:
	case EFloorScreen::Intro:
		return true;
	case EFloorScreen::Confirm:
		return ConfirmKind == EConfirmKind::OverwriteSlot;
	default:
		return false;
	}
}

void UFloorScreenFlowComponent::SetScreen(EFloorScreen NewScreen, int32 InitialSelection)
{
	Screen = NewScreen;
	Selection = InitialSelection;
	const TArray<FFloorScreenItem> Items = GetItems();
	if (Items.Num() > 0)
	{
		Selection = FMath::Clamp(Selection, 0, Items.Num() - 1);
		// 使えない項目を初期選択にしない
		for (int32 Step = 0; Step < Items.Num() && !Items[Selection].bEnabled; ++Step)
		{
			Selection = (Selection + 1) % Items.Num();
		}
	}
}

void UFloorScreenFlowComponent::RefreshSlots()
{
	Slots.Reset();
	if (const UFloorSaveSubsystem* Save = GetSave())
	{
		for (int32 Slot = 1; Slot <= UFloorSaveSubsystem::NumSlots; ++Slot)
		{
			Slots.Add(Save->GetSlotSummary(Slot));
		}
	}
}

void UFloorScreenFlowComponent::ShowTitle()
{
	if (UFloorMapComponent* Map = GetOwner()->FindComponentByClass<UFloorMapComponent>())
	{
		Map->CloseMap();
	}
	if (UFloorInteractionComponent* Interaction = GetOwner()->FindComponentByClass<UFloorInteractionComponent>())
	{
		Interaction->CloseMenu();
	}
	RemovePauseReason(FloorScreenFlow::ReasonMenu);
	AddPauseReason(FloorScreenFlow::ReasonTitle);
	RefreshSlots();
	Notice = FText::GetEmpty();
	ActiveGuide = NAME_None;
	// 初回起動（読めるセーブが無い）はニューゲームを主な選択にし、あればコンティニュー（LF-FLW-001）
	SetScreen(EFloorScreen::Title, FindContinueSlot() != INDEX_NONE ? 1 : 0);
}

bool UFloorScreenFlowComponent::OpenPauseMenu()
{
	if (Screen != EFloorScreen::None)
	{
		return false;
	}
	if (UFloorInteractionComponent* Interaction = GetOwner()->FindComponentByClass<UFloorInteractionComponent>())
	{
		Interaction->CloseMenu();
	}
	AddPauseReason(FloorScreenFlow::ReasonMenu);
	Notice = FText::GetEmpty();
	SetScreen(EFloorScreen::Pause);
	return true;
}

void UFloorScreenFlowComponent::Resume()
{
	if (Screen != EFloorScreen::Pause && Screen != EFloorScreen::Guides && !(Screen == EFloorScreen::Confirm && !IsFrontEndOpen()))
	{
		return;
	}
	ConfirmKind = EConfirmKind::None;
	SetScreen(EFloorScreen::None);
	RemovePauseReason(FloorScreenFlow::ReasonMenu);
}

TArray<FFloorScreenItem> UFloorScreenFlowComponent::GetItems() const
{
	TArray<FFloorScreenItem> Items;
	auto Add = [&Items](EFloorScreenAction Action, const TCHAR* Key, bool bEnabled = true, int32 Param = INDEX_NONE)
	{
		FFloorScreenItem& Item = Items.AddDefaulted_GetRef();
		Item.Action = Action;
		Item.Param = Param;
		Item.Label = FloorText::Get(Key);
		Item.bEnabled = bEnabled;
		return &Item;
	};
	switch (Screen)
	{
	case EFloorScreen::Title:
	{
		const bool bAnySave = FindContinueSlot() != INDEX_NONE;
		Add(EFloorScreenAction::NewGame, TEXT("UI_Title_NewGame"));
		Add(EFloorScreenAction::Continue, TEXT("UI_Title_Continue"), bAnySave);
		Add(EFloorScreenAction::Load, TEXT("UI_Title_Load"), bAnySave);
		Add(EFloorScreenAction::Quit, TEXT("UI_Title_Quit"));
		break;
	}
	case EFloorScreen::SlotSelect:
		for (const FFloorSlotSummary& Summary : Slots)
		{
			FText Detail;
			switch (Summary.State)
			{
			case EFloorLoadResult::Loaded:
				Detail = FText::Format(FloorText::Get(TEXT("UI_SlotDetail")),
					FloorText::GetOr(FString(TEXT("AREA_")) + Summary.AreaId.ToString(), FloorText::Get(TEXT("AREA_Unknown"))),
					FText::AsDateTime(Summary.SavedAt),
					FText::AsTimespan(FTimespan::FromSeconds(FMath::FloorToDouble(Summary.PlaySeconds))));
				break;
			case EFloorLoadResult::NoData:
				Detail = FloorText::Get(TEXT("UI_SlotEmpty"));
				break;
			default:
				// 破損・未知のバージョンは選ぶ前に警告する（LF-FLW-003）
				Detail = FloorText::Get(TEXT("UI_SlotCorrupt"));
				break;
			}
			const bool bEnabled = bSlotSelectForNewGame || Summary.State == EFloorLoadResult::Loaded;
			FFloorScreenItem* Item = Add(EFloorScreenAction::Slot, TEXT("UI_SlotLabel"), bEnabled, Summary.Slot);
			Item->Label = FText::Format(FloorText::Get(TEXT("UI_SlotLabel")), FText::AsNumber(Summary.Slot), Detail);
		}
		Add(EFloorScreenAction::Back, TEXT("UI_Back"));
		break;
	case EFloorScreen::Confirm:
		// 誤操作で消さないよう「いいえ」を先に置き、初期選択にする（LF-FLW-002）
		Add(EFloorScreenAction::No, TEXT("UI_No"));
		Add(EFloorScreenAction::Yes, TEXT("UI_Yes"));
		break;
	case EFloorScreen::Pause:
	{
		const UFloorRespawnComponent* Respawn = GetOwner()->FindComponentByClass<UFloorRespawnComponent>();
		Add(EFloorScreenAction::Resume, TEXT("UI_Pause_Resume"));
		Add(EFloorScreenAction::OpenMap, TEXT("UI_Pause_Map"), GetOwner()->FindComponentByClass<UFloorMapComponent>() != nullptr);
		Add(EFloorScreenAction::Guides, TEXT("UI_Pause_Guides"));
		Add(EFloorScreenAction::EmergencyReturn, TEXT("UI_Pause_EmergencyReturn"), Respawn && Respawn->CanEmergencyReturn());
		Add(EFloorScreenAction::ReturnToTitle, TEXT("UI_Pause_Title"));
		break;
	}
	case EFloorScreen::Guides:
		for (int32 Index = 0; Index < GetGuideIds().Num(); ++Index)
		{
			FFloorScreenItem* Item = Add(EFloorScreenAction::ShowGuide, TEXT("UI_Back"), true, Index);
			Item->Label = FloorText::Get(FString::Printf(TEXT("GUIDE_%s_Title"), *GetGuideIds()[Index].ToString()));
		}
		Add(EFloorScreenAction::Back, TEXT("UI_Back"));
		break;
	default:
		break;
	}
	return Items;
}

FText UFloorScreenFlowComponent::GetHeaderText() const
{
	switch (Screen)
	{
	case EFloorScreen::Title: return FloorText::Get(TEXT("UI_Title"));
	case EFloorScreen::SlotSelect: return FloorText::Get(bSlotSelectForNewGame ? TEXT("UI_SlotSelect_NewGame") : TEXT("UI_SlotSelect_Load"));
	case EFloorScreen::Pause: return FloorText::Get(TEXT("UI_Pause"));
	case EFloorScreen::Guides: return FloorText::Get(TEXT("UI_Pause_Guides"));
	case EFloorScreen::Confirm: return FloorText::Get(TEXT("UI_Confirm"));
	case EFloorScreen::Loading: return FloorText::Get(TEXT("UI_Loading"));
	default: return FText::GetEmpty();
	}
}

FText UFloorScreenFlowComponent::GetBodyText() const
{
	if (Screen == EFloorScreen::Confirm)
	{
		switch (ConfirmKind)
		{
		case EConfirmKind::OverwriteSlot: return FText::Format(FloorText::Get(TEXT("UI_ConfirmOverwrite")), FText::AsNumber(ConfirmSlot));
		case EConfirmKind::EmergencyReturn: return FloorText::Get(TEXT("UI_EmergencyReturnConfirm"));
		case EConfirmKind::ReturnToTitle: return FloorText::Get(TEXT("UI_ConfirmReturnToTitle"));
		default: break;
		}
	}
	return Notice;
}

FText UFloorScreenFlowComponent::GetScreenText() const
{
	if (Screen == EFloorScreen::None || Screen == EFloorScreen::Loading)
	{
		return FText::GetEmpty();
	}
	if (Screen == EFloorScreen::Intro)
	{
		const AFloorAreaSettings* Area = AFloorAreaSettings::Find(GetWorld());
		return Area && Area->IntroLines.IsValidIndex(IntroIndex) ? Area->IntroLines[IntroIndex] : FText::GetEmpty();
	}
	FString Out = GetHeaderText().ToString() + TEXT("\n\n");
	const FText Body = GetBodyText();
	if (!Body.IsEmpty())
	{
		Out += Body.ToString() + TEXT("\n\n");
	}
	const TArray<FFloorScreenItem> Items = GetItems();
	for (int32 Index = 0; Index < Items.Num(); ++Index)
	{
		const FText Line = Items[Index].bEnabled ? Items[Index].Label : FText::Format(FloorText::Get(TEXT("UI_ItemDisabled")), Items[Index].Label);
		Out += FString(Index == Selection ? TEXT("▶ ") : TEXT("   ")) + Line.ToString() + TEXT("\n");
	}
	Out += TEXT("\n") + FloorText::Get(TEXT("UI_MenuKeys")).ToString();
	return FText::FromString(Out);
}

FText UFloorScreenFlowComponent::GetLoadingText() const
{
	if (Screen != EFloorScreen::Loading)
	{
		return FText::GetEmpty();
	}
	return FText::Format(FloorText::Get(TEXT("UI_LoadingDetail")), FloorText::GetOr(FString(TEXT("AREA_")) + LoadingAreaId.ToString(), FloorText::Get(TEXT("AREA_Unknown"))), FloorText::Get(TEXT("UI_LoadingHint")));
}

void UFloorScreenFlowComponent::MoveSelection(int32 Delta)
{
	const TArray<FFloorScreenItem> Items = GetItems();
	if (Items.Num() == 0)
	{
		return;
	}
	int32 Next = Selection;
	for (int32 Step = 0; Step < Items.Num(); ++Step)
	{
		Next = (Next + Delta + Items.Num()) % Items.Num();
		if (Items[Next].bEnabled)
		{
			Selection = Next;
			return;
		}
	}
}

bool UFloorScreenFlowComponent::SelectAction(EFloorScreenAction Action, int32 Param)
{
	const TArray<FFloorScreenItem> Items = GetItems();
	for (int32 Index = 0; Index < Items.Num(); ++Index)
	{
		if (Items[Index].Action == Action && (Param == INDEX_NONE || Items[Index].Param == Param))
		{
			Selection = Index;
			return true;
		}
	}
	return false;
}

void UFloorScreenFlowComponent::Confirm()
{
	const TArray<FFloorScreenItem> Items = GetItems();
	if (!Items.IsValidIndex(Selection) || !Items[Selection].bEnabled)
	{
		return;
	}
	const FFloorScreenItem Item = Items[Selection];
	auto AskConfirm = [this](EConfirmKind Kind, int32 Slot)
	{
		ConfirmKind = Kind;
		ConfirmSlot = Slot;
		ConfirmReturnScreen = Screen;
		ConfirmReturnSelection = Selection;
		SetScreen(EFloorScreen::Confirm, 0);
	};
	switch (Item.Action)
	{
	case EFloorScreenAction::NewGame:
		bSlotSelectForNewGame = true;
		RefreshSlots();
		SetScreen(EFloorScreen::SlotSelect);
		break;
	case EFloorScreenAction::Continue:
		LoadSlot(FindContinueSlot());
		break;
	case EFloorScreenAction::Load:
		bSlotSelectForNewGame = false;
		RefreshSlots();
		SetScreen(EFloorScreen::SlotSelect);
		break;
	case EFloorScreenAction::Quit:
		UKismetSystemLibrary::QuitGame(this, Cast<APlayerController>(GetOwner()), EQuitPreference::Quit, false);
		break;
	case EFloorScreenAction::Slot:
	{
		const FFloorSlotSummary* Summary = Slots.FindByPredicate([&Item](const FFloorSlotSummary& S) { return S.Slot == Item.Param; });
		if (bSlotSelectForNewGame)
		{
			if (Summary && Summary->State != EFloorLoadResult::NoData)
			{
				AskConfirm(EConfirmKind::OverwriteSlot, Item.Param); // 既存のセーブを上書きする前に確認（LF-FLW-002）
			}
			else
			{
				StartNewGame(Item.Param);
			}
		}
		else
		{
			LoadSlot(Item.Param);
		}
		break;
	}
	case EFloorScreenAction::Back:
		Back();
		break;
	case EFloorScreenAction::Resume:
		Resume();
		break;
	case EFloorScreenAction::OpenMap:
		if (UFloorMapComponent* Map = GetOwner()->FindComponentByClass<UFloorMapComponent>())
		{
			Map->OpenMap(); // 閉じるとポーズメニューに戻る
		}
		break;
	case EFloorScreenAction::Guides:
		SetScreen(EFloorScreen::Guides);
		break;
	case EFloorScreenAction::EmergencyReturn:
		AskConfirm(EConfirmKind::EmergencyReturn, INDEX_NONE); // LF-SAV-013: 確認あり
		break;
	case EFloorScreenAction::ReturnToTitle:
		AskConfirm(EConfirmKind::ReturnToTitle, INDEX_NONE); // LF-FLW-004: 未保存の進行が失われる確認
		break;
	case EFloorScreenAction::Yes:
		ExecuteConfirmed();
		break;
	case EFloorScreenAction::No:
		Back();
		break;
	case EFloorScreenAction::ShowGuide:
		if (GetGuideIds().IsValidIndex(Item.Param))
		{
			ShowGuide(GetGuideIds()[Item.Param], true);
		}
		break;
	}
}

void UFloorScreenFlowComponent::ExecuteConfirmed()
{
	const EConfirmKind Kind = ConfirmKind;
	ConfirmKind = EConfirmKind::None;
	switch (Kind)
	{
	case EConfirmKind::OverwriteSlot:
		StartNewGame(ConfirmSlot);
		break;
	case EConfirmKind::EmergencyReturn:
	{
		UFloorRespawnComponent* Respawn = GetOwner()->FindComponentByClass<UFloorRespawnComponent>();
		// 区画の初期化は世界を動かしてから（復帰後の安全時間を止めたまま失わない）
		Resume();
		if (!Respawn || !Respawn->EmergencyReturn())
		{
			if (UFloorInteractionComponent* Interaction = GetOwner()->FindComponentByClass<UFloorInteractionComponent>())
			{
				Interaction->ShowMessage(FloorText::Get(TEXT("MSG_EmergencyReturnRefused")));
			}
		}
		break;
	}
	case EConfirmKind::ReturnToTitle:
		ReturnToTitle();
		break;
	default:
		break;
	}
}

void UFloorScreenFlowComponent::Back()
{
	switch (Screen)
	{
	case EFloorScreen::SlotSelect:
		SetScreen(EFloorScreen::Title, bSlotSelectForNewGame ? 0 : 2);
		break;
	case EFloorScreen::Confirm:
		ConfirmKind = EConfirmKind::None;
		SetScreen(ConfirmReturnScreen, ConfirmReturnSelection);
		break;
	case EFloorScreen::Pause:
		Resume();
		break;
	case EFloorScreen::Guides:
		ActiveGuide = NAME_None;
		SetScreen(EFloorScreen::Pause, 2);
		break;
	default:
		break;
	}
}

// ---------------------------------------------------------------- 開始・ロード

bool UFloorScreenFlowComponent::StartNewGame(int32 Slot)
{
	UFloorSaveSubsystem* Save = GetSave();
	if (!Save || !UFloorSaveSubsystem::IsValidSlot(Slot))
	{
		return false;
	}
	Save->DeleteSlot(Slot);
	Save->SetActiveSlot(Slot);
	UE_LOG(LogFloorStructure, Log, TEXT("[Screen] New game: slot %d"), Slot);
	// 導入文（LF-FLW-002）。無ければすぐ始める
	const AFloorAreaSettings* Area = AFloorAreaSettings::Find(GetWorld());
	if (Area && Area->IntroLines.Num() > 0)
	{
		RemovePauseReason(FloorScreenFlow::ReasonTitle);
		AddPauseReason(FloorScreenFlow::ReasonLoading);
		IntroIndex = 0;
		IntroRemaining = Area->IntroLineSeconds;
		SetScreen(EFloorScreen::Intro);
	}
	else
	{
		BeginGameplay();
	}
	Save->RequestAutoSave(TEXT("NewGame")); // スロットに開始地点の記録を作る（コンティニューできるように）
	return true;
}

bool UFloorScreenFlowComponent::LoadSlot(int32 Slot)
{
	UFloorSaveSubsystem* Save = GetSave();
	if (!Save)
	{
		return false;
	}
	ULostFloorSaveGame* Data = nullptr;
	const EFloorLoadResult Result = Save->LoadSlot(Slot, Data);
	if (Result != EFloorLoadResult::Loaded)
	{
		Notice = FloorText::Get(TEXT("UI_SlotCorrupt"));
		return false;
	}
	UWorld* World = GetWorld();
	const FString CurrentMap = UWorld::RemovePIEPrefix(World->GetOutermost()->GetName());
	ULostFloorGameInstance* GameInstance = Cast<ULostFloorGameInstance>(World->GetGameInstance());
	if (GameInstance && !Data->MapName.IsEmpty() && Data->MapName != CurrentMap)
	{
		// 別のマップ: 受け渡して開き直す。新しいワールドの BeginPlay で読み込む
		GameInstance->RequestLoadOnNextWorld(Slot);
		UGameplayStatics::OpenLevel(this, FName(*Data->MapName));
		return true;
	}

	// ロード表示の間は世界を止める（LF-FLW-011: ロード中に AI・構造変更を実行しない）
	if (UFloorMapComponent* Map = GetOwner()->FindComponentByClass<UFloorMapComponent>())
	{
		Map->CloseMap();
	}
	AddPauseReason(FloorScreenFlow::ReasonLoading);
	RemovePauseReason(FloorScreenFlow::ReasonTitle);
	RemovePauseReason(FloorScreenFlow::ReasonMenu);
	LoadingAreaId = Data->AreaId;
	LoadingRemaining = MinLoadingSeconds;
	SetScreen(EFloorScreen::Loading);
	FFloorLoadReport Report;
	Save->LoadAndApplySlot(Slot, &Report);
	UE_LOG(LogFloorStructure, Log, TEXT("[Screen] Load slot %d (recovered=%d)"), Slot, Report.bRecovered ? 1 : 0);
	return true;
}

int32 UFloorScreenFlowComponent::FindContinueSlot() const
{
	int32 Best = INDEX_NONE;
	FDateTime BestTime = FDateTime::MinValue();
	const TArray<FFloorSlotSummary>* Source = &Slots;
	TArray<FFloorSlotSummary> Fresh;
	if (Slots.Num() == 0)
	{
		if (const UFloorSaveSubsystem* Save = GetSave())
		{
			for (int32 Slot = 1; Slot <= UFloorSaveSubsystem::NumSlots; ++Slot)
			{
				Fresh.Add(Save->GetSlotSummary(Slot));
			}
		}
		Source = &Fresh;
	}
	for (const FFloorSlotSummary& Summary : *Source)
	{
		if (Summary.State == EFloorLoadResult::Loaded && (Best == INDEX_NONE || Summary.SavedAt > BestTime))
		{
			Best = Summary.Slot;
			BestTime = Summary.SavedAt;
		}
	}
	return Best;
}

void UFloorScreenFlowComponent::ReturnToTitle()
{
	UWorld* World = GetWorld();
	ULostFloorGameInstance* GameInstance = Cast<ULostFloorGameInstance>(World->GetGameInstance());
	if (GameInstance)
	{
		// ワールドを開き直して、まっさらな状態でタイトルを出す
		GameInstance->RequestTitleOnNextWorld();
		UGameplayStatics::OpenLevel(this, FName(*UWorld::RemovePIEPrefix(World->GetOutermost()->GetName())));
		return;
	}
	ShowTitle(); // ゲームインスタンスの無いワールド（自動テスト）
}

// ---------------------------------------------------------------- 操作ガイド（LF-FLW-013）

const TArray<FName>& UFloorScreenFlowComponent::GetGuideIds()
{
	static const TArray<FName> Ids = { FloorScreenFlow::GuideMove, FloorScreenFlow::GuideScanMap, FloorScreenFlow::GuideInteract };
	return Ids;
}

bool UFloorScreenFlowComponent::HasSeenGuide(FName GuideId) const
{
	TArray<FString> Seen;
	GConfig->GetArray(*GuideConfigSection, FloorScreenFlow::GuideConfigKey, Seen, GGameUserSettingsIni);
	return Seen.Contains(GuideId.ToString());
}

bool UFloorScreenFlowComponent::ShowGuide(FName GuideId, bool bForce)
{
	if (!bForce && HasSeenGuide(GuideId))
	{
		return false;
	}
	ActiveGuide = GuideId;
	GuideRemaining = GuideSeconds;
	GuideQueue.Remove(GuideId);
	if (!HasSeenGuide(GuideId))
	{
		TArray<FString> Seen;
		GConfig->GetArray(*GuideConfigSection, FloorScreenFlow::GuideConfigKey, Seen, GGameUserSettingsIni);
		Seen.AddUnique(GuideId.ToString());
		GConfig->SetArray(*GuideConfigSection, FloorScreenFlow::GuideConfigKey, Seen, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	return true;
}

void UFloorScreenFlowComponent::ResetGuides()
{
	GConfig->RemoveKey(*GuideConfigSection, FloorScreenFlow::GuideConfigKey, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

FText UFloorScreenFlowComponent::GetGuideText() const
{
	if (ActiveGuide.IsNone())
	{
		return FText::GetEmpty();
	}
	return FText::Format(FText::FromString(TEXT("{0}\n{1}")),
		FloorText::Get(FString::Printf(TEXT("GUIDE_%s_Title"), *ActiveGuide.ToString())),
		FloorText::Get(FString::Printf(TEXT("GUIDE_%s_Body"), *ActiveGuide.ToString())));
}

void UFloorScreenFlowComponent::UpdateGuides(float DeltaTime)
{
	if (!bGameplayStarted || Screen != EFloorScreen::None || IsWorldPaused())
	{
		return; // 停止中は表示時間を減らさない（再確認の画面では出しっぱなし）
	}
	if (!ActiveGuide.IsNone())
	{
		GuideRemaining -= DeltaTime;
		if (GuideRemaining <= 0.f)
		{
			ActiveGuide = NAME_None;
		}
	}
	// 端末などに近づいて操作できるようになった時だけ出す
	if (!HasSeenGuide(FloorScreenFlow::GuideInteract))
	{
		const UFloorInteractionComponent* Interaction = GetOwner()->FindComponentByClass<UFloorInteractionComponent>();
		if (Interaction && !Interaction->GetPromptText().IsEmpty())
		{
			ShowGuide(FloorScreenFlow::GuideInteract);
			return;
		}
	}
	if (ActiveGuide.IsNone() && GuideQueue.Num() > 0)
	{
		const FName Next = GuideQueue[0];
		GuideQueue.RemoveAt(0);
		ShowGuide(Next);
	}
}

// ---------------------------------------------------------------- 入力（キーボード / パッド, 既定 Slate 用）

void UFloorScreenFlowComponent::HandleInput()
{
	APlayerController* PC = Cast<APlayerController>(GetOwner());
	if (!PC || !PC->PlayerInput)
	{
		return;
	}
	auto Pressed = [PC](std::initializer_list<FKey> Keys)
	{
		for (const FKey& Key : Keys)
		{
			if (PC->WasInputKeyJustPressed(Key))
			{
				return true;
			}
		}
		return false;
	};
	const UFloorMapComponent* Map = GetOwner()->FindComponentByClass<UFloorMapComponent>();
	const UFloorInteractionComponent* Interaction = GetOwner()->FindComponentByClass<UFloorInteractionComponent>();
	const bool bOtherUiOpen = (Map && Map->IsMapOpen()) || (Interaction && Interaction->IsMenuOpen());
	const bool bOtherUiWasOpen = bOtherUiOpenLastFrame;
	bOtherUiOpenLastFrame = bOtherUiOpen;
	if (bOtherUiOpen || bOtherUiWasOpen)
	{
		return; // マップ・端末メニューが自分で Esc を扱う
	}

	if (Screen == EFloorScreen::None)
	{
		if (Pressed({ EKeys::Escape, EKeys::P, EKeys::Gamepad_Special_Right }))
		{
			OpenPauseMenu();
		}
		return;
	}
	if (Screen == EFloorScreen::Loading)
	{
		return;
	}
	if (Screen == EFloorScreen::Intro)
	{
		if (Pressed({ EKeys::Enter, EKeys::SpaceBar, EKeys::E, EKeys::Escape, EKeys::Gamepad_FaceButton_Bottom, EKeys::Gamepad_FaceButton_Right }))
		{
			FinishIntro(); // スキップ可（08 §8.3）
		}
		return;
	}
	if (Pressed({ EKeys::Up, EKeys::W, EKeys::Gamepad_DPad_Up, EKeys::Gamepad_LeftStick_Up }))
	{
		MoveSelection(-1);
	}
	if (Pressed({ EKeys::Down, EKeys::S, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_LeftStick_Down }))
	{
		MoveSelection(1);
	}
	if (Pressed({ EKeys::Enter, EKeys::SpaceBar, EKeys::E, EKeys::Gamepad_FaceButton_Bottom }))
	{
		Confirm();
	}
	else if (Pressed({ EKeys::Escape, EKeys::BackSpace, EKeys::Q, EKeys::Gamepad_FaceButton_Right }))
	{
		Back();
	}
	else if (Screen == EFloorScreen::Pause && Pressed({ EKeys::P, EKeys::Gamepad_Special_Right }))
	{
		Resume();
	}
}

void UFloorScreenFlowComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	HandleInput();
	if (Screen == EFloorScreen::Intro)
	{
		IntroRemaining -= DeltaTime;
		if (IntroRemaining <= 0.f)
		{
			const AFloorAreaSettings* Area = AFloorAreaSettings::Find(GetWorld());
			if (Area && Area->IntroLines.IsValidIndex(++IntroIndex))
			{
				IntroRemaining = Area->IntroLineSeconds;
			}
			else
			{
				FinishIntro();
			}
		}
	}
	if (Screen == EFloorScreen::Loading)
	{
		LoadingRemaining -= DeltaTime; // 実時間（停止中もこのコンポーネントは進む）
		if (LoadingRemaining <= 0.f)
		{
			BeginGameplay();
		}
	}
	UpdateGuides(DeltaTime);
}

bool UFloorScreenFlowComponent::IsGameplayInputBlocked(const AController* Controller)
{
	if (!Controller)
	{
		return false;
	}
	if (const UWorld* World = Controller->GetWorld(); World && World->IsPaused())
	{
		return true;
	}
	const UFloorScreenFlowComponent* Flow = Controller->FindComponentByClass<UFloorScreenFlowComponent>();
	const UFloorMapComponent* Map = Controller->FindComponentByClass<UFloorMapComponent>();
	const UFloorInteractionComponent* Interaction = Controller->FindComponentByClass<UFloorInteractionComponent>();
	return (Flow && Flow->GetScreen() != EFloorScreen::None) || (Map && Map->IsMapOpen()) || (Interaction && Interaction->IsMenuOpen());
}

void UFloorScreenFlowComponent::FinishIntro()
{
	if (Screen == EFloorScreen::Intro)
	{
		BeginGameplay();
	}
}
