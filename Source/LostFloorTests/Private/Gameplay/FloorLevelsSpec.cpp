// LOST FLOOR - 上下の階の見せ方と階段のテスト（P3-09）
// 仕様: K-07（上の階の床がカメラに映る → 自キャラより上の階を見た目だけ隠す, LF-PLY-001）、
//       K-10（モジュール内の階段で歩いて階層を移動する, LF-PLY-006）
// 階段室はテストマップ Lvl_Test_MapUI の TMAP_STAIR と同じ形: 1F の北半分に東へ上る階段（西端は 1F の踊り場）、2F は南半分が床。

#include "Misc/AutomationTest.h"
#include "Fixtures/FloorTestZone.h"
#include "Structure/FloorModule.h"
#include "Gameplay/FloorCameraCutawayComponent.h"
#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"

namespace FloorLevelsTest
{
	const FName Zone(TEXT("TLVL"));

	AFloorModule* SpawnStairModule(UWorld* World)
	{
		AFloorModule* Stair = FloorTestBuild::SpawnModule(World, Zone, TEXT("TLVL_STAIR"), FIntVector(0, 0, 0), false);
		Stair->FootprintCells = { FIntVector(0, 0, 0), FIntVector(1, 0, 0), FIntVector(0, 0, 1), FIntVector(1, 0, 1) };
		FFloorStairDesc& Desc = Stair->Stairs.AddDefaulted_GetRef();
		Desc.Start = FVector(-50.f, 85.f, 0.f);
		Desc.DirectionYawSteps = 0;
		Desc.Length = 620.f;
		Desc.Width = 170.f;
		Stair->RebuildBlockout();
		return Stair;
	}

	/** 上から下へ線を引いて最初に当たる高さ（当たらなければ -1e6） */
	float GroundZ(UWorld* World, const FVector2D& XY)
	{
		FHitResult Hit;
		const bool bHit = World->LineTraceSingleByChannel(Hit, FVector(XY.X, XY.Y, 2000.f), FVector(XY.X, XY.Y, -500.f), ECC_Visibility);
		return bHit ? Hit.ImpactPoint.Z : -1.e6f;
	}
}

BEGIN_DEFINE_SPEC(FFloorLevelsSpec, "LostFloor.Gameplay.Levels",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	TUniquePtr<FFloorTestWorld> TestWorld;
END_DEFINE_SPEC(FFloorLevelsSpec)

void FFloorLevelsSpec::Define()
{
	using namespace FloorLevelsTest;

	BeforeEach([this]()
	{
		TestWorld = MakeUnique<FFloorTestWorld>();
	});

	AfterEach([this]()
	{
		TestWorld.Reset();
	});

	// K-07: 足元より上の階の床・壁は見た目だけ隠れ、当たり判定は残る。上の階に上がると戻る
	It(TEXT("UpperLevelIsHiddenVisuallyOnly"), [this]()
	{
		AFloorModule* Lower = FloorTestBuild::SpawnModule(TestWorld->Get(), Zone, TEXT("TLVL_LOW"), FIntVector(0, 0, 0), false);
		AFloorModule* Upper = FloorTestBuild::SpawnModule(TestWorld->Get(), Zone, TEXT("TLVL_UP"), FIntVector(0, 0, 1), false);
		Lower->RebuildBlockout();
		Upper->RebuildBlockout();
		const int32 UpperPieces = Upper->GetFloorPieceCount();
		TestTrue(TEXT("upper has floor"), UpperPieces > 0);

		TestEqual(TEXT("lower not hidden"), Lower->UpdateUpperLevelCut(0.f, 225.f), 0);
		Upper->UpdateUpperLevelCut(0.f, 225.f);
		TestEqual(TEXT("upper floor hidden"), Upper->GetHiddenFloorCount(), UpperPieces);
		TestEqual(TEXT("upper walls hidden"), Upper->GetHiddenWallCount(), Upper->GetWallCount());
		TestFalse(TEXT("instance invisible"), Upper->IsFloorPieceVisible(0));
		TestEqual(TEXT("collision kept (upper floor still stops a trace)"), GroundZ(TestWorld->Get(), FVector2D(0.f, 0.f)), 450.f, 1.f);

		Upper->UpdateUpperLevelCut(450.f, 225.f);
		TestEqual(TEXT("shown on its own level"), Upper->GetHiddenFloorCount(), 0);
		TestTrue(TEXT("instance visible"), Upper->IsFloorPieceVisible(0));

		Upper->UpdateUpperLevelCut(0.f, 225.f);
		Upper->ClearUpperLevelCut();
		TestEqual(TEXT("cleared"), Upper->GetHiddenFloorCount() + Upper->GetHiddenWallCount(), 0);
	});

	// K-07: 上の階に取り付けた設備も隠し、自分で隠したものだけを戻す
	It(TEXT("UpperLevelAttachmentsAreHidden"), [this]()
	{
		AFloorModule* Upper = FloorTestBuild::SpawnModule(TestWorld->Get(), Zone, TEXT("TLVL_UP"), FIntVector(0, 0, 1), false);
		AActor* Device = TestWorld->Get()->SpawnActor<AActor>(AActor::StaticClass(), FTransform(FVector(0.f, 0.f, 500.f)));
		Device->SetRootComponent(NewObject<USceneComponent>(Device, TEXT("Root")));
		Device->GetRootComponent()->RegisterComponent();
		Device->SetActorLocation(FVector(0.f, 0.f, 500.f));
		Device->AttachToActor(Upper, FAttachmentTransformRules::KeepWorldTransform);
		AActor* AlreadyHidden = TestWorld->Get()->SpawnActor<AActor>();
		AlreadyHidden->SetRootComponent(NewObject<USceneComponent>(AlreadyHidden, TEXT("Root")));
		AlreadyHidden->GetRootComponent()->RegisterComponent();
		AlreadyHidden->SetActorLocation(FVector(0.f, 0.f, 500.f));
		AlreadyHidden->AttachToActor(Upper, FAttachmentTransformRules::KeepWorldTransform);
		AlreadyHidden->SetActorHiddenInGame(true);

		Upper->UpdateUpperLevelCut(0.f, 225.f);
		TestTrue(TEXT("device hidden"), Device->IsHidden());
		Upper->UpdateUpperLevelCut(450.f, 225.f);
		TestFalse(TEXT("device shown again"), Device->IsHidden());
		TestTrue(TEXT("other hidden actor untouched"), AlreadyHidden->IsHidden());
	});

	// K-10: 階段の範囲だけ上の階の床に穴が空き、段が並ぶ
	It(TEXT("StairsCutHoleInUpperFloor"), [this]()
	{
		SpawnStairModule(TestWorld->Get());
		UWorld* World = TestWorld->Get();
		TestEqual(TEXT("upper floor beside the stairs"), GroundZ(World, FVector2D(0.f, -100.f)), 450.f, 1.f);
		TestEqual(TEXT("upper floor in the east cell"), GroundZ(World, FVector2D(400.f, -100.f)), 450.f, 1.f);
		// 階段の上（穴）: 段の高さ。下ほど低い
		const float Low = GroundZ(World, FVector2D(-30.f, 85.f));
		const float Mid = GroundZ(World, FVector2D(200.f, 85.f));
		const float High = GroundZ(World, FVector2D(560.f, 85.f));
		TestEqual(TEXT("first step"), Low, 30.f, 1.f);
		TestTrue(TEXT("rising"), Low < Mid && Mid < High);
		TestEqual(TEXT("top step reaches the upper floor"), High, 450.f, 1.f);
	});

	// K-10: キャラクターが歩いて上の階へ上がれる（段差は移動の上限以内）
	It(TEXT("CharacterWalksUpTheStairs"), [this]()
	{
		UWorld* World = TestWorld->Get();
		SpawnStairModule(World);
		ACharacter* Character = World->SpawnActor<ACharacter>(FVector(-120.f, -100.f, 120.f), FRotator::ZeroRotator);
		const float HalfHeight = Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		Character->SetActorLocation(FVector(-120.f, -100.f, HalfHeight + 2.f));
		AAIController* Controller = World->SpawnActor<AAIController>();
		Controller->Possess(Character);
		TestTrue(TEXT("step fits (30 <= max step)"), Character->GetCharacterMovement()->MaxStepHeight >= 30.f);

		const TArray<FVector2D> Waypoints = { FVector2D(-115.f, 85.f), FVector2D(545.f, 85.f), FVector2D(545.f, -110.f) };
		int32 Next = 0;
		const bool bArrived = TestWorld->TickUntil([&]()
		{
			const FVector Location = Character->GetActorLocation();
			if (FVector2D::Distance(FVector2D(Location), Waypoints[Next]) < 25.f)
			{
				if (++Next >= Waypoints.Num())
				{
					return true;
				}
			}
			const FVector2D Dir = (Waypoints[Next] - FVector2D(Location)).GetSafeNormal();
			Character->AddMovementInput(FVector(Dir.X, Dir.Y, 0.f));
			return false;
		}, 20.f);
		TestTrue(TEXT("reached the end of the route"), bArrived);
		const float FootZ = Character->GetActorLocation().Z - HalfHeight;
		TestEqual(TEXT("standing on the upper floor"), FootZ, 450.f, 5.f);
	});

	// K-07: カメラ遮蔽コンポーネントが全モジュールに上の階の非表示を配る
	It(TEXT("CutawayComponentUpdatesAllModules"), [this]()
	{
		AFloorModule* Upper = FloorTestBuild::SpawnModule(TestWorld->Get(), Zone, TEXT("TLVL_UP"), FIntVector(1, 0, 1), false);
		Upper->RebuildBlockout();
		AActor* Owner = TestWorld->Get()->SpawnActor<AActor>();
		UFloorCameraCutawayComponent* Cutaway = NewObject<UFloorCameraCutawayComponent>(Owner);
		Cutaway->RegisterComponent();
		TestTrue(TEXT("hidden from below"), Cutaway->UpdateUpperLevels(0.f) > 0);
		TestEqual(TEXT("shown from the same level"), Cutaway->UpdateUpperLevels(450.f), 0);
	});
}
