// LOST FLOOR - 構造モジュールActor

#include "Structure/FloorModule.h"
#include "Structure/FloorConnectorComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// ブロックアウト寸法 cm（決定書 §6: 天井高 400, 壁厚 30, 標準開口 240×300, スラブ 50）
	constexpr float WallThickness = 30.f;
	constexpr float WallHeight = 400.f;
	constexpr float SlabThickness = 50.f;
}

AFloorModule::AFloorModule()
{
	PrimaryActorTick.bCanEverTick = false;

	ModuleRoot = CreateDefaultSubobject<USceneComponent>(TEXT("ModuleRoot"));
	ModuleRoot->SetMobility(EComponentMobility::Movable);
	SetRootComponent(ModuleRoot);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	auto MakeIsm = [this](const TCHAR* Name)
	{
		UInstancedStaticMeshComponent* Ism = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
		Ism->SetupAttachment(ModuleRoot);
		Ism->SetMobility(EComponentMobility::Movable);
		Ism->SetCollisionProfileName(TEXT("BlockAll"));
		Ism->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore); // 見下ろしカメラが壁に押し戻されないように
		return Ism;
	};
	BlockoutFloor = MakeIsm(TEXT("BlockoutFloor"));
	BlockoutWalls = MakeIsm(TEXT("BlockoutWalls"));
	if (Cube.Succeeded())
	{
		BlockoutFloor->SetStaticMesh(Cube.Object);
		BlockoutWalls->SetStaticMesh(Cube.Object);
	}
}

TArray<FIntVector> AFloorModule::GetOccupiedCells(const FIntVector& PivotSlot, int32 YawSteps) const
{
	TArray<FIntVector> Cells;
	Cells.Reserve(FootprintCells.Num());
	for (const FIntVector& Local : FootprintCells)
	{
		Cells.Add(PivotSlot + FloorGrid::RotateCell(Local, YawSteps));
	}
	return Cells;
}

TArray<UFloorConnectorComponent*> AFloorModule::GetConnectors() const
{
	TArray<UFloorConnectorComponent*> Connectors;
	GetComponents<UFloorConnectorComponent>(Connectors);
	return Connectors;
}

AFloorModule* AFloorModule::FindOwningModule(const AActor* Actor)
{
	for (const AActor* Current = Actor; Current; Current = Current->GetAttachParentActor())
	{
		if (const AFloorModule* Module = Cast<AFloorModule>(Current))
		{
			return const_cast<AFloorModule*>(Module);
		}
	}
	return nullptr;
}

void AFloorModule::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RebuildBlockout();
}

void AFloorModule::RebuildBlockout()
{
	BlockoutFloor->ClearInstances();
	BlockoutWalls->ClearInstances();
	if (!bGenerateBlockout)
	{
		return;
	}

	const float Slot = 400.f;
	const float Pitch = 450.f;
	auto AddBox = [](UInstancedStaticMeshComponent* Ism, const FVector& Center, const FVector& Size)
	{
		// Cube は 100cm 角・中心原点
		Ism->AddInstance(FTransform(FQuat::Identity, Center, Size / 100.f));
	};

	// 接続口のローカル位置（開口を空ける場所）
	TArray<FVector> Openings;
	for (const UFloorConnectorComponent* Connector : GetConnectors())
	{
		Openings.Add(Connector->GetComponentTransform().GetRelativeTransform(GetActorTransform()).GetLocation());
	}

	const FIntVector Directions[] = { FIntVector(1, 0, 0), FIntVector(-1, 0, 0), FIntVector(0, 1, 0), FIntVector(0, -1, 0) };
	for (const FIntVector& Cell : FootprintCells)
	{
		const FVector Center(Cell.X * Slot, Cell.Y * Slot, Cell.Z * Pitch);
		AddBox(BlockoutFloor, Center - FVector(0, 0, SlabThickness * 0.5f), FVector(Slot, Slot, SlabThickness));
		if (bGenerateCeiling)
		{
			AddBox(BlockoutFloor, Center + FVector(0, 0, WallHeight + 10.f), FVector(Slot, Slot, 20.f));
		}

		for (const FIntVector& Dir : Directions)
		{
			if (FootprintCells.Contains(Cell + Dir))
			{
				continue; // 同じモジュールの隣のセルとの間には壁を作らない
			}
			const FVector Normal(Dir.X, Dir.Y, 0.f);
			const FVector Edge = Center + Normal * (Slot * 0.5f);
			const bool bAlongX = Dir.X != 0;
			auto WallSize = [bAlongX](float Length, float Height) { return bAlongX ? FVector(WallThickness, Length, Height) : FVector(Length, WallThickness, Height); };
			const FVector Lateral = bAlongX ? FVector(0, 1, 0) : FVector(1, 0, 0);
			const FVector WallCenter = Edge - Normal * (WallThickness * 0.5f);

			const FVector* Opening = Openings.FindByPredicate([&Edge](const FVector& P) { return FVector::Dist2D(P, Edge) < 20.f && FMath::Abs(P.Z - Edge.Z) < 50.f; });
			if (!Opening)
			{
				AddBox(BlockoutWalls, WallCenter + FVector(0, 0, WallHeight * 0.5f), WallSize(Slot, WallHeight));
				continue;
			}
			// 開口 240×300（LF-ART-003）: 左右の袖壁と上の垂れ壁
			const float OpenWidth = 240.f;
			const float OpenHeight = 300.f;
			const float Side = (Slot - OpenWidth) * 0.5f;
			for (const float Sign : { -1.f, 1.f })
			{
				AddBox(BlockoutWalls, WallCenter + Lateral * Sign * (OpenWidth * 0.5f + Side * 0.5f) + FVector(0, 0, WallHeight * 0.5f), WallSize(Side, WallHeight));
			}
			AddBox(BlockoutWalls, WallCenter + FVector(0, 0, OpenHeight + (WallHeight - OpenHeight) * 0.5f), WallSize(OpenWidth, WallHeight - OpenHeight));
		}
	}

	const FLinearColor WallColor = BlockoutColor.A > 0.f ? BlockoutColor
		: (bIsMovable ? FLinearColor(0.18f, 0.32f, 0.55f) : FLinearColor(0.35f, 0.35f, 0.38f));
	if (UMaterialInstanceDynamic* Mid = BlockoutWalls->CreateDynamicMaterialInstance(0))
	{
		Mid->SetVectorParameterValue(TEXT("Color"), WallColor);
	}
	if (UMaterialInstanceDynamic* Mid = BlockoutFloor->CreateDynamicMaterialInstance(0))
	{
		Mid->SetVectorParameterValue(TEXT("Color"), WallColor * 0.6f + FLinearColor(0.1f, 0.1f, 0.1f, 1.f));
	}
}

void AFloorModule::BeginPlay()
{
	Super::BeginPlay();
	// 動的マテリアルは保存されないので、プレイ開始時に作り直す
	RebuildBlockout();
}
