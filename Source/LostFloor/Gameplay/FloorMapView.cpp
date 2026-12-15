// LOST FLOOR - 構造マップの表示モデル

#include "Gameplay/FloorMapView.h"

FVector2D FFloorMapCamera::Project(const FVector& World, const FVector2D& ViewSize, float* OutDepth) const
{
	FVector R = World - Focus;
	if (FloorSeparation > 0.f && VerticalSlotPitch > 0.f)
	{
		// 分離表示: 選択階層から離れた階層ほど上下に広げる（LF-UI-013）
		const int32 Floor = FMath::FloorToInt(World.Z / VerticalSlotPitch + 0.01f);
		R.Z += (Floor - SeparationPivotFloor) * FloorSeparation;
	}
	const float YawRad = FMath::DegreesToRadians(Yaw);
	const float PitchRad = FMath::DegreesToRadians(FMath::Clamp(Pitch, MinPitch, MaxPitch));
	// 画面上 = 視線の向き（北を Yaw だけ時計回りに回した向き）、画面右 = その右手
	const float X = R.X * FMath::Cos(YawRad) - R.Y * FMath::Sin(YawRad);
	const float Y = R.X * FMath::Sin(YawRad) + R.Y * FMath::Cos(YawRad);
	const float S = GetScale();
	if (OutDepth)
	{
		*OutDepth = -Y * FMath::Cos(PitchRad) + R.Z * FMath::Sin(PitchRad);
	}
	return ViewSize * 0.5f + FVector2D(X * S, -(Y * FMath::Sin(PitchRad) + R.Z * FMath::Cos(PitchRad)) * S);
}

void FFloorMapCamera::PanByScreen(const FVector2D& ScreenDelta)
{
	const float S = GetScale();
	if (S <= 0.f)
	{
		return;
	}
	const float YawRad = FMath::DegreesToRadians(Yaw);
	const float PitchRad = FMath::DegreesToRadians(FMath::Clamp(Pitch, MinPitch, MaxPitch));
	// 画面の内容を手でつかんで動かす向き（右へドラッグ → 注視点は左へ）
	const float X = -ScreenDelta.X / S;
	const float Y = ScreenDelta.Y / (S * FMath::Sin(PitchRad));
	Focus.X += X * FMath::Cos(YawRad) + Y * FMath::Sin(YawRad);
	Focus.Y += -X * FMath::Sin(YawRad) + Y * FMath::Cos(YawRad);
}

void FFloorMapCamera::Rotate(float DeltaYaw, float DeltaPitch)
{
	Yaw = FMath::UnwindDegrees(Yaw + DeltaYaw);
	Pitch = FMath::Clamp(Pitch + DeltaPitch, MinPitch, MaxPitch);
}

void FFloorMapCamera::ZoomBy(float Factor)
{
	Zoom = FMath::Clamp(Zoom * Factor, MinZoom, MaxZoom);
}

void FFloorMapCamera::ResetNorth()
{
	Yaw = 0.f;
	Pitch = FFloorMapCamera().Pitch;
}

void FFloorMapPresenter::StyleOf(EFloorLinkState State, EFloorMapLineStyle& OutStyle, EFloorMapIcon& OutIcon)
{
	switch (State)
	{
	case EFloorLinkState::Open:         OutStyle = EFloorMapLineStyle::Solid;  OutIcon = EFloorMapIcon::None;  break;
	case EFloorLinkState::OneWay:       OutStyle = EFloorMapLineStyle::Solid;  OutIcon = EFloorMapIcon::Arrow; break;
	case EFloorLinkState::DoorClosed:   OutStyle = EFloorMapLineStyle::Dashed; OutIcon = EFloorMapIcon::Bar;   break;
	case EFloorLinkState::NoPower:      OutStyle = EFloorMapLineStyle::Dotted; OutIcon = EFloorMapIcon::Power; break;
	case EFloorLinkState::AccessLocked: OutStyle = EFloorMapLineStyle::Dashed; OutIcon = EFloorMapIcon::Lock;  break;
	case EFloorLinkState::ZoneGate:     OutStyle = EFloorMapLineStyle::Solid;  OutIcon = EFloorMapIcon::None;  break; // 区画の出入口（Q-30）
	default:                            OutStyle = EFloorMapLineStyle::PhysicalOnly; OutIcon = EFloorMapIcon::Cut; break;
	}
}

FFloorMapViewScene FFloorMapPresenter::Build(const FFloorMapState& State, TFunctionRef<FFloorModuleDiscovery(FName)> Discovery, const FFloorMapFilter& Filter)
{
	FFloorMapViewScene Scene;
	Scene.Grid = State.Grid;

	TMap<FName, FFloorModuleDiscovery> Known;
	for (const FFloorMapModule& Module : State.Modules)
	{
		FFloorModuleDiscovery Found = Filter.bRevealAll ? FFloorModuleDiscovery{ true, true } : Discovery(Module.ModuleId);
		if (!Found.IsDiscovered())
		{
			continue; // 未発見は出さない（LF-UI-003 / LF-SCN-001）
		}
		Known.Add(Module.ModuleId, Found);

		FFloorMapViewModule& View = Scene.Modules.AddDefaulted_GetRef();
		View.ModuleId = Module.ModuleId;
		View.Floor = Module.Slot.Z;
		View.Cells = Module.Cells;
		View.Knowledge = Found.bScanned ? EFloorMapKnowledge::Scanned : EFloorMapKnowledge::Entered;
		View.Emphasis = Filter.EmphasisOf(View.Floor);
		// 移動可否・固定はスキャンで分かる（LF-SCN-003）。プレビューの移動は端末が示すので常に出す
		View.bMovable = Found.bScanned && Module.bMovable;
		View.bAnchored = Found.bScanned && Module.bAnchored;
		View.bMoves = Module.bMoves;
		View.bPlayerHere = Module.ModuleId == Filter.PlayerModule;
		Scene.Floors.AddUnique(View.Floor);
	}

	auto FloorOf = [&State](const FVector& Location)
	{
		return State.Grid.VerticalSlotPitch > 0.f ? FMath::FloorToInt((Location.Z - State.Grid.Origin.Z) / State.Grid.VerticalSlotPitch + 0.01f) : 0;
	};

	for (const FFloorMapLink& Link : State.Links)
	{
		const FFloorModuleDiscovery* A = Known.Find(Link.ModuleA);
		const FFloorModuleDiscovery* B = Known.Find(Link.ModuleB);
		// 片側が未発見でも、もう片側をスキャンしていれば接続口の状態は分かる（LF-SCN-004）
		const bool bSwap = !A && B && B->bScanned;
		const bool bHalf = bSwap || (A && A->bScanned && !B);
		if ((!A || !B) && !bHalf)
		{
			continue;
		}
		FFloorMapViewLink& View = Scene.Links.AddDefaulted_GetRef();
		View.ModuleA = bSwap ? Link.ModuleB : Link.ModuleA;
		View.ModuleB = bSwap ? Link.ModuleA : Link.ModuleB;
		View.bOtherEndUnknown = bHalf;
		View.Location = Link.Location;
		View.Floor = FloorOf(Link.Location);
		View.Emphasis = Filter.EmphasisOf(View.Floor);
		View.bForwardAToB = bSwap ? !Link.bForwardAToB : Link.bForwardAToB;
		// 通行状態はどちらかをスキャンして初めて分かる。物理接続は両方を知っていれば分かる（LF-UI-004）
		if ((A && A->bScanned) || (B && B->bScanned))
		{
			StyleOf(Link.State, View.Style, View.Icon);
		}
	}

	for (const FFloorConnectorStatus& End : State.OpenEnds)
	{
		const FFloorModuleDiscovery* Owner = Known.Find(End.ModuleId);
		if (!Owner || !Owner->bScanned)
		{
			continue;
		}
		FFloorMapViewOpenEnd& View = Scene.OpenEnds.AddDefaulted_GetRef();
		View.ModuleId = End.ModuleId;
		View.ConnectorId = End.ConnectorId;
		View.Location = End.Location;
		View.Floor = FloorOf(End.Location);
		View.Emphasis = Filter.EmphasisOf(View.Floor);
	}

	Scene.Floors.Sort();
	return Scene;
}

int32 FFloorMapPresenter::CycleFloor(const TArray<int32>& Floors, int32 Current, int32 Delta)
{
	if (Floors.Num() == 0)
	{
		return INDEX_NONE;
	}
	// 並び: [全階層, 最下階, …, 最上階]
	const int32 Count = Floors.Num() + 1;
	int32 Index = Current == INDEX_NONE ? 0 : Floors.IndexOfByKey(Current) + 1;
	Index = ((Index + (Delta >= 0 ? 1 : -1)) % Count + Count) % Count;
	return Index == 0 ? INDEX_NONE : Floors[Index - 1];
}

void FFloorMapCamera::FitToScenes(TArrayView<const FFloorMapViewScene* const> Scenes, const FVector2D& ViewSize, float Margin)
{
	// 回転・倍率 1 で投影した範囲から決める
	FFloorMapCamera Probe = *this;
	Probe.Focus = FVector::ZeroVector;
	Probe.Zoom = 1.f;
	FBox2D Bounds(ForceInit);
	FBox WorldBounds(ForceInit);
	for (const FFloorMapViewScene* Scene : Scenes)
	{
		if (!Scene)
		{
			continue;
		}
		const float Half = Scene->Grid.HorizontalSlotSize * 0.5f;
		for (const FFloorMapViewModule& Module : Scene->Modules)
		{
			for (const FIntVector& Cell : Module.Cells)
			{
				const FVector C = Scene->Grid.SlotToWorld(Cell);
				for (const FVector Corner : { FVector(-Half, -Half, 0), FVector(Half, -Half, 0), FVector(Half, Half, 0), FVector(-Half, Half, 0) })
				{
					Bounds += Probe.Project(C + Corner, FVector2D::ZeroVector);
					WorldBounds += C + Corner;
				}
			}
		}
	}
	if (!Bounds.bIsValid)
	{
		return;
	}
	const FVector2D Extent = Bounds.GetSize();
	const float FitX = Extent.X > KINDA_SMALL_NUMBER ? ViewSize.X * Margin / Extent.X : MaxZoom;
	const float FitY = Extent.Y > KINDA_SMALL_NUMBER ? ViewSize.Y * Margin / Extent.Y : MaxZoom;
	Zoom = FMath::Clamp(FMath::Min(FitX, FitY), MinZoom, MaxZoom);
	Focus = WorldBounds.GetCenter();
}
