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
		Ism->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore); // カメラは押し戻さず、遮る壁は切り欠いて見せる（05 Q-24）
		return Ism;
	};
	BlockoutFloor = MakeIsm(TEXT("BlockoutFloor"));
	BlockoutWalls = MakeIsm(TEXT("BlockoutWalls"));
	BlockoutWalls->SetVisibility(false); // 壁の当たり判定だけ（見た目は BlockoutWallVisual）
	BlockoutWallVisual = MakeIsm(TEXT("BlockoutWallVisual"));
	BlockoutWallVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (Cube.Succeeded())
	{
		BlockoutFloor->SetStaticMesh(Cube.Object);
		BlockoutWalls->SetStaticMesh(Cube.Object);
		BlockoutWallVisual->SetStaticMesh(Cube.Object);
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
	BlockoutWallVisual->ClearInstances();
	WallTransforms.Reset();
	CutWalls.Reset();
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

	// 壁は当たり判定用と見た目用の両方に同じ配置で入れる
	auto AddWall = [this](const FVector& Center, const FVector& Size)
	{
		const FTransform T(FQuat::Identity, Center, Size / 100.f);
		BlockoutWalls->AddInstance(T);
		BlockoutWallVisual->AddInstance(T);
		WallTransforms.Add(T);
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
				AddWall(WallCenter + FVector(0, 0, WallHeight * 0.5f), WallSize(Slot, WallHeight));
				continue;
			}
			// 開口 240×300（LF-ART-003）: 左右の袖壁と上の垂れ壁
			const float OpenWidth = 240.f;
			const float OpenHeight = 300.f;
			const float Side = (Slot - OpenWidth) * 0.5f;
			for (const float Sign : { -1.f, 1.f })
			{
				AddWall(WallCenter + Lateral * Sign * (OpenWidth * 0.5f + Side * 0.5f) + FVector(0, 0, WallHeight * 0.5f), WallSize(Side, WallHeight));
			}
			AddWall(WallCenter + FVector(0, 0, OpenHeight + (WallHeight - OpenHeight) * 0.5f), WallSize(OpenWidth, WallHeight - OpenHeight));
		}
	}

	const FLinearColor WallColor = BlockoutColor.A > 0.f ? BlockoutColor
		: (bIsMovable ? FLinearColor(0.18f, 0.32f, 0.55f) : FLinearColor(0.35f, 0.35f, 0.38f));
	if (UMaterialInstanceDynamic* Mid = BlockoutWallVisual->CreateDynamicMaterialInstance(0))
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

TArray<int32> AFloorModule::FindWallsCrossing(const FVector& WorldStart, const FVector& WorldEnd) const
{
	TArray<int32> Result;
	const FTransform& ActorTransform = GetActorTransform();
	const FVector Start = ActorTransform.InverseTransformPosition(WorldStart);
	const FVector End = ActorTransform.InverseTransformPosition(WorldEnd);
	if (Start.Equals(End))
	{
		return Result;
	}
	for (int32 i = 0; i < WallTransforms.Num(); ++i)
	{
		const FVector Extent = WallTransforms[i].GetScale3D() * 50.f;
		const FBox Box(WallTransforms[i].GetLocation() - Extent, WallTransforms[i].GetLocation() + Extent);
		if (FMath::LineBoxIntersection(Box, Start, End, End - Start))
		{
			Result.Add(i);
		}
	}
	return Result;
}

namespace
{
	/** 切り欠き後の見た目の配置: 下端はそのまま、上端を CutHeight までに下げる（全部が上なら潰す） */
	FTransform MakeCutTransform(const FTransform& Original, float CutHeight)
	{
		const FVector Scale = Original.GetScale3D();
		const float Bottom = Original.GetLocation().Z - Scale.Z * 50.f;
		const float Top = FMath::Min(Original.GetLocation().Z + Scale.Z * 50.f, CutHeight);
		FTransform Cut = Original;
		if (Top <= Bottom)
		{
			Cut.SetScale3D(FVector(Scale.X, Scale.Y, 0.f));
			return Cut;
		}
		Cut.SetLocation(FVector(Original.GetLocation().X, Original.GetLocation().Y, (Bottom + Top) * 0.5f));
		Cut.SetScale3D(FVector(Scale.X, Scale.Y, (Top - Bottom) / 100.f));
		return Cut;
	}
}

int32 AFloorModule::UpdateCutaway(const FVector& WorldStart, const FVector& WorldEnd)
{
	const TSet<int32> Wanted(FindWallsCrossing(WorldStart, WorldEnd));
	bool bChanged = false;
	for (const int32 Index : CutWalls.Difference(Wanted))
	{
		BlockoutWallVisual->UpdateInstanceTransform(Index, WallTransforms[Index], false, false, true);
		bChanged = true;
	}
	for (const int32 Index : Wanted.Difference(CutWalls))
	{
		BlockoutWallVisual->UpdateInstanceTransform(Index, MakeCutTransform(WallTransforms[Index], CutawayHeight), false, false, true);
		bChanged = true;
	}
	if (bChanged)
	{
		BlockoutWallVisual->MarkRenderStateDirty();
	}
	CutWalls = Wanted;
	return CutWalls.Num();
}

void AFloorModule::ClearCutaway()
{
	if (CutWalls.Num() > 0)
	{
		UpdateCutaway(FVector::ZeroVector, FVector::ZeroVector);
	}
}

float AFloorModule::GetVisibleWallHeight(int32 Index) const
{
	FTransform T;
	return BlockoutWallVisual->GetInstanceTransform(Index, T, false) ? T.GetScale3D().Z * 100.f : 0.f;
}
