// LOST FLOOR - インタラクトの優先順位と操作中ロックのテスト（P2-02）
// 仕様: LF-PLY-007（重なった対象の選択）、LF-PLY-008（操作終了でロックを確実に解除）、LF-MOV-014

#include "Misc/AutomationTest.h"
#include "Fixtures/FloorTestZone.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorModule.h"
#include "Gameplay/FloorInteractable.h"
#include "Gameplay/FloorInteractionComponent.h"
#include "Gameplay/FloorTerminals.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"

BEGIN_DEFINE_SPEC(FFloorInteractionSpec, "LostFloor.Gameplay.Interaction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	TUniquePtr<FFloorTestWorld> TestWorld;
	FFloorA01P01Zone Zone;
	APlayerController* PC = nullptr;
	ACharacter* Character = nullptr;
	UFloorInteractionComponent* Interaction = nullptr;
	AFloorStructureTerminal* North = nullptr;
	AFloorPowerTerminal* South = nullptr;

	template <typename T>
	T* SpawnTerminal(const FVector& Location)
	{
		T* Terminal = TestWorld->Get()->SpawnActor<T>(Location, FRotator::ZeroRotator);
		Terminal->ZoneId = FFloorA01P01Zone::ZoneId;
		Terminal->AttachToActor(Zone.A, FAttachmentTransformRules::KeepWorldTransform);
		return Terminal;
	}

	void Face(float Yaw)
	{
		PC->SetControlRotation(FRotator(0.f, Yaw, 0.f));
		Interaction->UpdateFocus();
	}
END_DEFINE_SPEC(FFloorInteractionSpec)

void FFloorInteractionSpec::Define()
{
	Describe(TEXT("Candidate"), [this]()
	{
		It(TEXT("PriorityThenFacingThenDistance"), [this]()
		{
			FFloorInteractCandidate High{ 5, -1.f, 200.f };
			FFloorInteractCandidate FacingFar{ 0, 0.9f, 200.f };
			FFloorInteractCandidate BehindNear{ 0, -0.9f, 50.f };
			FFloorInteractCandidate FacingNear{ 0, 0.8f, 100.f };
			TestTrue(TEXT("priority wins over facing"), High.IsBetterThan(FacingFar));
			TestTrue(TEXT("facing wins over distance"), FacingFar.IsBetterThan(BehindNear));
			TestTrue(TEXT("distance breaks ties"), FacingNear.IsBetterThan(FacingFar));
		});
	});

	Describe(TEXT("World"), [this]()
	{
		BeforeEach([this]()
		{
			TestWorld = MakeUnique<FFloorTestWorld>();
			Zone = FFloorA01P01Zone::Spawn(TestWorld->Get());
			UWorld* World = TestWorld->Get();
			PC = World->SpawnActor<APlayerController>();
			Character = World->SpawnActor<ACharacter>(FVector(-100.f, 0.f, 100.f), FRotator::ZeroRotator);
			PC->Possess(Character);
			Interaction = NewObject<UFloorInteractionComponent>(PC);
			Interaction->bShowDefaultHud = false;
			Interaction->RegisterComponent();
			// A の中、開始位置から同じ距離の北と南に端末
			North = SpawnTerminal<AFloorStructureTerminal>(FVector(-100.f, 150.f, 0.f));
			South = SpawnTerminal<AFloorPowerTerminal>(FVector(-100.f, -150.f, 0.f));
			South->NodeId = TEXT("PS_C");
		});

		AfterEach([this]()
		{
			TestWorld.Reset();
		});

		It(TEXT("PrefersTargetInFront"), [this]()
		{
			Face(90.f);
			TestTrue(TEXT("north when facing north"), Interaction->GetFocused() == North);
			Face(-90.f);
			TestTrue(TEXT("south when facing south"), Interaction->GetFocused() == South);
		});

		It(TEXT("PrefersHigherPriority"), [this]()
		{
			South->InteractPriority = 10;
			Face(90.f);
			TestTrue(TEXT("priority beats facing"), Interaction->GetFocused() == South);
		});

		It(TEXT("IgnoresTargetsBehindWalls"), [this]()
		{
			// B の中（A との間に壁がある位置）の端末は選ばない
			AFloorPowerTerminal* Behind = TestWorld->Get()->SpawnActor<AFloorPowerTerminal>(FVector(260.f, 120.f, 0.f), FRotator::ZeroRotator);
			Behind->InteractRadius = 1000.f;
			Behind->InteractPriority = 100;
			Face(0.f);
			TestTrue(TEXT("not through wall"), Interaction->GetFocused() != Behind);
		});

		// LF-PLY-008: メニューを開くと移動を止め、閉じると必ず戻る
		It(TEXT("MenuLocksAndReleasesMovement"), [this]()
		{
			Face(90.f);
			Interaction->Interact();
			TestTrue(TEXT("menu open"), Interaction->IsMenuOpen());
			TestTrue(TEXT("move locked"), PC->IsMoveInputIgnored());
			Interaction->CloseMenu();
			TestFalse(TEXT("menu closed"), Interaction->IsMenuOpen());
			TestFalse(TEXT("move released"), PC->IsMoveInputIgnored());
			Interaction->CloseMenu(); // 二重に閉じてもロック数が崩れない
			TestFalse(TEXT("still released"), PC->IsMoveInputIgnored());
		});

		It(TEXT("WalkingAwayClosesMenu"), [this]()
		{
			Face(90.f);
			Interaction->Interact();
			Character->SetActorLocation(FVector(100.f, -150.f, 100.f));
			TestWorld->Tick(0.1f);
			TestFalse(TEXT("closed"), Interaction->IsMenuOpen());
			TestFalse(TEXT("released"), PC->IsMoveInputIgnored());
		});

		// 端末から構造変更を実行: メニューは閉じ、変更中は Manager がロックし、終わったら操作できる（LF-MOV-014）
		It(TEXT("ExecutingLayoutLeavesNoLockAfterChange"), [this]()
		{
			Face(90.f);
			Interaction->Interact();
			Interaction->MoveSelection(1); // P1
			Interaction->Interact();
			TestFalse(TEXT("menu closed on execute"), Interaction->IsMenuOpen());
			TestTrue(TEXT("changing"), Zone.Manager->IsStructureChanging());
			TestTrue(TEXT("locked while changing"), PC->IsMoveInputIgnored());
			TestFalse(TEXT("cannot interact while changing"), North->CanInteract(Character));
			TestTrue(TEXT("finished"), TestWorld->TickUntil([this]() { return !Zone.Manager->IsStructureChanging(); }, 10.f));
			TestFalse(TEXT("released after change"), PC->IsMoveInputIgnored());
			TestTrue(TEXT("can interact again"), North->CanInteract(Character));
		});

		It(TEXT("EndPlayReleasesLock"), [this]()
		{
			Face(90.f);
			Interaction->Interact();
			Interaction->DestroyComponent();
			TestFalse(TEXT("released"), PC->IsMoveInputIgnored());
		});
	});
}
