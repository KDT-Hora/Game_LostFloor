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

	/** 矩形の集まりから Hole を除いた残り（床に階段の穴を空ける, K-10）。細すぎる切れ端は捨てる */
	TArray<FBox2D> SubtractRect(const TArray<FBox2D>& Pieces, const FBox2D& Hole)
	{
		TArray<FBox2D> Out;
		auto Keep = [&Out](const FVector2D& Min, const FVector2D& Max)
		{
			if (Max.X - Min.X > 1.f && Max.Y - Min.Y > 1.f)
			{
				Out.Add(FBox2D(Min, Max));
			}
		};
		for (const FBox2D& R : Pieces)
		{
			if (!R.Intersect(Hole))
			{
				Out.Add(R);
				continue;
			}
			const FVector2D HMin(FMath::Max(R.Min.X, Hole.Min.X), FMath::Max(R.Min.Y, Hole.Min.Y));
			const FVector2D HMax(FMath::Min(R.Max.X, Hole.Max.X), FMath::Min(R.Max.Y, Hole.Max.Y));
			Keep(R.Min, FVector2D(HMin.X, R.Max.Y));                       // 左
			Keep(FVector2D(HMax.X, R.Min.Y), R.Max);                       // 右
			Keep(FVector2D(HMin.X, R.Min.Y), FVector2D(HMax.X, HMin.Y));   // 下
			Keep(FVector2D(HMin.X, HMax.Y), FVector2D(HMax.X, R.Max.Y));   // 上
		}
		return Out;
	}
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
	BlockoutFloor->SetVisibility(false); // 床の当たり判定だけ（見た目は BlockoutFloorVisual, K-07）
	BlockoutFloorVisual = MakeIsm(TEXT("BlockoutFloorVisual"));
	BlockoutFloorVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BlockoutWalls = MakeIsm(TEXT("BlockoutWalls"));
	BlockoutWalls->SetVisibility(false); // 壁の当たり判定だけ（見た目は BlockoutWallVisual）
	BlockoutWallVisual = MakeIsm(TEXT("BlockoutWallVisual"));
	BlockoutWallVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (Cube.Succeeded())
	{
		BlockoutFloor->SetStaticMesh(Cube.Object);
		BlockoutFloorVisual->SetStaticMesh(Cube.Object);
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
	BlockoutFloorVisual->ClearInstances();
	FloorTransforms.Reset();
	HiddenFloors.Reset();
	HiddenWalls.Reset();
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
	// 床・段は当たり判定用と見た目用の両方に同じ配置で入れる（Cube は 100cm 角・中心原点）
	auto AddFloor = [this](const FVector& Center, const FVector& Size)
	{
		const FTransform T(FQuat::Identity, Center, Size / 100.f);
		BlockoutFloor->AddInstance(T);
		BlockoutFloorVisual->AddInstance(T);
		FloorTransforms.Add(T);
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
		// 床。上る階段の範囲には穴を空ける（K-10）
		TArray<FBox2D> Pieces = { FBox2D(FVector2D(Center.X - Slot * 0.5f, Center.Y - Slot * 0.5f), FVector2D(Center.X + Slot * 0.5f, Center.Y + Slot * 0.5f)) };
		for (const FFloorStairDesc& Stair : Stairs)
		{
			const float Above = Center.Z - Stair.Start.Z;
			if (Above > 1.f && Above <= Stair.GetRise() + 1.f)
			{
				Pieces = SubtractRect(Pieces, Stair.GetFootprint());
			}
		}
		for (const FBox2D& Piece : Pieces)
		{
			const FVector2D PieceCenter = Piece.GetCenter();
			const FVector2D PieceSize = Piece.GetSize();
			AddFloor(FVector(PieceCenter.X, PieceCenter.Y, Center.Z - SlabThickness * 0.5f), FVector(PieceSize.X, PieceSize.Y, SlabThickness));
		}
		if (bGenerateCeiling)
		{
			AddFloor(Center + FVector(0, 0, WallHeight + 10.f), FVector(Slot, Slot, 20.f));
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

	// 階段: 30cm 以下の段を積む（キャラクターの段差の上限 45cm 以内で歩いて上れる, K-10）
	for (const FFloorStairDesc& Stair : Stairs)
	{
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(Stair.GetRise() / 30.f - KINDA_SMALL_NUMBER));
		const float StepRise = Stair.GetRise() / Steps;
		const float Tread = Stair.Length / Steps;
		const FVector Forward = FRotator(0.f, Stair.DirectionYawSteps * 90.f, 0.f).Vector().GetSafeNormal2D();
		const bool bAlongX = FMath::Abs(Forward.X) > 0.5f;
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			const float Height = StepRise * (Step + 1);
			const FVector StepCenter = Stair.Start + Forward * (Tread * (Step + 0.5f)) + FVector(0.f, 0.f, Height * 0.5f);
			AddFloor(StepCenter, bAlongX ? FVector(Tread, Stair.Width, Height) : FVector(Stair.Width, Tread, Height));
		}
	}

	const FLinearColor WallColor = BlockoutColor.A > 0.f ? BlockoutColor
		: (bIsMovable ? FLinearColor(0.18f, 0.32f, 0.55f) : FLinearColor(0.35f, 0.35f, 0.38f));
	if (UMaterialInstanceDynamic* Mid = BlockoutWallVisual->CreateDynamicMaterialInstance(0))
	{
		Mid->SetVectorParameterValue(TEXT("Color"), WallColor);
	}
	if (UMaterialInstanceDynamic* Mid = BlockoutFloorVisual->CreateDynamicMaterialInstance(0))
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
	const TSet<int32> Changed = CutWalls.Union(Wanted).Difference(CutWalls.Intersect(Wanted));
	CutWalls = Wanted;
	for (const int32 Index : Changed)
	{
		BlockoutWallVisual->UpdateInstanceTransform(Index, GetWallVisualTransform(Index), false, false, true);
	}
	if (Changed.Num() > 0)
	{
		BlockoutWallVisual->MarkRenderStateDirty();
	}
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

FTransform AFloorModule::GetWallVisualTransform(int32 Index) const
{
	const FTransform& Original = WallTransforms[Index];
	if (HiddenWalls.Contains(Index))
	{
		FTransform Hidden = Original;
		Hidden.SetScale3D(FVector::ZeroVector);
		return Hidden;
	}
	return CutWalls.Contains(Index) ? MakeCutTransform(Original, CutawayHeight) : Original;
}

int32 AFloorModule::UpdateUpperLevelCut(float WorldFootZ, float Margin)
{
	const float Limit = WorldFootZ + Margin - GetActorLocation().Z; // ローカル Z（モジュールは Yaw のみ回る）
	auto IsAbove = [Limit](const FTransform& T) { return T.GetLocation().Z - T.GetScale3D().Z * 50.f > Limit; };

	bool bFloorChanged = false;
	for (int32 Index = 0; Index < FloorTransforms.Num(); ++Index)
	{
		const bool bHide = IsAbove(FloorTransforms[Index]);
		if (bHide == HiddenFloors.Contains(Index))
		{
			continue;
		}
		FTransform T = FloorTransforms[Index];
		if (bHide)
		{
			HiddenFloors.Add(Index);
			T.SetScale3D(FVector::ZeroVector);
		}
		else
		{
			HiddenFloors.Remove(Index);
		}
		BlockoutFloorVisual->UpdateInstanceTransform(Index, T, false, false, true);
		bFloorChanged = true;
	}
	if (bFloorChanged)
	{
		BlockoutFloorVisual->MarkRenderStateDirty();
	}

	bool bWallChanged = false;
	for (int32 Index = 0; Index < WallTransforms.Num(); ++Index)
	{
		const bool bHide = IsAbove(WallTransforms[Index]);
		if (bHide == HiddenWalls.Contains(Index))
		{
			continue;
		}
		if (bHide)
		{
			HiddenWalls.Add(Index);
		}
		else
		{
			HiddenWalls.Remove(Index);
		}
		BlockoutWallVisual->UpdateInstanceTransform(Index, GetWallVisualTransform(Index), false, false, true);
		bWallChanged = true;
	}
	if (bWallChanged)
	{
		BlockoutWallVisual->MarkRenderStateDirty();
	}

	// 上の階に取り付けた設備（扉・端末など）も隠す。自分で隠したものだけを戻す
	TArray<AActor*> Attached;
	GetAttachedActors(Attached, true, true);
	const float WorldLimit = WorldFootZ + Margin;
	for (AActor* Actor : Attached)
	{
		const bool bHide = Actor->GetActorLocation().Z > WorldLimit;
		const int32 Found = HiddenAttached.IndexOfByKey(Actor);
		if (bHide && Found == INDEX_NONE && !Actor->IsHidden())
		{
			Actor->SetActorHiddenInGame(true);
			HiddenAttached.Add(Actor);
		}
		else if (!bHide && Found != INDEX_NONE)
		{
			Actor->SetActorHiddenInGame(false);
			HiddenAttached.RemoveAt(Found);
		}
	}
	return HiddenFloors.Num() + HiddenWalls.Num();
}

void AFloorModule::ClearUpperLevelCut()
{
	UpdateUpperLevelCut(TNumericLimits<float>::Max() * 0.5f, 0.f);
}

bool AFloorModule::IsFloorPieceVisible(int32 Index) const
{
	FTransform T;
	return BlockoutFloorVisual->GetInstanceTransform(Index, T, false) && !T.GetScale3D().IsNearlyZero();
}

FBox2D FFloorStairDesc::GetFootprint() const
{
	const FVector Forward = FRotator(0.f, DirectionYawSteps * 90.f, 0.f).Vector().GetSafeNormal2D();
	const FVector Side(-Forward.Y, Forward.X, 0.f);
	const FVector A = Start + Side * (Width * 0.5f);
	const FVector B = Start - Side * (Width * 0.5f) + Forward * Length;
	return FBox2D(FVector2D(FMath::Min(A.X, B.X), FMath::Min(A.Y, B.Y)), FVector2D(FMath::Max(A.X, B.X), FMath::Max(A.Y, B.Y)));
}

float FFloorStairDesc::GetRise() const
{
	return Levels * 450.f; // 垂直ピッチ（決定書 §6。ブロックアウトと同じ値）
}
