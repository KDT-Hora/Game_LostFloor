// LOST FLOOR - 端末の現在 / 変更後比較マップと実行不可理由のテスト（P2-06）
// 仕様: LF-UI-006（比較とプレビュー一致）、LF-UI-007（固定表示）、LF-UI-008 / LF-TST-016（実行不可理由）、05 Q-25

#include "Misc/AutomationTest.h"
#include "Fixtures/FloorTestZone.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorLayoutData.h"
#include "Gameplay/FloorInteractionComponent.h"
#include "Gameplay/FloorTerminals.h"
#include "Gameplay/FloorText.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"

namespace
{
	bool HasKey(const FString& Key)
	{
		FStringTableConstPtr Table = FStringTableRegistry::Get().FindStringTable(FloorText::TableId);
		FString Source;
		return Table.IsValid() && Table->GetSourceString(FTextKey(Key), Source) && !Source.IsEmpty();
	}

	template <typename TEnum>
	TArray<FString> MissingEnumKeys(const TCHAR* Prefix)
	{
		TArray<FString> Missing;
		const UEnum* Enum = StaticEnum<TEnum>();
		for (int32 I = 0; I < Enum->NumEnums() - 1; ++I) // 最後は _MAX
		{
			const FString Key = FString(Prefix) + Enum->GetNameStringByIndex(I);
			if (!HasKey(Key))
			{
				Missing.Add(Key);
			}
		}
		return Missing;
	}
}

BEGIN_DEFINE_SPEC(FFloorTerminalPreviewSpec, "LostFloor.Gameplay.TerminalPreview",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	TUniquePtr<FFloorTestWorld> TestWorld;
	FFloorA01P01Zone Zone;
	APlayerController* PC = nullptr;
	UFloorInteractionComponent* Interaction = nullptr;
	AFloorStructureTerminal* Terminal = nullptr;

	/** 指定 Layout の項目を選ぶ。reset は初期化項目 */
	bool Select(const UFloorLayoutData* Layout, bool bReset = false)
	{
		for (int32 I = 0; I < Terminal->GetEntryCount(); ++I)
		{
			const bool bMatch = bReset ? Terminal->IsResetEntry(I) : Terminal->GetEntryLayout(I) == Layout;
			if (bMatch)
			{
				Interaction->MoveSelection(I - Interaction->GetSelectedIndex());
				return Interaction->GetSelectedIndex() == I;
			}
		}
		return false;
	}

	bool MenuMentions(const TCHAR* Key)
	{
		return Interaction->GetMenuText().ToString().Contains(FloorText::Get(Key).ToString());
	}
END_DEFINE_SPEC(FFloorTerminalPreviewSpec)

void FFloorTerminalPreviewSpec::Define()
{
	// LF-TST-016 / LF-REL-004: 拒否理由・接続状態・分類の全てに文言がある
	It(TEXT("EveryReasonHasText"), [this]()
	{
		TestEqual(TEXT("reject reasons"), MissingEnumKeys<EFloorRejectReason>(TEXT("REASON_")), TArray<FString>());
		TestEqual(TEXT("link states"), MissingEnumKeys<EFloorLinkState>(TEXT("LINK_")), TArray<FString>());
		TestEqual(TEXT("preview results"), MissingEnumKeys<EFloorPreviewResult>(TEXT("PREVIEW_")), TArray<FString>());
	});

	Describe(TEXT("Menu"), [this]()
	{
		BeforeEach([this]()
		{
			TestWorld = MakeUnique<FFloorTestWorld>();
			Zone = FFloorA01P01Zone::Spawn(TestWorld->Get());
			UWorld* World = TestWorld->Get();
			PC = World->SpawnActor<APlayerController>();
			ACharacter* Character = World->SpawnActor<ACharacter>(FVector(-100.f, 0.f, 100.f), FRotator::ZeroRotator);
			PC->Possess(Character);
			Interaction = NewObject<UFloorInteractionComponent>(PC);
			Interaction->bShowDefaultHud = false;
			Interaction->RegisterComponent();
			Terminal = World->SpawnActor<AFloorStructureTerminal>(FVector(-100.f, 150.f, 0.f), FRotator::ZeroRotator);
			Terminal->ZoneId = FFloorA01P01Zone::ZoneId;
			Terminal->AttachToActor(Zone.A, FAttachmentTransformRules::KeepWorldTransform);
			PC->SetControlRotation(FRotator(0.f, 90.f, 0.f));
			Interaction->UpdateFocus();
			Interaction->Interact();
		});

		AfterEach([this]()
		{
			TestWorld.Reset();
		});

		// LF-UI-006: 現在と変更後を並べ、移動対象と接続の変化を示す
		It(TEXT("ShowsCurrentAndAfter"), [this]()
		{
			TestTrue(TEXT("menu open"), Interaction->IsMenuOpen());
			TestTrue(TEXT("P1 selected"), Select(Zone.P1));
			TestTrue(TEXT("has after"), Interaction->HasAfterPreview());
			const FFloorMapViewScene& Current = Interaction->GetPreviewCurrent();
			const FFloorMapViewScene& After = Interaction->GetPreviewAfter();
			TestEqual(TEXT("whole zone shown (Q-25)"), Current.Modules.Num(), 4);
			const FFloorMapViewModule* CNow = Current.FindModule(FFloorA01P01Zone::IdC);
			const FFloorMapViewModule* CAfter = After.FindModule(FFloorA01P01Zone::IdC);
			if (TestNotNull(TEXT("C now"), CNow) && TestNotNull(TEXT("C after"), CAfter))
			{
				TestFalse(TEXT("current does not move"), CNow->bMoves);
				TestTrue(TEXT("after moves"), CAfter->bMoves);
				TestEqual(TEXT("C after slot"), CAfter->Cells[0], FIntVector(2, 0, 0));
			}
			TestEqual(TEXT("links now"), Current.Links.Num(), 1);
			TestEqual(TEXT("links after"), After.Links.Num(), 3);
			TestTrue(TEXT("camera fits"), Interaction->GetPreviewCamera().Zoom > 0.f);
			TestTrue(TEXT("player marker"), Current.PlayerLocation.IsSet());
		});

		It(TEXT("ResetEntryHasNoAfterMap"), [this]()
		{
			TestTrue(TEXT("reset selected"), Select(nullptr, true));
			TestFalse(TEXT("no after"), Interaction->HasAfterPreview());
			TestEqual(TEXT("caption"), Interaction->GetPreviewAfterCaption().ToString(), FloorText::Get(TEXT("MAP_AfterReset")).ToString());
		});

		// LF-UI-008 / LF-TST-016: 理由を特定できる文言を出す
		It(TEXT("ShowsPlayerOccupiedReason"), [this]()
		{
			TestTrue(TEXT("P1 selected"), Select(Zone.P1));
			Zone.Manager->PlayerFootLocationOverride = FVector(800.f, 400.f, 0.f); // C の中
			TestWorld->Tick(0.05f);
			TestTrue(TEXT("menu still open"), Interaction->IsMenuOpen());
			TestTrue(TEXT("player occupied reason"), MenuMentions(TEXT("REASON_PlayerOccupied")));
			TestEqual(TEXT("caption"), Interaction->GetPreviewAfterCaption().ToString(), FloorText::Get(TEXT("MAP_AfterRejected")).ToString());
		});

		It(TEXT("ShowsAnchorConflictAndLock"), [this]()
		{
			Zone.C->bHasAnchorPoint = true;
			TestTrue(TEXT("anchored"), Zone.Manager->AnchorModule(FFloorA01P01Zone::IdC));
			TestTrue(TEXT("P1 selected"), Select(Zone.P1));
			TestWorld->Tick(0.05f);
			const FFloorMapViewModule* C = Interaction->GetPreviewAfter().FindModule(FFloorA01P01Zone::IdC);
			TestTrue(TEXT("anchor shown (LF-UI-007)"), C && C->bAnchored);
			TestTrue(TEXT("anchored module stays"), C && !C->bMoves);
			// 固定で C が動かず、P1 の目的（B-C 接続）が成り立たない: 理由か分類が文言で出る
			TestFalse(TEXT("menu text"), Interaction->GetMenuText().IsEmpty());
		});

		It(TEXT("ShowsBoundaryReason"), [this]()
		{
			TestTrue(TEXT("P1 selected"), Select(Zone.P1));
			Zone.Manager->PlayerFootLocationOverride = FVector(560.f, 0.f, 0.f); // B.E の境界
			TestWorld->Tick(0.05f);
			TestTrue(TEXT("boundary reason"), MenuMentions(TEXT("REASON_BoundaryOccupied")));
		});
	});
}
