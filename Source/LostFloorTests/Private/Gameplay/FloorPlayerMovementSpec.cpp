// LOST FLOOR - 歩行・走行・しゃがみとカメラ遮蔽の壁切り欠きのテスト（P2-01）
// 仕様: LF-PLY-001/002/003/005, LF-ART-004、05_仕様確認事項 Q-24

#include "Misc/AutomationTest.h"
#include "Fixtures/FloorTestZone.h"
#include "Structure/FloorModule.h"
#include "Gameplay/FloorPlayerMovementComponent.h"
#include "Gameplay/FloorCameraCutawayComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"

BEGIN_DEFINE_SPEC(FFloorPlayerMovementSpec, "LostFloor.Gameplay.PlayerMovement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	TUniquePtr<FFloorTestWorld> TestWorld;
	APlayerController* PC = nullptr;
	ACharacter* Character = nullptr;
	UFloorPlayerMovementComponent* Movement = nullptr;
END_DEFINE_SPEC(FFloorPlayerMovementSpec)

void FFloorPlayerMovementSpec::Define()
{
	using namespace FloorTestBuild;

	BeforeEach([this]()
	{
		TestWorld = MakeUnique<FFloorTestWorld>();
		UWorld* World = TestWorld->Get();
		SpawnModule(World, TEXT("TMOV"), TEXT("TMOV_A"), FIntVector(0, 0, 0), false);
		PC = World->SpawnActor<APlayerController>();
		Character = World->SpawnActor<ACharacter>(FVector(0.f, 0.f, 120.f), FRotator::ZeroRotator);
		Character->GetCapsuleComponent()->SetCapsuleSize(42.f, 95.f);
		PC->Possess(Character);
		Movement = NewObject<UFloorPlayerMovementComponent>(PC);
		Movement->RegisterComponent();
		Movement->ConfigureCharacter(Character);
	});

	AfterEach([this]()
	{
		TestWorld.Reset();
	});

	// LF-PLY-002/003
	It(TEXT("RunsOnlyWhileInputIsHeld"), [this]()
	{
		TestEqual(TEXT("walk"), Character->GetCharacterMovement()->MaxWalkSpeed, Movement->WalkSpeed);
		Movement->SetRunning(true);
		TestEqual(TEXT("run"), Character->GetCharacterMovement()->MaxWalkSpeed, Movement->RunSpeed);
		Movement->SetRunning(false);
		TestEqual(TEXT("walk again"), Character->GetCharacterMovement()->MaxWalkSpeed, Movement->WalkSpeed);
	});

	// LF-PLY-005 / LF-ART-004: しゃがみでカプセル高さ 130cm、速度も落ちる
	It(TEXT("CrouchShrinksCapsuleTo130cm"), [this]()
	{
		// テスト用ワールドにはローカルプレイヤーがなく移動シミュレーションが走らないので、要求の確認と実際の縮小を分けて確かめる
		UCharacterMovementComponent* Move = Character->GetCharacterMovement();
		TestTrue(TEXT("can crouch"), Move->CanEverCrouch());
		Movement->ToggleCrouch();
		TestTrue(TEXT("wants to crouch"), Move->bWantsToCrouch);
		Move->Crouch(false);
		TestTrue(TEXT("crouched"), Character->bIsCrouched);
		TestEqual(TEXT("capsule height"), Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * 2.f, 130.f, 0.5f);
		TestEqual(TEXT("crouch speed"), Movement->GetTargetSpeed(), Movement->CrouchSpeed);
		Movement->ToggleCrouch();
		TestFalse(TEXT("wants to stand"), Move->bWantsToCrouch);
	});

	// スキャン中の減速など（LF-SCN-002）
	It(TEXT("SpeedModifiersMultiply"), [this]()
	{
		Movement->SetSpeedModifier(TEXT("Scan"), 0.5f);
		TestEqual(TEXT("half walk"), Character->GetCharacterMovement()->MaxWalkSpeed, Movement->WalkSpeed * 0.5f);
		Movement->ClearSpeedModifier(TEXT("Scan"));
		TestWorld->Tick(0.05f);
		TestEqual(TEXT("restored"), Character->GetCharacterMovement()->MaxWalkSpeed, Movement->WalkSpeed);
	});
}

BEGIN_DEFINE_SPEC(FFloorCameraCutawaySpec, "LostFloor.Gameplay.CameraCutaway",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	TUniquePtr<FFloorTestWorld> TestWorld;
	AFloorModule* Module = nullptr;

	/** 西の壁（ローカル x = -185）のインスタンス */
	int32 FindWestWall()
	{
		return Module->FindWallsCrossing(FVector(-400.f, 0.f, 200.f), FVector(0.f, 0.f, 200.f)).Num() == 1
			? Module->FindWallsCrossing(FVector(-400.f, 0.f, 200.f), FVector(0.f, 0.f, 200.f))[0] : INDEX_NONE;
	}
END_DEFINE_SPEC(FFloorCameraCutawaySpec)

void FFloorCameraCutawaySpec::Define()
{
	using namespace FloorTestBuild;

	BeforeEach([this]()
	{
		TestWorld = MakeUnique<FFloorTestWorld>();
		Module = SpawnModule(TestWorld->Get(), TEXT("TCUT"), TEXT("TCUT_A"), FIntVector(0, 0, 0), false);
		AddConnector(Module, TEXT("E"), FVector(200.f, 0.f, 0.f), 0.f);
		Module->RebuildBlockout();
	});

	AfterEach([this]()
	{
		TestWorld.Reset();
	});

	It(TEXT("BuildsWallsWithOpeningAtConnector"), [this]()
	{
		// 北・南・西は 1 枚ずつ、東は開口の袖壁 2 枚＋垂れ壁 1 枚
		TestEqual(TEXT("walls"), Module->GetWallCount(), 6);
	});

	// カメラ（部屋の外・西側）と自キャラの間の西壁だけを切り欠き、当たり判定は残す
	It(TEXT("CutsOnlyWallsBetweenCameraAndTarget"), [this]()
	{
		const int32 West = FindWestWall();
		if (!TestTrue(TEXT("west wall"), West != INDEX_NONE))
		{
			return;
		}
		const int32 Cut = Module->UpdateCutaway(FVector(-500.f, 0.f, 250.f), FVector(0.f, 0.f, 140.f));
		TestEqual(TEXT("cut count"), Cut, 1);
		TestEqual(TEXT("west wall lowered"), Module->GetVisibleWallHeight(West), Module->CutawayHeight, 0.5f);
		for (int32 i = 0; i < Module->GetWallCount(); ++i)
		{
			if (i != West)
			{
				TestTrue(TEXT("other walls keep height"), Module->GetVisibleWallHeight(i) > Module->CutawayHeight);
			}
		}
	});

	It(TEXT("RestoresWhenNoLongerOccluding"), [this]()
	{
		const int32 West = FindWestWall();
		Module->UpdateCutaway(FVector(-500.f, 0.f, 250.f), FVector(0.f, 0.f, 140.f));
		// カメラが部屋の中に来たら戻る
		TestEqual(TEXT("nothing cut"), Module->UpdateCutaway(FVector(-100.f, 0.f, 250.f), FVector(0.f, 0.f, 140.f)), 0);
		TestEqual(TEXT("west wall restored"), Module->GetVisibleWallHeight(West), 400.f, 0.5f);
	});

	// 開口上の垂れ壁（高さ 300〜400）は切り欠き高さより上なので消える
	It(TEXT("HidesLintelAboveCutHeight"), [this]()
	{
		const TArray<int32> Crossing = Module->FindWallsCrossing(FVector(500.f, 0.f, 350.f), FVector(0.f, 0.f, 350.f));
		TestEqual(TEXT("lintel only"), Crossing.Num(), 1);
		Module->UpdateCutaway(FVector(500.f, 0.f, 350.f), FVector(0.f, 0.f, 350.f));
		if (Crossing.Num() == 1)
		{
			TestEqual(TEXT("lintel hidden"), Module->GetVisibleWallHeight(Crossing[0]), 0.f, 0.5f);
		}
	});

	It(TEXT("ComponentUpdatesAllModules"), [this]()
	{
		APlayerController* PC = TestWorld->Get()->SpawnActor<APlayerController>();
		UFloorCameraCutawayComponent* Cutaway = NewObject<UFloorCameraCutawayComponent>(PC);
		Cutaway->RegisterComponent();
		TestEqual(TEXT("cut through component"), Cutaway->UpdateCutaway(FVector(-500.f, 0.f, 250.f), FVector(0.f, 0.f, 140.f)), 1);
		TestEqual(TEXT("cleared"), Cutaway->UpdateCutaway(FVector::ZeroVector, FVector::ZeroVector), 0);
	});
}
