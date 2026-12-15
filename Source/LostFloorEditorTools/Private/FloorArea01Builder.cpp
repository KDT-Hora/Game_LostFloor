// LOST FLOOR - AREA01 MAINTENANCE のブロックアウト（P3-08）
// 参照: 08 AREA01 詳細設計 §1〜8（スロット・接続口・電力・Layout・自動イベント・チェックポイント・記録・ヒント・目的文）、
//       LF-PLN-005, LF-CNT-005, LF-AREA-004, LF-SAV-006, LF-ART-010、05 Q-30（区画間ゲート）/ Q-31

#include "FloorArea01Builder.h"
#include "Structure/FloorStructureManager.h"
#include "Structure/FloorStructureEvent.h"
#include "Structure/FloorModule.h"
#include "Structure/FloorConnectorComponent.h"
#include "Structure/FloorLayoutData.h"
#include "Power/FloorPowerNodeComponent.h"
#include "Facility/FloorDoor.h"
#include "Gameplay/FloorTerminals.h"
#include "Gameplay/FloorCheckpoint.h"
#include "Gameplay/FloorProgress.h"
#include "Gameplay/FloorText.h"
#include "Components/PointLightComponent.h"
#include "Engine/PointLight.h"
#include "Engine/World.h"
#include "GameFramework/PlayerStart.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace FloorArea01
{
	const FName ZoneEntry(TEXT("A01_ENTRY"));
	const FName ZoneP01(TEXT("A01_P01"));
	const FName ZoneP02(TEXT("A01_P02"));
	const FName ZoneP03(TEXT("A01_P03"));
	const FName ZoneP04(TEXT("A01_P04"));
	const FName ZoneGate(TEXT("MS_GATE"));

	TArray<FName> GetZones()
	{
		return { ZoneEntry, ZoneP01, ZoneP02, ZoneP03, ZoneP04, ZoneGate };
	}

	FVector SlotToWorld(const FIntVector& Slot)
	{
		return FVector(Slot.X * 400.f, Slot.Y * 400.f, Slot.Z * 450.f);
	}
}

namespace
{
	using namespace FloorArea01;

	const FVector East(200.f, 0.f, 0.f);
	const FVector West(-200.f, 0.f, 0.f);
	const FVector North(0.f, 200.f, 0.f);
	const FVector South(0.f, -200.f, 0.f);

	// LF-ART-010: 冷灰色の床・壁、移動モジュールは黄橙、保守灯は黄橙
	const FLinearColor FixedColor(0.30f, 0.33f, 0.38f);
	const FLinearColor MovableColor(0.80f, 0.52f, 0.12f);
	const FLinearColor MaintenanceLight(1.0f, 0.68f, 0.30f);

	FName Id(FName Zone, const TCHAR* Name)
	{
		return FName(*FString::Printf(TEXT("%s_%s"), *Zone.ToString(), Name));
	}

	class FArea01Builder
	{
	public:
		FArea01Builder(UWorld* InWorld, bool bInSave) : World(InWorld), bSave(bInSave) {}

		/** 生成は遅延し、Finish でまとめて完了させる（BeginPlay の前に ZoneId 等を入れ、Manager をモジュールの後に始めるため） */
		template <typename T>
		T* Spawn(const FVector& Location, const FRotator& Rotation = FRotator::ZeroRotator, const FString& Label = FString(), int32 Order = 1)
		{
			const FTransform Transform(Rotation, Location);
			T* Actor = World->SpawnActorDeferred<T>(T::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			Pending.Add({ Actor, Transform, Order });
#if WITH_EDITOR
			if (Actor && !Label.IsEmpty())
			{
				Actor->SetActorLabel(Label);
			}
#endif
			return Actor;
		}

		AFloorModule* Module(FName Zone, const TCHAR* Name, const FIntVector& Slot, bool bMovable, const TCHAR* PurposeKey, TArray<FIntVector> Allowed = {})
		{
			const FName ModuleId = Id(Zone, Name);
			AFloorModule* M = Spawn<AFloorModule>(SlotToWorld(Slot), FRotator::ZeroRotator, ModuleId.ToString(), 0);
			M->ModuleId = ModuleId;
			M->ZoneId = Zone;
			M->bIsMovable = bMovable;
			M->AllowedSlots = MoveTemp(Allowed);
			M->Purpose = FloorText::Get(PurposeKey); // LF-SCN-003
			M->DisplayName = FloorText::ForModule(ModuleId);
			M->BlockoutColor = bMovable ? MovableColor : FixedColor;
			// 保守灯（各部屋 1 つ, 08 §8.4）
			APointLight* Light = Spawn<APointLight>(M->GetActorLocation() + FVector(0.f, 0.f, 340.f), FRotator::ZeroRotator, ModuleId.ToString() + TEXT("_Light"));
			Light->PointLightComponent->SetMobility(EComponentMobility::Movable);
			Light->PointLightComponent->SetLightColor(MaintenanceLight);
			Light->PointLightComponent->SetIntensity(2500.f);
			Light->PointLightComponent->SetAttenuationRadius(650.f);
			Light->AttachToActor(M, FAttachmentTransformRules::KeepWorldTransform);
			return M;
		}

		UFloorConnectorComponent* Connector(AFloorModule* M, const TCHAR* ConnectorId, const FVector& Local, bool bGate = false)
		{
			UFloorConnectorComponent* C = NewObject<UFloorConnectorComponent>(M, MakeUniqueObjectName(M, UFloorConnectorComponent::StaticClass(), FName(*(FString(TEXT("Connector_")) + ConnectorId))), RF_Transactional);
			C->CreationMethod = EComponentCreationMethod::Instance;
			C->SetupAttachment(M->GetRootComponent());
			M->AddInstanceComponent(C);
			C->ConnectorId = ConnectorId;
			C->bZoneGate = bGate; // 05 Q-30
			C->SetRelativeLocationAndRotation(Local, Local.Rotation());
			C->RegisterComponent();
			return C;
		}

		UFloorPowerNodeComponent* Power(AActor* Owner, const TCHAR* NodeId, EFloorPowerNodeType Type, bool bOn, TArray<FName> Links, FName Bound = NAME_None)
		{
			UFloorPowerNodeComponent* N = NewObject<UFloorPowerNodeComponent>(Owner, MakeUniqueObjectName(Owner, UFloorPowerNodeComponent::StaticClass(), FName(*(FString(TEXT("Power_")) + NodeId))), RF_Transactional);
			N->CreationMethod = EComponentCreationMethod::Instance;
			N->SetupAttachment(Owner->GetRootComponent());
			Owner->AddInstanceComponent(N);
			N->NodeId = NodeId;
			N->NodeType = Type;
			N->bInitiallyOn = bOn;
			N->InternalLinks = MoveTemp(Links);
			N->BoundConnectorId = Bound;
			N->RegisterComponent();
			return N;
		}

		AFloorDoor* PoweredDoor(AFloorModule* M, const TCHAR* DoorId, const TCHAR* ConnectorId, const FVector& Local, EFloorDoorFailState FailState)
		{
			AFloorDoor* Door = Spawn<AFloorDoor>(M->GetActorLocation() + Local, Local.Rotation(), DoorId);
			Door->DoorId = DoorId;
			Door->DoorType = EFloorDoorType::Powered;
			Door->ConnectorId = ConnectorId;
			Door->PowerConsumerNodeId = FName(FString(TEXT("CONS_")) + DoorId);
			Door->FailState = FailState;
			Door->AttachToActor(M, FAttachmentTransformRules::KeepWorldTransform);
			Power(Door, *Door->PowerConsumerNodeId.ToString(), EFloorPowerNodeType::Consumer, false, {});
			return Door;
		}

		template <typename T>
		T* Device(AFloorModule* M, const TCHAR* TextKey, const FVector& Local, float Yaw)
		{
			T* Term = Spawn<T>(M->GetActorLocation() + Local, FRotator(0.f, Yaw, 0.f), TextKey);
			Term->ZoneId = M->ZoneId;
			Term->DisplayName = FloorText::Get(TextKey);
			Term->AttachToActor(M, FAttachmentTransformRules::KeepWorldTransform);
			return Term;
		}

		AFloorRecordPickup* Record(AFloorModule* M, const TCHAR* RecordId, const FVector& Local)
		{
			AFloorRecordPickup* Rec = Device<AFloorRecordPickup>(M, TEXT("REC_Terminal"), Local, 0.f);
			Rec->RecordId = RecordId;
			Rec->RecordText = FloorText::Get(FString(TEXT("REC_")) + RecordId);
			return Rec;
		}

		AFloorCheckpoint* Checkpoint(AFloorModule* M, const TCHAR* CheckpointId, FName RequiredFlag = NAME_None)
		{
			AFloorCheckpoint* Cp = Spawn<AFloorCheckpoint>(M->GetActorLocation(), FRotator::ZeroRotator, CheckpointId);
			Cp->CheckpointId = CheckpointId;
			Cp->RequiredFlag = RequiredFlag;
			Cp->AttachToActor(M, FAttachmentTransformRules::KeepWorldTransform);
			return Cp;
		}

		AFloorProgressTrigger* Progress(FName Zone, FName ModuleId, const TCHAR* Flag, const TCHAR* MessageKey = nullptr, FName RequiredFlag = NAME_None)
		{
			AFloorProgressTrigger* Trigger = Spawn<AFloorProgressTrigger>(FVector::ZeroVector, FRotator::ZeroRotator, FString(TEXT("PROGRESS_")) + Flag, 4);
			Trigger->ZoneId = Zone;
			Trigger->ModuleId = ModuleId;
			Trigger->SetFlag = Flag;
			Trigger->RequiredFlag = RequiredFlag;
			if (MessageKey)
			{
				Trigger->Message = FloorText::Get(MessageKey);
			}
			return Trigger;
		}

		AFloorHint* Hint(FName Zone, const TCHAR* TextKey, EFloorHintCondition Condition, float Seconds, FName SolvedFlag)
		{
			AFloorHint* H = Spawn<AFloorHint>(FVector::ZeroVector, FRotator::ZeroRotator, TextKey, 4);
			H->ZoneId = Zone;
			H->Text = FloorText::Get(TextKey);
			H->Condition = Condition;
			H->Seconds = Seconds;
			H->SolvedFlag = SolvedFlag;
			return H;
		}

		UFloorLayoutData* Layout(const TCHAR* LayoutId, FName Zone, const TCHAR* TextKey, TArray<TPair<FName, FIntVector>> Targets,
			TArray<FName> Required = {}, TArray<FName> Blocked = {}, TArray<TPair<FName, const TCHAR*>> Isolated = {})
		{
			const FString AssetName = FString::Printf(TEXT("DA_Layout_%s"), LayoutId);
			UPackage* Package = GetTransientPackage();
			if (bSave)
			{
				const FString PackageName = FString::Printf(TEXT("/Game/Data/Layouts/AREA01/%s"), *AssetName);
				IFileManager::Get().Delete(*FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension()), false, true, true);
				Package = CreatePackage(*PackageName);
			}
			UFloorLayoutData* L = NewObject<UFloorLayoutData>(Package, bSave ? FName(*AssetName) : NAME_None, bSave ? RF_Public | RF_Standalone : RF_NoFlags);
			L->LayoutId = LayoutId;
			L->ZoneId = Zone;
			L->DisplayName = FloorText::Get(TextKey);
			for (const TPair<FName, FIntVector>& Target : Targets)
			{
				FFloorModulePlacement& P = L->Placements.AddDefaulted_GetRef();
				P.ModuleId = Target.Key;
				P.TargetSlot = Target.Value;
			}
			L->RequiredDestinations = MoveTemp(Required);
			L->ExpectedBlockedDestinations = MoveTemp(Blocked);
			for (const TPair<FName, const TCHAR*>& Iso : Isolated)
			{
				L->AllowedIsolatedModules.Add(Iso.Key, Iso.Value);
			}
			if (bSave)
			{
				Package->MarkPackageDirty();
				FAssetRegistryModule::AssetCreated(L);
				FSavePackageArgs Args;
				Args.TopLevelFlags = RF_Public | RF_Standalone;
				Args.SaveFlags = SAVE_NoError;
				UPackage::SavePackage(Package, L, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
			}
			return L;
		}

		/** 区画の Manager（モジュール・扉の後に置く）。入口は緊急復帰の戻り先（08 §8.1） */
		AFloorStructureManager* Manager(FName Zone, TArray<UFloorLayoutData*> Layouts, FName Entrance, const FVector& EntranceOffset = FVector::ZeroVector, float EntranceYaw = 0.f)
		{
			AFloorStructureManager* Mgr = Spawn<AFloorStructureManager>(FVector(0.f, 0.f, 600.f), FRotator::ZeroRotator, FString(TEXT("Manager_")) + Zone.ToString(), 2);
			Mgr->ZoneId = Zone;
			for (UFloorLayoutData* L : Layouts)
			{
				Mgr->AvailableLayouts.Add(L);
			}
			Mgr->EntranceModule = Entrance;
			Mgr->EntranceLocalOffset = EntranceOffset;
			Mgr->EntranceYaw = EntranceYaw;
			return Mgr;
		}

		AFloorStructureEvent* Event(FName Zone, const TCHAR* EventId, UFloorLayoutData* L, float WarningSeconds, TArray<FName> Unsafe, const TCHAR* WarningKey)
		{
			AFloorStructureEvent* E = Spawn<AFloorStructureEvent>(FVector::ZeroVector, FRotator::ZeroRotator, EventId, 3);
			E->EventId = EventId;
			E->ZoneId = Zone;
			E->Layout = L;
			E->WarningSeconds = WarningSeconds;
			E->UnsafeModules = MoveTemp(Unsafe);
			E->WarningText = FloorText::Get(WarningKey);
			return E;
		}

		/** 生成を完了させる（Order の小さい順: モジュール → 設備 → Manager → イベント → ヒント・進行） */
		void Finish()
		{
			Pending.StableSort([](const FPending& L, const FPending& R) { return L.Order < R.Order; });
			for (const FPending& P : Pending)
			{
				P.Actor->FinishSpawning(P.Transform);
			}
			Pending.Reset();
		}

		UWorld* World;
		bool bSave;

		struct FPending
		{
			AActor* Actor = nullptr;
			FTransform Transform;
			int32 Order = 1;
		};
		TArray<FPending> Pending;
	};
}

void FloorArea01::Build(UWorld* World, bool bSaveLayoutAssets)
{
	FArea01Builder B(World, bSaveLayoutAssets);
	TArray<TFunction<void()>> AfterManagers; // イベント・ヒントなど、Manager を探すもの（BeginPlay の順番, P3-08）

	// ================================================================ A01_ENTRY 導入（08 §2）
	{
		const FName Z = ZoneEntry;
		AFloorModule* Shaft = B.Module(Z, TEXT("SHAFT"), FIntVector(-3, 0, 0), false, TEXT("PURPOSE_A01_Shaft"));
		AFloorModule* Access = B.Module(Z, TEXT("ACCESS"), FIntVector(-2, 0, 0), true, TEXT("PURPOSE_A01_Access"), { FIntVector(-2, 0, 0), FIntVector(-2, -1, 0) });
		AFloorModule* Hall = B.Module(Z, TEXT("HALL"), FIntVector(-1, 0, 0), false, TEXT("PURPOSE_A01_Hall"));
		B.Connector(Shaft, TEXT("E"), East);
		B.Connector(Access, TEXT("W"), West);
		B.Connector(Access, TEXT("E"), East);
		B.Connector(Hall, TEXT("W"), West);
		B.Connector(Hall, TEXT("E"), East, true);
		B.Checkpoint(Hall, TEXT("CP_A01_ENTRY"), TEXT("A01_EntrySevered")); // 分断の完了後（08 §8.1）
		// ニューゲームの開始位置（SHAFT の中央、東向き）
		B.Spawn<APlayerStart>(Shaft->GetActorLocation() + FVector(-60.f, 0.f, 100.f), FRotator::ZeroRotator, TEXT("PlayerStart"));

		UFloorLayoutData* E0 = B.Layout(TEXT("A01_ENTRY_E0_CONNECTED"), Z, TEXT("LAYOUT_A01_ENTRY_E0"), { { Id(Z, TEXT("ACCESS")), FIntVector(-2, 0, 0) } });
		UFloorLayoutData* E1 = B.Layout(TEXT("A01_ENTRY_E1_SEVERED"), Z, TEXT("LAYOUT_A01_ENTRY_E1"), { { Id(Z, TEXT("ACCESS")), FIntVector(-2, -1, 0) } }, {}, {},
			{ { Id(Z, TEXT("SHAFT")), TEXT("分断後は戻れない（08 §2.3）") }, { Id(Z, TEXT("ACCESS")), TEXT("同上") } });
		B.Manager(Z, { E0 }, Id(Z, TEXT("HALL")));
		AfterManagers.Add([&B, Z, E1]()
		{
			AFloorStructureEvent* Sever = B.Event(Z, TEXT("EV_A01_ENTRY_SEVER"), E1, 4.f, { Id(Z, TEXT("SHAFT")) }, TEXT("EVT_A01_EntrySever"));
			Sever->TriggerType = EFloorEventTrigger::EnterModule;
			Sever->TriggerModule = Id(Z, TEXT("HALL"));
			Sever->CompletedFlag = TEXT("A01_EntrySevered");
			Sever->CompletedMessage = FloorText::Get(TEXT("MSG_A01_CommLost"));
		});
	}

	// ================================================================ A01_P01 スキャンと接続口理解（08 §3）
	{
		const FName Z = ZoneP01;
		AFloorModule* Junction = B.Module(Z, TEXT("JUNCTION"), FIntVector(0, 0, 0), false, TEXT("PURPOSE_A01_Junction"));
		AFloorModule* Duct = B.Module(Z, TEXT("DUCT"), FIntVector(0, 1, 0), false, TEXT("PURPOSE_A01_Duct"));
		AFloorModule* Catwalk = B.Module(Z, TEXT("CATWALK"), FIntVector(1, 0, 0), false, TEXT("PURPOSE_A01_Catwalk"));
		AFloorModule* Sump = B.Module(Z, TEXT("SUMP"), FIntVector(0, -1, 0), false, TEXT("PURPOSE_A01_Sump"));
		AFloorModule* Relay = B.Module(Z, TEXT("RELAY"), FIntVector(1, -1, 0), false, TEXT("PURPOSE_A01_Relay"));
		B.Connector(Junction, TEXT("W"), West, true);
		B.Connector(Junction, TEXT("N"), North);
		B.Connector(Junction, TEXT("E"), East);
		B.Connector(Junction, TEXT("S"), South);
		B.Connector(Duct, TEXT("S"), South);
		B.Connector(Duct, TEXT("N"), North);     // 相手なし（スキャンで「切断」と分かる, LF-SCN-004）
		B.Connector(Catwalk, TEXT("W"), West);
		B.Connector(Catwalk, TEXT("E"), East);   // 相手なし
		B.Connector(Sump, TEXT("N"), North);
		B.Connector(Sump, TEXT("E"), East);
		B.Connector(Relay, TEXT("W"), West);
		B.Connector(Relay, TEXT("E"), East, true);
		B.Record(Duct, TEXT("LOG_A01_01"), FVector(0.f, 120.f, 0.f));
		B.Manager(Z, {}, Id(Z, TEXT("JUNCTION")));
		AfterManagers.Add([&B, Z]()
		{
			B.Progress(Z, Id(Z, TEXT("JUNCTION")), TEXT("A01_P01_Entered"));
			B.Progress(Z, Id(Z, TEXT("RELAY")), TEXT("A01_P01_Done"));
			AFloorHint* H1 = B.Hint(Z, TEXT("HINT_A01_P01_1"), EFloorHintCondition::TimeInZone, 60.f, TEXT("A01_P01_Done"));
			H1->bRequireUnscanned = true;
			AFloorHint* H2 = B.Hint(Z, TEXT("HINT_A01_P01_2"), EFloorHintCondition::EnterModule, 0.f, TEXT("A01_P01_Done"));
			H2->ModuleIds = { Id(Z, TEXT("DUCT")), Id(Z, TEXT("CATWALK")) };
		});
	}

	// ================================================================ A01_P02 構造パターン選択（08 §4 = 03 の A01P01 を (+2,-1) ずらす）
	{
		const FName Z = ZoneP02;
		const FName A = Id(Z, TEXT("A_START")), Bm = Id(Z, TEXT("B_CORRIDOR")), C = Id(Z, TEXT("C_POWER")), D = Id(Z, TEXT("D_CONTROL"));
		AFloorModule* MA = B.Module(Z, TEXT("A_START"), FIntVector(2, -1, 0), false, TEXT("PURPOSE_Start"));
		AFloorModule* MB = B.Module(Z, TEXT("B_CORRIDOR"), FIntVector(3, -1, 0), true, TEXT("PURPOSE_Corridor"), { FIntVector(3, -1, 0) });
		AFloorModule* MC = B.Module(Z, TEXT("C_POWER"), FIntVector(4, 0, 0), true, TEXT("PURPOSE_Power"), { FIntVector(4, -1, 0), FIntVector(4, 0, 0), FIntVector(4, 1, 0) });
		AFloorModule* MD = B.Module(Z, TEXT("D_CONTROL"), FIntVector(5, -1, 0), false, TEXT("PURPOSE_Control"));
		B.Connector(MA, TEXT("W"), West, true);
		B.Connector(MA, TEXT("E"), East);
		B.Connector(MB, TEXT("W"), West);
		B.Connector(MB, TEXT("E"), East);
		B.Connector(MC, TEXT("W"), West);
		B.Connector(MC, TEXT("E"), East);
		B.Connector(MD, TEXT("W"), West);
		B.Connector(MD, TEXT("E"), East, true);
		B.Power(MC, TEXT("PS_C"), EFloorPowerNodeType::Source, false, { TEXT("PC_C_E") });
		B.Power(MC, TEXT("PC_C_E"), EFloorPowerNodeType::Connector, false, {}, TEXT("E"));
		B.Power(MD, TEXT("PC_D_W"), EFloorPowerNodeType::Connector, false, { TEXT("CONS_DOOR_CD") }, TEXT("W"));
		B.PoweredDoor(MD, TEXT("DOOR_CD"), TEXT("W"), West, EFloorDoorFailState::Hold);
		B.Device<AFloorStructureTerminal>(MA, TEXT("TERM_A01_P02_STRUCT"), FVector(-60.f, 150.f, 0.f), -90.f);
		B.Device<AFloorPowerTerminal>(MC, TEXT("TERM_A01_P02_POWER"), FVector(0.f, 150.f, 0.f), -90.f)->NodeId = TEXT("PS_C");
		B.Checkpoint(MD, TEXT("CP_A01_P02"));

		const TArray<TPair<FName, const TCHAR*>> IsoCD = { { C, TEXT("C が北/中央にある間は D まで繋がらない（03 §4）") }, { D, TEXT("同上") } };
		UFloorLayoutData* P0 = B.Layout(TEXT("A01_P02_P0_CURRENT"), Z, TEXT("LAYOUT_A01P01_P0"), { { Bm, FIntVector(3, -1, 0) }, { C, FIntVector(4, 0, 0) } }, { D }, {}, IsoCD);
		UFloorLayoutData* P1 = B.Layout(TEXT("A01_P02_P1_ROUTE_OPEN"), Z, TEXT("LAYOUT_A01P01_P1"), { { Bm, FIntVector(3, -1, 0) }, { C, FIntVector(4, -1, 0) } }, { D }, { D });
		UFloorLayoutData* P2 = B.Layout(TEXT("A01_P02_P2_ROUTE_CLOSED"), Z, TEXT("LAYOUT_A01P01_P2"), { { Bm, FIntVector(3, -1, 0) }, { C, FIntVector(4, 1, 0) } }, { D }, {}, IsoCD);
		B.Manager(Z, { P0, P1, P2 }, A, FVector(-100.f, 0.f, 0.f));
		AfterManagers.Add([&B, Z, D]()
		{
			B.Progress(Z, D, TEXT("A01_P02_Done"), TEXT("MSG_A01_TutorialDone"));
			B.Hint(Z, TEXT("HINT_A01_P02_1"), EFloorHintCondition::TimeInZone, 90.f, TEXT("A01_P02_Done"));
			AFloorHint* H2 = B.Hint(Z, TEXT("HINT_A01_P02_2"), EFloorHintCondition::LayoutApplied, 0.f, TEXT("A01_P02_Done"));
			H2->LayoutIds = { TEXT("A01_P02_P2_ROUTE_CLOSED") };
			H2->Count = 2;
		});
	}

	// ================================================================ A01_P03 電力ロック扉の復旧（08 §5）
	{
		const FName Z = ZoneP03;
		const FName Lock = Id(Z, TEXT("LOCK")), Brkr = Id(Z, TEXT("BRKR")), Conduit = Id(Z, TEXT("CONDUIT"));
		AFloorModule* Start = B.Module(Z, TEXT("START"), FIntVector(6, -1, 0), false, TEXT("PURPOSE_A01_P03Start"));
		AFloorModule* Gen = B.Module(Z, TEXT("GEN"), FIntVector(6, 0, 0), false, TEXT("PURPOSE_A01_Gen"));
		AFloorModule* Cd = B.Module(Z, TEXT("CONDUIT"), FIntVector(7, -1, 0), true, TEXT("PURPOSE_A01_Conduit"), { FIntVector(7, -1, 0), FIntVector(7, 0, 0) });
		AFloorModule* Br = B.Module(Z, TEXT("BRKR"), FIntVector(8, -1, 0), false, TEXT("PURPOSE_A01_Brkr"));
		AFloorModule* Lk = B.Module(Z, TEXT("LOCK"), FIntVector(8, 0, 0), false, TEXT("PURPOSE_A01_Lock"));
		B.Connector(Start, TEXT("W"), West, true);
		B.Connector(Start, TEXT("N"), North);
		B.Connector(Start, TEXT("E"), East);
		B.Connector(Gen, TEXT("S"), South);
		B.Connector(Gen, TEXT("E"), East);
		B.Connector(Cd, TEXT("W"), West);
		B.Connector(Cd, TEXT("E"), East);
		B.Connector(Br, TEXT("W"), West);
		B.Connector(Lk, TEXT("W"), West);
		B.Connector(Lk, TEXT("E"), East, true);
		// 電力（08 §5.2）: 電源は固定区画 GEN。CONDUIT は W⇄E を中継（LF-PWR-003）
		B.Power(Gen, TEXT("PS_GEN"), EFloorPowerNodeType::Source, false, { TEXT("PC_GEN_E") });
		B.Power(Gen, TEXT("PC_GEN_E"), EFloorPowerNodeType::Connector, false, {}, TEXT("E"));
		B.Power(Cd, TEXT("PC_CD_W"), EFloorPowerNodeType::Connector, false, { TEXT("PC_CD_E") }, TEXT("W"));
		B.Power(Cd, TEXT("PC_CD_E"), EFloorPowerNodeType::Connector, false, { TEXT("PC_CD_W") }, TEXT("E"));
		B.Power(Lk, TEXT("PC_LOCK_W"), EFloorPowerNodeType::Connector, false, { TEXT("CONS_DOOR_LOCK") }, TEXT("W"));
		B.PoweredDoor(Lk, TEXT("DOOR_LOCK"), TEXT("W"), West, EFloorDoorFailState::Hold);
		B.Device<AFloorStructureTerminal>(Start, TEXT("TERM_A01_P03_STRUCT"), FVector(-60.f, -150.f, 0.f), 90.f);
		B.Device<AFloorPowerTerminal>(Br, TEXT("TERM_A01_P03_POWER"), FVector(60.f, 0.f, 0.f), 180.f)->NodeId = TEXT("PS_GEN");
		B.Record(Gen, TEXT("LOG_A01_02"), FVector(-120.f, 120.f, 0.f));
		B.Checkpoint(Lk, TEXT("CP_A01_P03"));

		UFloorLayoutData* P0 = B.Layout(TEXT("A01_P03_P0_SERVICE"), Z, TEXT("LAYOUT_A01_P03_P0"), { { Conduit, FIntVector(7, -1, 0) } }, { Lock }, {},
			{ { Lock, TEXT("P0 では隔壁室へ行けない（08 §5.3）") } });
		UFloorLayoutData* P1 = B.Layout(TEXT("A01_P03_P1_FEEDER"), Z, TEXT("LAYOUT_A01_P03_P1"), { { Conduit, FIntVector(7, 0, 0) } }, { Lock }, { Lock },
			{ { Brkr, TEXT("P1 では配電室へ行けない（08 §5.3）") } });
		B.Manager(Z, { P0, P1 }, Id(Z, TEXT("START")), FVector(-100.f, 0.f, 0.f));
		AfterManagers.Add([&B, Z, Lock]()
		{
			B.Progress(Z, Lock, TEXT("A01_P03_Done"));
			AFloorHint* H1 = B.Hint(Z, TEXT("HINT_A01_P03_1"), EFloorHintCondition::LayoutApplied, 60.f, TEXT("A01_P03_Done"));
			H1->LayoutIds = { TEXT("A01_P03_P1_FEEDER") };
			AFloorHint* H2 = B.Hint(Z, TEXT("HINT_A01_P03_2"), EFloorHintCondition::AfterHint, 120.f, TEXT("A01_P03_Done"));
			H2->AfterHint = H1;
			H2->bAlsoOnLayoutCount = true;
			H2->LayoutIds = { TEXT("A01_P03_P0_SERVICE"), TEXT("A01_P03_P1_FEEDER") };
			H2->Count = 4;
		});
	}

	// ================================================================ A01_P04 警告付き自動構造変更（08 §6）
	{
		const FName Z = ZoneP04;
		const FName Shuttle = Id(Z, TEXT("SHUTTLE")), Console = Id(Z, TEXT("CONSOLE")), Exit = Id(Z, TEXT("EXIT"));
		AFloorModule* Entry = B.Module(Z, TEXT("ENTRY"), FIntVector(9, 0, 0), false, TEXT("PURPOSE_A01_P04Entry"));
		AFloorModule* Wait = B.Module(Z, TEXT("WAIT"), FIntVector(9, 1, 0), false, TEXT("PURPOSE_A01_Wait"));
		AFloorModule* Sh = B.Module(Z, TEXT("SHUTTLE"), FIntVector(10, 0, 0), true, TEXT("PURPOSE_A01_Shuttle"), { FIntVector(10, 0, 0), FIntVector(10, 1, 0) });
		AFloorModule* Co = B.Module(Z, TEXT("CONSOLE"), FIntVector(11, 0, 0), false, TEXT("PURPOSE_A01_Console"));
		AFloorModule* Ex = B.Module(Z, TEXT("EXIT"), FIntVector(11, 1, 0), false, TEXT("PURPOSE_A01_Exit"));
		B.Connector(Entry, TEXT("W"), West, true);
		B.Connector(Entry, TEXT("N"), North);
		B.Connector(Entry, TEXT("E"), East);
		B.Connector(Wait, TEXT("S"), South);
		B.Connector(Wait, TEXT("E"), East);
		B.Connector(Sh, TEXT("W"), West);
		B.Connector(Sh, TEXT("E"), East);
		B.Connector(Co, TEXT("W"), West);
		B.Connector(Ex, TEXT("W"), West);
		B.Connector(Ex, TEXT("E"), East, true);
		B.Checkpoint(Ex, TEXT("CP_A01_P04"), TEXT("A01_P04_ExitLinked"));

		UFloorLayoutData* E0 = B.Layout(TEXT("A01_P04_E0_STANDBY"), Z, TEXT("LAYOUT_A01_P04_E0"), { { Shuttle, FIntVector(10, 0, 0) } }, { Exit }, {},
			{ { Exit, TEXT("起動前は出口へ行けない（08 §6.2）") } });
		UFloorLayoutData* E1 = B.Layout(TEXT("A01_P04_E1_EXIT_LINK"), Z, TEXT("LAYOUT_A01_P04_E1"), { { Shuttle, FIntVector(10, 1, 0) } }, { Exit }, {},
			{ { Console, TEXT("起動後は起動盤室が切り離される（08 §6.2）") } });
		B.Manager(Z, { E0 }, Id(Z, TEXT("ENTRY")), FVector(-100.f, 0.f, 0.f));
		AfterManagers.Add([&B, Z, E1, Co, Console]()
		{
			AFloorStructureEvent* Link = B.Event(Z, TEXT("EV_A01_P04_EXIT_LINK"), E1, 6.f, { Console }, TEXT("EVT_A01_P04_ExitLink"));
			Link->TriggerType = EFloorEventTrigger::Manual;
			Link->TriggeredFlag = TEXT("A01_P04_LiftStarted");
			Link->CompletedFlag = TEXT("A01_P04_ExitLinked");
			AFloorEventDevice* Lift = B.Device<AFloorEventDevice>(Co, TEXT("DEV_A01_P04_LIFT"), FVector(120.f, 0.f, 0.f), 180.f);
			Lift->Event = Link;
			AFloorHint* H1 = B.Hint(Z, TEXT("HINT_A01_P04_1"), EFloorHintCondition::EventDeferred, 20.f, TEXT("A01_P04_ExitLinked"));
			H1->Event = Link;
			AFloorHint* H2 = B.Hint(Z, TEXT("HINT_A01_P04_2"), EFloorHintCondition::EventDeferred, 60.f, TEXT("A01_P04_ExitLinked"));
			H2->Event = Link;
		});
	}

	// ================================================================ MS_GATE MAIN SHAFT 入口の仮部屋（08 §7, Q-28）
	{
		const FName Z = ZoneGate;
		AFloorModule* Lobby = B.Module(Z, TEXT("LOBBY"), FIntVector(12, 1, 0), false, TEXT("PURPOSE_MS_Lobby"));
		B.Connector(Lobby, TEXT("W"), West, true);
		B.Device<AFloorMaintenanceTerminal>(Lobby, TEXT("TERM_MS_MAINT"), FVector(0.f, 150.f, 0.f), -90.f);
		B.Checkpoint(Lobby, TEXT("CP_MS_GATE"));
		B.Manager(Z, {}, Id(Z, TEXT("LOBBY")));
		AfterManagers.Add([&B, Z]()
		{
			B.Progress(Z, Id(Z, TEXT("LOBBY")), TEXT("A01_Cleared"), TEXT("MSG_A01_Cleared"));
		});
	}

	for (const TFunction<void()>& Step : AfterManagers)
	{
		Step();
	}

	// ================================================================ エリア設定: 導入文・目的文の連鎖（08 §3.3 / §5.7 / §6.7 / §8.3）
	AFloorAreaSettings* Area = B.Spawn<AFloorAreaSettings>(FVector::ZeroVector, FRotator::ZeroRotator, TEXT("AreaSettings_AREA01"), 4);
	Area->AreaId = TEXT("AREA01");
	Area->IntroLines = { FloorText::Get(TEXT("INTRO_A01_1")), FloorText::Get(TEXT("INTRO_A01_2")) };
	auto Objective = [Area](const TCHAR* Flag, const TCHAR* Key, const TCHAR* Until = nullptr)
	{
		FFloorObjectiveStep& Step = Area->Objectives.AddDefaulted_GetRef();
		Step.Flag = Flag ? FName(Flag) : NAME_None;
		Step.UntilFlag = Until ? FName(Until) : NAME_None;
		Step.Text = FloorText::Get(Key);
	};
	Objective(nullptr, TEXT("OBJ_A01_Entry"));
	Objective(TEXT("A01_EntrySevered"), TEXT("OBJ_A01_Signal"));
	Objective(TEXT("A01_P01_Entered"), TEXT("OBJ_A01_P01"));
	Objective(TEXT("A01_P01_Done"), TEXT("OBJ_A01_P02"));
	Objective(TEXT("A01_P02_Done"), TEXT("OBJ_A01_P03"));
	Objective(TEXT("A01_P03_Done"), TEXT("OBJ_A01_P04"));
	Objective(TEXT("A01_P04_LiftStarted"), TEXT("OBJ_A01_P04_Evacuate"), TEXT("A01_P04_ExitLinked"));
	Objective(TEXT("A01_P04_ExitLinked"), TEXT("OBJ_A01_P04_Exit"));
	Objective(TEXT("A01_Cleared"), TEXT("OBJ_A01_Cleared"));

	B.Finish();
}
