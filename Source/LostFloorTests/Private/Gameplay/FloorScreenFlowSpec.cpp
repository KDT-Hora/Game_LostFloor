// LOST FLOOR - 画面遷移（簡易）のテスト（P3-07）
// 仕様: LF-FLW-001（タイトル: 初回はニューゲームが主な選択）、002（上書き確認・誤操作で消さない）、
//       003（コンティニューは最後に保存したスロット・破損は選ぶ前に警告）、004（ポーズメニューの遷移）、
//       005（ポーズ中は構造移動・自動変更タイマー・安全時間が進まない）、011（ロード中は世界を止める）、
//       013（操作ガイドは初回だけ・再確認できる）、LF-SAV-013（緊急復帰は確認あり）
// 区画は初期パズル A01P01。ワールドの開き直しを伴う遷移（タイトルへ戻る・別マップのロード）はゲームインスタンスの無い
// テストワールドでは同じワールドで行う。

#include "Misc/AutomationTest.h"
#include "Fixtures/FloorTestZone.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorStructureEvent.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorLayoutData.h"
#include "Gameplay/FloorScreenFlowComponent.h"
#include "Gameplay/FloorRespawnComponent.h"
#include "Gameplay/FloorMapComponent.h"
#include "Save/FloorSaveSubsystem.h"
#include "Gameplay/FloorText.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/ConfigCacheIni.h"

namespace FloorScreenFlowTest
{
	const TCHAR* Prefix = TEXT("LFTestScreen_Slot");
	const TCHAR* GuideSection = TEXT("LostFloorTest.Guides");

	FString SlotFilePath(int32 Slot)
	{
		return FPaths::ProjectSavedDir() / TEXT("SaveGames") / FString::Printf(TEXT("%s%d.sav"), Prefix, Slot);
	}

	void DeleteTestFiles()
	{
		for (int32 Slot = 1; Slot <= UFloorSaveSubsystem::NumSlots; ++Slot)
		{
			IFileManager::Get().Delete(*SlotFilePath(Slot), false, true, true);
			IFileManager::Get().Delete(*(FPaths::ProjectSavedDir() / TEXT("SaveGames") / FString::Printf(TEXT("%s%d_Backup.sav"), Prefix, Slot)), false, true, true);
		}
		GConfig->EmptySection(GuideSection, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

BEGIN_DEFINE_SPEC(FFloorScreenFlowSpec, "LostFloor.Gameplay.ScreenFlow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	TUniquePtr<FFloorTestWorld> TestWorld;
	FFloorA01P01Zone Zone;
	APlayerController* PC = nullptr;
	ACharacter* Character = nullptr;
	UFloorRespawnComponent* Respawn = nullptr;
	UFloorMapComponent* Map = nullptr;
	UFloorScreenFlowComponent* Flow = nullptr;
	UFloorSaveSubsystem* Save = nullptr;

	void BuildWorld()
	{
		TestWorld = MakeUnique<FFloorTestWorld>();
		Zone = FFloorA01P01Zone::Spawn(TestWorld->Get());
		Zone.Manager->PlayerFootLocationOverride.Reset();
		Zone.Manager->EntranceModule = FFloorA01P01Zone::IdA;
		Zone.Manager->EntranceLocalOffset = FVector(-100.f, 0.f, 0.f);
		Save = TestWorld->Get()->GetSubsystem<UFloorSaveSubsystem>();
		Save->SlotPrefix = FloorScreenFlowTest::Prefix;
		PC = TestWorld->Get()->SpawnActor<APlayerController>();
		// GameMode の無いワールドでも停止を記録できるように（GameMode::SetPause と同じく PlayerState を pauser にする）
		PC->PlayerState = TestWorld->Get()->SpawnActor<APlayerState>();
		Character = TestWorld->Get()->SpawnActor<ACharacter>(FVector(-100.f, 0.f, 100.f), FRotator::ZeroRotator);
		Character->SetActorLocation(FVector(-100.f, 0.f, Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
		PC->Possess(Character);
		Respawn = NewObject<UFloorRespawnComponent>(PC);
		Respawn->RegisterComponent();
		Map = NewObject<UFloorMapComponent>(PC);
		Map->bShowDefaultWidget = false;
		Map->RegisterComponent();
		Flow = NewObject<UFloorScreenFlowComponent>(PC);
		Flow->bShowDefaultWidget = false;
		Flow->GuideConfigSection = FloorScreenFlowTest::GuideSection;
		Flow->MinLoadingSeconds = 1.f;
		Flow->RegisterComponent();
		TestWorld->Tick(0.05f);
	}

	FTransform TransformOfC() const { return Zone.C->GetActorTransform(); }

	FString Labels() const
	{
		TArray<FString> Out;
		for (const FFloorScreenItem& Item : Flow->GetItems())
		{
			Out.Add(StaticEnum<EFloorScreenAction>()->GetNameStringByValue((int64)Item.Action) + (Item.bEnabled ? TEXT("") : TEXT("(x)")));
		}
		return FString::Join(Out, TEXT(","));
	}
END_DEFINE_SPEC(FFloorScreenFlowSpec)

void FFloorScreenFlowSpec::Define()
{
	BeforeEach([this]()
	{
		FloorScreenFlowTest::DeleteTestFiles();
		BuildWorld();
	});

	AfterEach([this]()
	{
		TestWorld.Reset();
		FloorScreenFlowTest::DeleteTestFiles();
	});

	// LF-FLW-005: ポーズ中は構造移動が進まない。再開すると続きから動く
	It(TEXT("PauseStopsStructureMovement"), [this]()
	{
		TestEqual(TEXT("in game"), Flow->GetScreen(), EFloorScreen::None);
		Zone.Manager->RequestApplyLayout(Zone.P1);
		TestWorld->Tick(0.3f);
		TestTrue(TEXT("moving"), Zone.Manager->IsStructureChanging());
		TestTrue(TEXT("open pause"), Flow->OpenPauseMenu());
		TestTrue(TEXT("world paused"), Flow->IsWorldPaused());
		const FTransform Before = TransformOfC();
		TestWorld->Tick(3.f);
		TestTrue(TEXT("C did not move while paused"), TransformOfC().Equals(Before, 0.01f));
		TestTrue(TEXT("still changing"), Zone.Manager->IsStructureChanging());

		Flow->Resume();
		TestFalse(TEXT("world running"), Flow->IsWorldPaused());
		TestTrue(TEXT("finishes after resume"), TestWorld->TickUntil([this]() { return !Zone.Manager->IsStructureChanging(); }, 10.f));
	});

	// LF-FLW-005: ポーズ中は自動変更の予兆タイマーが進まない
	It(TEXT("PauseStopsEventTimer"), [this]()
	{
		FActorSpawnParameters Params;
		Params.bDeferConstruction = true;
		AFloorStructureEvent* Event = TestWorld->Get()->SpawnActor<AFloorStructureEvent>(AFloorStructureEvent::StaticClass(), FTransform::Identity, Params);
		Event->EventId = TEXT("EV_TEST_PAUSE");
		Event->ZoneId = FFloorA01P01Zone::ZoneId;
		Event->Layout = Zone.P1;
		Event->WarningSeconds = 2.f;
		Event->FinishSpawning(FTransform::Identity);
		Event->Trigger();
		TestWorld->Tick(0.5f);
		const float Remaining = Event->GetWarningRemaining();
		Flow->OpenPauseMenu();
		TestWorld->Tick(5.f);
		TestEqual(TEXT("warning timer frozen"), Event->GetWarningRemaining(), Remaining);
		TestEqual(TEXT("still warning"), Event->GetState(), EFloorEventState::Warning);
		Flow->Resume();
		TestTrue(TEXT("completes after resume"), TestWorld->TickUntil([Event]() { return Event->GetState() == EFloorEventState::Completed; }, 10.f));
	});

	// LF-FLW-005: ポーズ中は復帰後の安全時間が減らない
	It(TEXT("PauseStopsSafeTime"), [this]()
	{
		TestTrue(TEXT("emergency return"), Respawn->EmergencyReturn());
		TestTrue(TEXT("safe"), Respawn->IsInSafeTime());
		const float Remaining = Respawn->GetSafeRemaining();
		Flow->OpenPauseMenu();
		TestWorld->Tick(3.f);
		TestEqual(TEXT("safe time frozen"), Respawn->GetSafeRemaining(), Remaining);
		Flow->Resume();
		TestWorld->Tick(3.f);
		TestFalse(TEXT("safe time ends after resume"), Respawn->IsInSafeTime());
	});

	// LF-FLW-005: マップを開いても世界は進まない。閉じるとポーズメニューに戻る
	It(TEXT("MapPausesWorld"), [this]()
	{
		Map->OpenMap();
		TestTrue(TEXT("paused by map"), Flow->IsWorldPaused());
		Map->CloseMap();
		TestFalse(TEXT("running after map"), Flow->IsWorldPaused());

		Flow->OpenPauseMenu();
		TestTrue(TEXT("select map"), Flow->SelectAction(EFloorScreenAction::OpenMap));
		Flow->Confirm();
		TestTrue(TEXT("map open"), Map->IsMapOpen());
		Map->CloseMap();
		TestEqual(TEXT("back to pause menu"), Flow->GetScreen(), EFloorScreen::Pause);
		TestTrue(TEXT("still paused"), Flow->IsWorldPaused());
	});

	// LF-FLW-004 / LF-SAV-013: ポーズメニューの遷移。緊急復帰は確認してから
	It(TEXT("PauseMenuTransitions"), [this]()
	{
		Flow->OpenPauseMenu();
		TestEqual(TEXT("pause items"), Labels(), FString(TEXT("Resume,OpenMap,Guides,EmergencyReturn,ReturnToTitle")));
		TestEqual(TEXT("resume selected"), Flow->GetSelection(), 0);
		Flow->MoveSelection(-1);
		TestEqual(TEXT("wraps to last"), Flow->GetSelection(), 4);

		TestTrue(TEXT("select emergency"), Flow->SelectAction(EFloorScreenAction::EmergencyReturn));
		Flow->Confirm();
		TestEqual(TEXT("confirm"), Flow->GetScreen(), EFloorScreen::Confirm);
		TestEqual(TEXT("no first"), Labels(), FString(TEXT("No,Yes")));
		TestEqual(TEXT("default no"), Flow->GetSelection(), 0);
		Flow->Confirm(); // いいえ
		TestEqual(TEXT("back to pause"), Flow->GetScreen(), EFloorScreen::Pause);

		Character->SetActorLocation(FVector(400.f, 0.f, Character->GetActorLocation().Z)); // B
		Flow->SelectAction(EFloorScreenAction::EmergencyReturn);
		Flow->Confirm();
		Flow->SelectAction(EFloorScreenAction::Yes);
		Flow->Confirm();
		TestEqual(TEXT("in game"), Flow->GetScreen(), EFloorScreen::None);
		TestFalse(TEXT("running"), Flow->IsWorldPaused());
		TestTrue(TEXT("at entrance"), FVector::Dist2D(Character->GetActorLocation(), FVector(-100.f, 0.f, 0.f)) < 1.f);

		Flow->OpenPauseMenu();
		Flow->Back();
		TestEqual(TEXT("back resumes"), Flow->GetScreen(), EFloorScreen::None);
	});

	// LF-FLW-001 / 002: 初回はニューゲームが主な選択。空きスロットはそのまま始め、既存は確認（初期は「いいえ」）
	It(TEXT("TitleNewGameAndOverwriteConfirm"), [this]()
	{
		Flow->ShowTitle();
		TestEqual(TEXT("title"), Flow->GetScreen(), EFloorScreen::Title);
		TestTrue(TEXT("paused on title"), Flow->IsWorldPaused());
		TestTrue(TEXT("front end"), Flow->IsFrontEndOpen());
		TestEqual(TEXT("no saves: continue/load disabled"), Labels(), FString(TEXT("NewGame,Continue(x),Load(x),Quit")));
		TestEqual(TEXT("new game is primary"), Flow->GetSelection(), 0);
		Map->OpenMap();
		TestFalse(TEXT("no map on title"), Map->IsMapOpen());

		Flow->Confirm();
		TestEqual(TEXT("slot select"), Flow->GetScreen(), EFloorScreen::SlotSelect);
		TestTrue(TEXT("slot 2"), Flow->SelectAction(EFloorScreenAction::Slot, 2));
		Flow->Confirm();
		TestEqual(TEXT("started"), Flow->GetScreen(), EFloorScreen::None);
		TestFalse(TEXT("running"), Flow->IsWorldPaused());
		TestEqual(TEXT("active slot"), Save->GetActiveSlot(), 2);
		TestWorld->Tick(0.2f);
		TestEqual(TEXT("slot 2 written"), Save->GetSlotSummary(2).State, EFloorLoadResult::Loaded);

		// 既存スロットへのニューゲーム
		Flow->ShowTitle();
		TestEqual(TEXT("continue is primary when saved"), Flow->GetSelection(), 1);
		Flow->SelectAction(EFloorScreenAction::NewGame);
		Flow->Confirm();
		Flow->SelectAction(EFloorScreenAction::Slot, 2);
		Flow->Confirm();
		TestEqual(TEXT("overwrite confirm"), Flow->GetScreen(), EFloorScreen::Confirm);
		TestEqual(TEXT("default no"), Flow->GetSelection(), 0);
		Flow->Confirm(); // いいえ
		TestEqual(TEXT("back to slots"), Flow->GetScreen(), EFloorScreen::SlotSelect);
		TestEqual(TEXT("not deleted"), Save->GetSlotSummary(2).State, EFloorLoadResult::Loaded);
		Flow->Confirm();
		Flow->SelectAction(EFloorScreenAction::Yes);
		Flow->Confirm();
		TestEqual(TEXT("started again"), Flow->GetScreen(), EFloorScreen::None);
	});

	// LF-FLW-003: コンティニューは最後に保存したスロット。破損は選ぶ前に警告し、ロードでは選べない
	It(TEXT("ContinueAndCorruptSlot"), [this]()
	{
		TestEqual(TEXT("save 1"), Save->ManualSave(1), EFloorSaveResult::Saved);
		FPlatformProcess::Sleep(0.01f);
		TestEqual(TEXT("save 3"), Save->ManualSave(3), EFloorSaveResult::Saved);
		TArray<uint8> Garbage;
		Garbage.Init(0x5A, 64);
		TestTrue(TEXT("write corrupt 2"), FFileHelper::SaveArrayToFile(Garbage, *FloorScreenFlowTest::SlotFilePath(2)));

		Flow->ShowTitle();
		TestEqual(TEXT("continue slot"), Flow->FindContinueSlot(), 3);
		Flow->SelectAction(EFloorScreenAction::Load);
		Flow->Confirm();
		TestEqual(TEXT("load slots"), Labels(), FString(TEXT("Slot,Slot(x),Slot,Back")));
		TestTrue(TEXT("corrupt warned"), Flow->GetItems()[1].Label.ToString().Contains(FloorText::Get(TEXT("UI_SlotCorrupt")).ToString()));
		Flow->Back();
		TestEqual(TEXT("back to title"), Flow->GetScreen(), EFloorScreen::Title);
	});

	// LF-FLW-011: ロード表示の間は世界を止め、終わったらゲームに戻る。状態は読み込まれている
	It(TEXT("LoadingKeepsWorldStopped"), [this]()
	{
		Zone.Manager->RequestApplyLayout(Zone.P1);
		TestTrue(TEXT("applied"), TestWorld->TickUntil([this]() { return !Zone.Manager->IsStructureChanging(); }, 10.f));
		TestEqual(TEXT("save"), Save->ManualSave(1), EFloorSaveResult::Saved); // 開始チェックポイント（P0）が保存される
		Zone.Manager->RequestApplyLayout(Zone.P2);
		TestTrue(TEXT("applied P2"), TestWorld->TickUntil([this]() { return !Zone.Manager->IsStructureChanging(); }, 10.f));

		Flow->ShowTitle();
		Flow->SelectAction(EFloorScreenAction::Continue);
		Flow->Confirm();
		TestEqual(TEXT("loading"), Flow->GetScreen(), EFloorScreen::Loading);
		TestTrue(TEXT("paused while loading"), Flow->IsWorldPaused());
		TestFalse(TEXT("loading text"), Flow->GetLoadingText().IsEmpty());
		TestWorld->Tick(0.5f);
		TestEqual(TEXT("still loading"), Flow->GetScreen(), EFloorScreen::Loading);
		TestWorld->Tick(1.f);
		TestEqual(TEXT("in game"), Flow->GetScreen(), EFloorScreen::None);
		TestFalse(TEXT("running"), Flow->IsWorldPaused());
		FIntVector Slot;
		int32 Yaw = 0;
		Zone.Manager->GetCurrentPlacement(Zone.C, Slot, Yaw);
		TestEqual(TEXT("checkpoint state loaded (P0)"), Slot, FIntVector(2, 1, 0));
		TestEqual(TEXT("active slot"), Save->GetActiveSlot(), 1);
	});

	// LF-FLW-013: ガイドは初回だけ。ポーズメニューから再確認できる
	It(TEXT("GuidesFirstTimeOnly"), [this]()
	{
		TestEqual(TEXT("move guide on start"), Flow->GetActiveGuide(), FName(TEXT("Move")));
		TestTrue(TEXT("seen"), Flow->HasSeenGuide(TEXT("Move")));
		TestFalse(TEXT("not again"), Flow->ShowGuide(TEXT("Move")));
		TestFalse(TEXT("interact not yet (no terminal nearby)"), Flow->HasSeenGuide(TEXT("Interact")));
		TestWorld->Tick(Flow->GuideSeconds + 0.5f);
		TestEqual(TEXT("scan/map guide next"), Flow->GetActiveGuide(), FName(TEXT("ScanMap")));

		Flow->OpenPauseMenu();
		const FName Before = Flow->GetActiveGuide();
		TestWorld->Tick(Flow->GuideSeconds + 1.f);
		TestEqual(TEXT("guide time frozen while paused"), Flow->GetActiveGuide(), Before);
		Flow->SelectAction(EFloorScreenAction::Guides);
		Flow->Confirm();
		TestEqual(TEXT("guides screen"), Flow->GetScreen(), EFloorScreen::Guides);
		Flow->SelectAction(EFloorScreenAction::ShowGuide, 0);
		Flow->Confirm();
		TestEqual(TEXT("re-shown"), Flow->GetActiveGuide(), FName(TEXT("Move")));
		Flow->Back();
		TestEqual(TEXT("back to pause"), Flow->GetScreen(), EFloorScreen::Pause);

		// 既読は記録され、次のワールドでは出ない
		TestWorld.Reset();
		BuildWorld();
		TestTrue(TEXT("no guide in new world"), Flow->GetActiveGuide().IsNone());
	});

	// K-09: マップ・ポーズ・タイトルの表示中はジャンプ・スキャン等のゲーム操作を止める
	It(TEXT("GameplayInputBlockedWhileUiOpen"), [this]()
	{
		TestFalse(TEXT("free in game"), UFloorScreenFlowComponent::IsGameplayInputBlocked(PC));
		Map->OpenMap();
		TestTrue(TEXT("blocked while map open"), UFloorScreenFlowComponent::IsGameplayInputBlocked(PC));
		Map->CloseMap();
		TestFalse(TEXT("free after map"), UFloorScreenFlowComponent::IsGameplayInputBlocked(PC));
		Flow->OpenPauseMenu();
		TestTrue(TEXT("blocked while paused"), UFloorScreenFlowComponent::IsGameplayInputBlocked(PC));
		Flow->Resume();
		Flow->ShowTitle();
		TestTrue(TEXT("blocked on title"), UFloorScreenFlowComponent::IsGameplayInputBlocked(PC));
	});

	// LF-FLW-004: タイトルへ戻るは確認してから
	It(TEXT("ReturnToTitleNeedsConfirm"), [this]()
	{
		Flow->OpenPauseMenu();
		Flow->SelectAction(EFloorScreenAction::ReturnToTitle);
		Flow->Confirm();
		TestEqual(TEXT("confirm"), Flow->GetScreen(), EFloorScreen::Confirm);
		TestFalse(TEXT("confirm body"), Flow->GetBodyText().IsEmpty());
		Flow->SelectAction(EFloorScreenAction::Yes);
		Flow->Confirm();
		TestEqual(TEXT("title"), Flow->GetScreen(), EFloorScreen::Title);
		TestTrue(TEXT("paused"), Flow->IsWorldPaused());
	});
}
