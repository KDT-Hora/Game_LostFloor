// LOST FLOOR - 緊急復帰と区画の入口のテスト（P3-06）
// 仕様: LF-SAV-012（パズル初期化）、LF-SAV-013（緊急復帰: 入口へ戻し区画の可変状態を初期化、ペナルティなし）、
//       LF-TST-023（端末初期化と緊急復帰が同じ開始状態）、LF-TST-028（記録・権限は残る）、LF-LOOP-010

#include "Misc/AutomationTest.h"
#include "Fixtures/FloorTestZone.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorStructureEvent.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorLayoutData.h"
#include "Power/FloorPowerNodeComponent.h"
#include "Facility/FloorDoor.h"
#include "Gameplay/FloorRespawnComponent.h"
#include "Gameplay/FloorExplorationSubsystem.h"
#include "Save/FloorSaveSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"

BEGIN_DEFINE_SPEC(FFloorEmergencyReturnSpec, "LostFloor.Gameplay.EmergencyReturn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	TUniquePtr<FFloorTestWorld> TestWorld;
	FFloorA01P01Zone Zone;
	APlayerController* PC = nullptr;
	ACharacter* Character = nullptr;
	UFloorRespawnComponent* Respawn = nullptr;
	float HalfHeight = 0.f;

	void PutFoot(const FVector& Foot)
	{
		Character->SetActorLocation(Foot + FVector(0.f, 0.f, HalfHeight));
		TestWorld->Tick(0.05f); // 今いる区画を更新
	}

	void ApplyAndWait(UFloorLayoutData* Layout)
	{
		Zone.Manager->RequestApplyLayout(Layout);
		TestWorld->TickUntil([this]() { return !Zone.Manager->IsStructureChanging(); }, 10.f);
	}

	/** S2（P1 + 電源 ON・扉が開いた状態）にする */
	void MakeS2()
	{
		ApplyAndWait(Zone.P1);
		Zone.Manager->SetPowerNodeOn(TEXT("PS_C"), true);
		TestWorld->TickUntil([this]() { return Zone.DoorCD->GetDoorState() == EFloorDoorState::Open; }, 5.f);
	}

	/** 区画の可変状態を比べられる文字列にする（配置・電源・扉・固定） */
	FString Describe(const FFloorZoneSnapshot& S)
	{
		FString Out = S.LayoutId.ToString() + TEXT("|");
		TArray<FName> Keys;
		S.Modules.GetKeys(Keys);
		Keys.Sort(FNameLexicalLess());
		for (const FName& Key : Keys)
		{
			Out += FString::Printf(TEXT("%s=%s/%d;"), *Key.ToString(), *S.Modules[Key].Slot.ToString(), S.Modules[Key].YawSteps);
		}
		for (const TPair<FName, bool>& Pair : S.PowerSwitches)
		{
			Out += FString::Printf(TEXT("%s=%d;"), *Pair.Key.ToString(), Pair.Value ? 1 : 0);
		}
		for (const TPair<FName, uint8>& Pair : S.Doors)
		{
			Out += FString::Printf(TEXT("%s=%d;"), *Pair.Key.ToString(), Pair.Value);
		}
		Out += FString::Printf(TEXT("anchors=%d"), S.AnchoredModules.Num());
		return Out;
	}
END_DEFINE_SPEC(FFloorEmergencyReturnSpec)

void FFloorEmergencyReturnSpec::Define()
{
	BeforeEach([this]()
	{
		TestWorld = MakeUnique<FFloorTestWorld>();
		Zone = FFloorA01P01Zone::Spawn(TestWorld->Get());
		Zone.Manager->PlayerFootLocationOverride.Reset(); // 自キャラの実際の位置で判定する
		Zone.Manager->EntranceModule = FFloorA01P01Zone::IdA;
		Zone.Manager->EntranceLocalOffset = FVector(-100.f, 0.f, 0.f); // PLAYER_START（03 §3）
		PC = TestWorld->Get()->SpawnActor<APlayerController>();
		Character = TestWorld->Get()->SpawnActor<ACharacter>(FVector(-100.f, 0.f, 100.f), FRotator::ZeroRotator);
		HalfHeight = Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		PC->Possess(Character);
		Respawn = NewObject<UFloorRespawnComponent>(PC);
		Respawn->RegisterComponent();
		PutFoot(FVector(-100.f, 0.f, 0.f));
	});

	AfterEach([this]()
	{
		TestWorld.Reset();
	});

	It(TEXT("EntranceTransform"), [this]()
	{
		FTransform Entrance;
		TestTrue(TEXT("entrance"), Zone.Manager->GetEntranceTransform(Entrance));
		TestTrue(TEXT("at PLAYER_START"), Entrance.GetLocation().Equals(FVector(-100.f, 0.f, 0.f), 1.f));
		Zone.Manager->EntranceModule = NAME_None;
		TestTrue(TEXT("fallback to a fixed module"), Zone.Manager->GetEntranceTransform(Entrance));
	});

	// LF-TST-023: 端末の初期化と緊急復帰が同じ開始状態になる
	It(TEXT("SameStateAsTerminalReset"), [this]()
	{
		MakeS2();
		TestTrue(TEXT("terminal reset"), Zone.Manager->ResetPuzzle());
		const FString AfterTerminal = Describe(Zone.Manager->CaptureSnapshot());

		MakeS2();
		PutFoot(FVector(800.f, 0.f, 0.f)); // C の中（P1 の位置）
		TestEqual(TEXT("current zone"), Respawn->GetCurrentZoneManager(), Zone.Manager);
		TestTrue(TEXT("can return"), Respawn->CanEmergencyReturn());
		TestTrue(TEXT("emergency return"), Respawn->EmergencyReturn());
		TestEqual(TEXT("same start state"), Describe(Zone.Manager->CaptureSnapshot()), AfterTerminal);
		TestEqual(TEXT("equals the zone start snapshot"), AfterTerminal, Describe(Zone.Manager->GetInitialSnapshot()));
		TestTrue(TEXT("at entrance"), FVector::Dist2D(Character->GetActorLocation(), FVector(-100.f, 0.f, 0.f)) < 1.f);
		TestTrue(TEXT("safe time"), Respawn->IsInSafeTime());
	});

	// LF-TST-028: 記録・探索・権限は残る（ペナルティなし）
	It(TEXT("KeepsPersistentProgress"), [this]()
	{
		UFloorSaveSubsystem* Save = TestWorld->Get()->GetSubsystem<UFloorSaveSubsystem>();
		Save->AddRecord(TEXT("LOG_TEST_01"));
		Save->SetFlag(TEXT("FLAG_TEST"));
		Save->SetAccessLevel(2);
		TestWorld->Get()->GetSubsystem<UFloorExplorationSubsystem>()->MarkScanned(FFloorA01P01Zone::IdC);
		MakeS2();
		PutFoot(FVector(1200.f, 0.f, 0.f)); // D
		TestTrue(TEXT("return"), Respawn->EmergencyReturn());
		TestTrue(TEXT("record kept"), Save->GetProgress().Records.Contains(TEXT("LOG_TEST_01")));
		TestTrue(TEXT("flag kept"), Save->HasFlag(TEXT("FLAG_TEST")));
		TestEqual(TEXT("access kept"), Zone.Manager->PlayerAccessLevel, 2);
		TestTrue(TEXT("exploration kept"), TestWorld->Get()->GetSubsystem<UFloorExplorationSubsystem>()->GetDiscovery(FFloorA01P01Zone::IdC).bScanned);
	});

	It(TEXT("RefusedWhileStructureChanging"), [this]()
	{
		Zone.Manager->RequestApplyLayout(Zone.P1);
		TestWorld->Tick(0.1f);
		TestTrue(TEXT("changing"), Zone.Manager->IsStructureChanging());
		TestFalse(TEXT("cannot"), Respawn->CanEmergencyReturn());
		TestFalse(TEXT("refused"), Respawn->EmergencyReturn());
	});

	// 区画の外（落下中など）でも最後にいた区画へ戻せる
	It(TEXT("UsesLastZoneWhenOutside"), [this]()
	{
		PutFoot(FVector(400.f, 0.f, 0.f)); // B
		Character->SetActorLocation(FVector(400.f, 3000.f, HalfHeight)); // どのモジュールにもいない
		TestWorld->Tick(0.05f);
		TestEqual(TEXT("last zone"), Respawn->GetCurrentZoneManager(), Zone.Manager);
		TestTrue(TEXT("return"), Respawn->EmergencyReturn());
	});

	// 発生済み・未完了の自動イベントは待機に戻る（区画の可変状態の一部）
	It(TEXT("PendingEventGoesBackToIdle"), [this]()
	{
		FActorSpawnParameters Params;
		Params.bDeferConstruction = true;
		AFloorStructureEvent* Event = TestWorld->Get()->SpawnActor<AFloorStructureEvent>(AFloorStructureEvent::StaticClass(), FTransform::Identity, Params);
		Event->EventId = TEXT("EV_TEST_RESET");
		Event->ZoneId = FFloorA01P01Zone::ZoneId;
		Event->Layout = Zone.P1;
		Event->WarningSeconds = 0.5f;
		Event->UnsafeModules = { FFloorA01P01Zone::IdB };
		Event->FinishSpawning(FTransform::Identity);

		PutFoot(FVector(400.f, 0.f, 0.f)); // B（Unsafe）
		Event->Trigger();
		TestWorld->Tick(1.f);
		TestEqual(TEXT("deferred"), Event->GetState(), EFloorEventState::Deferred);
		TestTrue(TEXT("return"), Respawn->EmergencyReturn());
		TestEqual(TEXT("back to idle"), Event->GetState(), EFloorEventState::Idle);
		TestWorld->Tick(2.f);
		FIntVector Slot;
		int32 Yaw = 0;
		Zone.Manager->GetCurrentPlacement(Zone.C, Slot, Yaw);
		TestEqual(TEXT("event did not run"), Slot, FIntVector(2, 1, 0));
		TestTrue(TEXT("can trigger again"), Event->Trigger());
	});
}
