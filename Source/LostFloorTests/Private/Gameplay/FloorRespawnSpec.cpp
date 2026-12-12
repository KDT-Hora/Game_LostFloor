// LOST FLOOR - 落下時のチェックポイント復帰のテスト（P2-07）
// 仕様: GR-09 / LF-PLY-009 / LF-PLY-011（HP なし・落下で復帰・復帰直後の安全時間）、GR-14（スナップショット復元・永続記録は残す）、
//       LF-HZD-010, LF-TST-029（落下部分）

#include "Misc/AutomationTest.h"
#include "Fixtures/FloorTestZone.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorLayoutData.h"
#include "Power/FloorPowerNodeComponent.h"
#include "Gameplay/FloorCheckpoint.h"
#include "Gameplay/FloorRespawnComponent.h"
#include "Gameplay/FloorExplorationSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"

BEGIN_DEFINE_SPEC(FFloorRespawnSpec, "LostFloor.Gameplay.Respawn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	TUniquePtr<FFloorTestWorld> TestWorld;
	FFloorA01P01Zone Zone;
	APlayerController* PC = nullptr;
	ACharacter* Character = nullptr;
	UFloorRespawnComponent* Respawn = nullptr;
	float HalfHeight = 0.f;

	void ApplyAndWait(UFloorLayoutData* Layout)
	{
		Zone.Manager->RequestApplyLayout(Layout);
		TestWorld->TickUntil([this]() { return !Zone.Manager->IsStructureChanging(); }, 10.f);
		TestWorld->Tick(1.f);
	}

	/** 足元をその位置に置く */
	void PutFoot(const FVector& Foot)
	{
		Character->SetActorLocation(Foot + FVector(0.f, 0.f, HalfHeight));
	}

	/** 落下中として足元を置く（テストワールドでは移動シミュレーションが走らないので状態を明示する） */
	void DropFoot(const FVector& Foot)
	{
		Character->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
		PutFoot(Foot);
	}

	FIntVector SlotOfC()
	{
		FIntVector Slot;
		int32 Yaw = 0;
		Zone.Manager->GetCurrentPlacement(Zone.C, Slot, Yaw);
		return Slot;
	}
END_DEFINE_SPEC(FFloorRespawnSpec)

void FFloorRespawnSpec::Define()
{
	BeforeEach([this]()
	{
		TestWorld = MakeUnique<FFloorTestWorld>();
		Zone = FFloorA01P01Zone::Spawn(TestWorld->Get());
		PC = TestWorld->Get()->SpawnActor<APlayerController>();
		Character = TestWorld->Get()->SpawnActor<ACharacter>(FVector(-100.f, 0.f, 100.f), FRotator::ZeroRotator);
		HalfHeight = Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		PutFoot(FVector(-100.f, 0.f, 0.f));
		PC->Possess(Character);
		Respawn = NewObject<UFloorRespawnComponent>(PC);
		Respawn->RegisterComponent();
	});

	AfterEach([this]()
	{
		TestWorld.Reset();
	});

	It(TEXT("StartCheckpointOnFirstTick"), [this]()
	{
		TestFalse(TEXT("none before tick"), Respawn->HasCheckpoint());
		TestWorld->Tick(0.05f);
		TestTrue(TEXT("captured"), Respawn->HasCheckpoint());
		TestEqual(TEXT("id"), Respawn->GetCheckpointId(), FName(TEXT("Start")));
		TestTrue(TEXT("at start foot"), Respawn->GetRespawnTransform().GetLocation().Equals(FVector(-100.f, 0.f, 0.f), 5.f));
	});

	// LF-HZD-010 / GR-14: 落下で戻り、構造はスナップショットへ。探索記録（永続）は残る
	It(TEXT("FallReturnsAndRestoresStructure"), [this]()
	{
		TestWorld->Tick(0.05f);
		ApplyAndWait(Zone.P1);
		Zone.Manager->SetPowerNodeOn(TEXT("PS_C"), true);
		TestWorld->Get()->GetSubsystem<UFloorExplorationSubsystem>()->MarkScanned(FFloorA01P01Zone::IdC);
		TestEqual(TEXT("C moved"), SlotOfC(), FIntVector(2, 0, 0));

		DropFoot(FVector(400.f, 0.f, -1000.f));
		TestWorld->Tick(0.05f);
		TestTrue(TEXT("back at start"), Character->GetActorLocation().Equals(Respawn->GetRespawnTransform().GetLocation() + FVector(0.f, 0.f, HalfHeight + 2.f), 1.f));
		TestEqual(TEXT("C restored"), SlotOfC(), FIntVector(2, 1, 0));
		TestFalse(TEXT("power restored"), Zone.Manager->FindPowerNode(TEXT("PS_C"))->IsOn());
		TestTrue(TEXT("exploration kept"), TestWorld->Get()->GetSubsystem<UFloorExplorationSubsystem>()->GetDiscovery(FFloorA01P01Zone::IdC).bScanned);
		TestTrue(TEXT("safe time"), Respawn->IsInSafeTime());
	});

	It(TEXT("SmallDropIsNotAFall"), [this]()
	{
		TestWorld->Tick(0.05f);
		DropFoot(FVector(-100.f, 0.f, -500.f));
		TestWorld->Tick(0.05f);
		TestFalse(TEXT("no return"), Respawn->IsInSafeTime());
		TestTrue(TEXT("stays"), FMath::IsNearlyEqual(Character->GetActorLocation().Z, -500.f + HalfHeight, 1.f));
	});

	// LF-PLY-011: 復帰直後は再判定しない
	It(TEXT("SafeTimeBlocksRepeatedFailure"), [this]()
	{
		TestWorld->Tick(0.05f);
		TestTrue(TEXT("first failure"), Respawn->ReportFailure(EFloorFailureKind::Fall));
		TestFalse(TEXT("ignored in safe time"), Respawn->ReportFailure(EFloorFailureKind::Capture));
		DropFoot(FVector(-100.f, 0.f, -2000.f));
		TestWorld->Tick(1.0f);
		TestTrue(TEXT("fall ignored during safe time"), FMath::IsNearlyEqual(Character->GetActorLocation().Z, -2000.f + HalfHeight, 1.f));
		TestWorld->Tick(0.6f); // 1.6 秒経過 → 安全時間が終わった次の Tick で判定
		TestWorld->Tick(0.05f);
		TestTrue(TEXT("returned after safe time"), Character->GetActorLocation().Z > 0.f);
	});

	// GR-14: 別のチェックポイントに入るとその時点の状態を記録する
	It(TEXT("CheckpointRecordsCurrentState"), [this]()
	{
		TestWorld->Tick(0.05f);
		AFloorCheckpoint* Checkpoint = TestWorld->Get()->SpawnActor<AFloorCheckpoint>(FVector(400.f, 0.f, 0.f), FRotator(0.f, 90.f, 0.f));
		Checkpoint->CheckpointId = TEXT("CP_B");
		ApplyAndWait(Zone.P1);
		PutFoot(FVector(420.f, 30.f, 0.f));
		TestWorld->Tick(0.05f);
		TestEqual(TEXT("activated"), Respawn->GetCheckpointId(), FName(TEXT("CP_B")));

		ApplyAndWait(Zone.P2);
		TestEqual(TEXT("C at P2"), SlotOfC(), FIntVector(2, 2, 0));
		TestTrue(TEXT("failure"), Respawn->ReportFailure(EFloorFailureKind::Fall));
		TestEqual(TEXT("C back to P1 (checkpoint state)"), SlotOfC(), FIntVector(2, 0, 0));
		TestTrue(TEXT("at checkpoint"), Character->GetActorLocation().Equals(FVector(400.f, 0.f, HalfHeight + 2.f), 1.f));
		TestTrue(TEXT("facing"), FMath::IsNearlyEqual(PC->GetControlRotation().Yaw, 90.f, 0.5f));
	});

	It(TEXT("NotRecordedDuringStructureChange"), [this]()
	{
		TestWorld->Tick(0.05f);
		AFloorCheckpoint* Checkpoint = TestWorld->Get()->SpawnActor<AFloorCheckpoint>(FVector(-100.f, 0.f, 0.f), FRotator::ZeroRotator);
		Checkpoint->CheckpointId = TEXT("CP_A");
		Zone.Manager->RequestApplyLayout(Zone.P1);
		TestFalse(TEXT("refused while changing"), Respawn->ActivateCheckpoint(Checkpoint));
		TestEqual(TEXT("still start"), Respawn->GetCheckpointId(), FName(TEXT("Start")));
		TestWorld->TickUntil([this]() { return !Zone.Manager->IsStructureChanging(); }, 10.f);
		TestWorld->Tick(0.05f);
		TestEqual(TEXT("recorded after change"), Respawn->GetCheckpointId(), FName(TEXT("CP_A")));
	});
}
