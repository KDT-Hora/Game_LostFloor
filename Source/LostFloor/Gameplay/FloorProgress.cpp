// LOST FLOOR - エリアの進行（P3-08）
// 参照仕様: LF-PUZ-011 / 012、LF-CNT-012 / 013、LF-FLW-002、LF-SAV-001、08 §2〜8

#include "Gameplay/FloorProgress.h"
#include "Gameplay/FloorInteractionComponent.h"
#include "Gameplay/FloorExplorationSubsystem.h"
#include "Save/FloorSaveSubsystem.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorStructureEvent.h"
#include "Structure/FloorLayoutData.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

namespace
{
	AFloorStructureManager* FindZoneManager(const UWorld* World, FName ZoneId)
	{
		for (TActorIterator<AFloorStructureManager> It(World); It; ++It)
		{
			if (It->ZoneId == ZoneId)
			{
				return *It;
			}
		}
		return nullptr;
	}

	void ShowToPlayers(const UWorld* World, const FText& Text)
	{
		if (Text.IsEmpty())
		{
			return;
		}
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (UFloorInteractionComponent* Interaction = It->IsValid() ? (*It)->FindComponentByClass<UFloorInteractionComponent>() : nullptr)
			{
				Interaction->ShowMessage(Text);
			}
		}
	}

	bool HasFlag(const UWorld* World, FName Flag)
	{
		const UFloorSaveSubsystem* Save = World ? World->GetSubsystem<UFloorSaveSubsystem>() : nullptr;
		return Save && Save->HasFlag(Flag);
	}
}

// ---------------------------------------------------------------- エリア設定

AFloorAreaSettings::AFloorAreaSettings()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void AFloorAreaSettings::BeginPlay()
{
	Super::BeginPlay();
	if (UFloorSaveSubsystem* Save = GetWorld()->GetSubsystem<UFloorSaveSubsystem>())
	{
		Save->CurrentAreaId = AreaId; // セーブ・ロード表示のエリア名（LF-FLW-003 / 011）
	}
}

FText AFloorAreaSettings::GetCurrentObjective() const
{
	for (int32 Index = Objectives.Num() - 1; Index >= 0; --Index)
	{
		const FFloorObjectiveStep& Step = Objectives[Index];
		const bool bActive = Step.Flag.IsNone() || HasFlag(GetWorld(), Step.Flag);
		const bool bExpired = !Step.UntilFlag.IsNone() && HasFlag(GetWorld(), Step.UntilFlag);
		if (bActive && !bExpired)
		{
			return Step.Text;
		}
	}
	return FText::GetEmpty();
}

AFloorAreaSettings* AFloorAreaSettings::Find(const UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}
	TActorIterator<AFloorAreaSettings> It(World);
	return It ? *It : nullptr;
}

// ---------------------------------------------------------------- 進行トリガー

AFloorProgressTrigger::AFloorProgressTrigger()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void AFloorProgressTrigger::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (SetFlag.IsNone() || HasFlag(GetWorld(), SetFlag) || (!RequiredFlag.IsNone() && !HasFlag(GetWorld(), RequiredFlag)))
	{
		return;
	}
	if (!CachedManager.IsValid())
	{
		CachedManager = FindZoneManager(GetWorld(), ZoneId);
	}
	if (!CachedManager.IsValid() || CachedManager->GetPlayerModule() != ModuleId)
	{
		return;
	}
	if (UFloorSaveSubsystem* Save = GetWorld()->GetSubsystem<UFloorSaveSubsystem>())
	{
		Save->SetFlag(SetFlag);
		UE_LOG(LogFloorStructure, Log, TEXT("[Progress] Flag=%s (entered %s)"), *SetFlag.ToString(), *ModuleId.ToString());
		ShowToPlayers(GetWorld(), Message);
	}
}

// ---------------------------------------------------------------- 記録

FText AFloorRecordPickup::Interact(APlayerController* Controller)
{
	if (UFloorSaveSubsystem* Save = GetWorld()->GetSubsystem<UFloorSaveSubsystem>())
	{
		Save->AddRecord(RecordId); // 収集記録（自動保存, LF-SAV-001）
	}
	K2_OnInteracted(Controller);
	return RecordText;
}

bool AFloorRecordPickup::CanInteract(const APawn* Pawn) const
{
	return Pawn != nullptr;
}

// ---------------------------------------------------------------- ヒント

AFloorHint::AFloorHint()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.25f;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

AFloorStructureManager* AFloorHint::GetManager() const
{
	if (!CachedManager.IsValid())
	{
		CachedManager = FindZoneManager(GetWorld(), ZoneId);
	}
	return CachedManager.Get();
}

void AFloorHint::BeginPlay()
{
	Super::BeginPlay();
	if (AFloorStructureManager* Manager = GetManager())
	{
		Manager->OnLayoutApplied.AddDynamic(this, &AFloorHint::HandleLayoutApplied);
	}
}

void AFloorHint::HandleLayoutApplied(const UFloorLayoutData* Layout)
{
	if (Layout && (LayoutIds.Num() == 0 || LayoutIds.Contains(Layout->LayoutId)))
	{
		++AppliedCount;
	}
}

bool AFloorHint::IsConditionMet() const
{
	const AFloorStructureManager* Manager = GetManager();
	if (bAlsoOnLayoutCount && AppliedCount >= Count)
	{
		return true;
	}
	switch (Condition)
	{
	case EFloorHintCondition::TimeInZone:
		return Elapsed >= Seconds;
	case EFloorHintCondition::EnterModule:
		return Manager && ModuleIds.Contains(Manager->GetPlayerModule());
	case EFloorHintCondition::LayoutApplied:
		return AppliedCount >= Count;
	case EFloorHintCondition::EventDeferred:
	case EFloorHintCondition::AfterHint:
	case EFloorHintCondition::AfterFlag:
		return Elapsed >= Seconds;
	default:
		return false;
	}
}

void AFloorHint::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bShown || (!SolvedFlag.IsNone() && HasFlag(GetWorld(), SolvedFlag)))
	{
		return;
	}
	const AFloorStructureManager* Manager = GetManager();
	const bool bInZone = Manager && !Manager->GetPlayerModule().IsNone();

	// 経過時間の数え方は条件ごと
	switch (Condition)
	{
	case EFloorHintCondition::TimeInZone:
	{
		bool bCount = bInZone;
		if (bCount && bRequireUnscanned)
		{
			const UFloorExplorationSubsystem* Exploration = GetWorld()->GetSubsystem<UFloorExplorationSubsystem>();
			for (const TPair<FName, TObjectPtr<AFloorModule>>& Pair : Manager->GetModules())
			{
				if (Exploration && Exploration->GetDiscovery(Pair.Key).bScanned)
				{
					bCount = false;
					break;
				}
			}
		}
		Elapsed += bCount ? DeltaSeconds : 0.f;
		break;
	}
	case EFloorHintCondition::EventDeferred:
	{
		const bool bDeferred = Event && (Event->GetState() == EFloorEventState::Deferred || Event->GetState() == EFloorEventState::Pending);
		Elapsed = bDeferred ? Elapsed + DeltaSeconds : 0.f;
		break;
	}
	case EFloorHintCondition::AfterHint:
		Elapsed = AfterHint && AfterHint->WasShown() ? Elapsed + DeltaSeconds : 0.f;
		break;
	case EFloorHintCondition::AfterFlag:
		Elapsed = !Flag.IsNone() && HasFlag(GetWorld(), Flag) ? Elapsed + DeltaSeconds : 0.f;
		break;
	default:
		break;
	}
	if (IsConditionMet())
	{
		Show();
	}
}

void AFloorHint::Show()
{
	bShown = true;
	ShownAt = GetWorld()->GetTimeSeconds();
	UE_LOG(LogFloorStructure, Log, TEXT("[Hint] %s"), *GetName());
	ShowToPlayers(GetWorld(), FText::Format(FText::FromStringTable(TEXT("ST_UI"), TEXT("UI_HintFormat")), Text));
}
