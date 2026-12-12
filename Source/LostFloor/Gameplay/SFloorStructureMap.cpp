// LOST FLOOR - 構造マップの描画

#include "Gameplay/SFloorStructureMap.h"
#include "Gameplay/FloorText.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/CoreStyle.h"
#include "Fonts/FontMeasure.h"

namespace FloorMapPaint
{
	// 色（色だけに頼らず、線種・アイコン・塗りの有無でも区別する, LF-UI-005 / LF-UI-014）
	const FLinearColor ScannedFill(0.18f, 0.42f, 0.62f, 0.55f);
	const FLinearColor MovableFill(0.62f, 0.45f, 0.16f, 0.55f);
	const FLinearColor Outline(0.85f, 0.92f, 1.f, 1.f);
	const FLinearColor LinkOpen(0.45f, 0.95f, 0.55f, 1.f);
	const FLinearColor LinkClosed(0.95f, 0.75f, 0.3f, 1.f);
	const FLinearColor LinkPower(1.f, 0.4f, 0.35f, 1.f);
	const FLinearColor LinkUnknown(0.7f, 0.7f, 0.75f, 1.f);
	const FLinearColor Anchor(0.85f, 0.6f, 1.f, 1.f);
	const FLinearColor Player(1.f, 1.f, 1.f, 1.f);

	float AlphaOf(EFloorMapEmphasis Emphasis) { return Emphasis == EFloorMapEmphasis::Faded ? 0.22f : 1.f; }

	FLinearColor WithAlpha(FLinearColor C, float Alpha)
	{
		C.A *= Alpha;
		return C;
	}

	struct FPainter
	{
		const FGeometry& Geometry;
		FSlateWindowElementList& Out;
		int32 Layer;

		void Line(const FVector2D& A, const FVector2D& B, const FLinearColor& Color, float Thickness) const
		{
			TArray<FVector2D> Points = { A, B };
			FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Color, true, Thickness);
		}

		/** 破線（Dash=線の長さ, Gap=隙間） */
		void Dashed(const FVector2D& A, const FVector2D& B, const FLinearColor& Color, float Thickness, float Dash, float Gap) const
		{
			const float Length = FVector2D::Distance(A, B);
			if (Length < KINDA_SMALL_NUMBER)
			{
				return;
			}
			const FVector2D Dir = (B - A) / Length;
			for (float T = 0.f; T < Length; T += Dash + Gap)
			{
				Line(A + Dir * T, A + Dir * FMath::Min(T + Dash, Length), Color, Thickness);
			}
		}

		void Polygon(TArrayView<const FVector2D> Points, const FLinearColor& Color) const
		{
			if (Points.Num() < 3)
			{
				return;
			}
			static const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
			const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*White);
			const FSlateRenderTransform& Transform = Geometry.GetAccumulatedRenderTransform();
			TArray<FSlateVertex> Verts;
			TArray<SlateIndex> Indices;
			for (const FVector2D& P : Points)
			{
				Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, FVector2f(P), FVector2f(0.5f, 0.5f), Color.ToFColor(true)));
			}
			for (int32 I = 1; I + 1 < Points.Num(); ++I)
			{
				Indices.Append({ 0, (SlateIndex)I, (SlateIndex)(I + 1) });
			}
			FSlateDrawElement::MakeCustomVerts(Out, Layer, Handle, Verts, Indices, nullptr, 0, 0);
		}

		void Text(const FVector2D& Center, const FText& Text, int32 Size, const FLinearColor& Color, bool bCentered = true) const
		{
			const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Regular", Size);
			const FVector2D Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Font);
			const FVector2D TopLeft = bCentered ? Center - Measure * 0.5f : Center - FVector2D(0.f, Measure.Y * 0.5f);
			FSlateDrawElement::MakeText(Out, Layer, Geometry.ToPaintGeometry(Measure, FSlateLayoutTransform(TopLeft)), Text, Font, ESlateDrawEffect::None, Color);
		}

		/** 接続・モジュールの上に重ねるアイコン（線で描く。フォントに依存しない） */
		void Icon(EFloorMapIcon Icon, const FVector2D& C, const FVector2D& Along, const FLinearColor& Color) const
		{
			const FVector2D Dir = Along.GetSafeNormal();
			const FVector2D Side(-Dir.Y, Dir.X);
			const float R = 7.f;
			switch (Icon)
			{
			case EFloorMapIcon::Arrow:
				Line(C + Dir * R, C - Dir * R + Side * R, Color, 2.5f);
				Line(C + Dir * R, C - Dir * R - Side * R, Color, 2.5f);
				break;
			case EFloorMapIcon::Bar:
				Line(C + Side * R * 1.4f, C - Side * R * 1.4f, Color, 4.f);
				break;
			case EFloorMapIcon::Power:
				Line(C + FVector2D(2, -R - 2), C + FVector2D(-4, 1), Color, 2.5f);
				Line(C + FVector2D(-4, 1), C + FVector2D(4, -1), Color, 2.5f);
				Line(C + FVector2D(4, -1), C + FVector2D(-2, R + 2), Color, 2.5f);
				break;
			case EFloorMapIcon::Lock:
			{
				const FVector2D Box[] = { C + FVector2D(-6, -1), C + FVector2D(6, -1), C + FVector2D(6, 8), C + FVector2D(-6, 8) };
				for (int32 I = 0; I < 4; ++I)
				{
					Line(Box[I], Box[(I + 1) % 4], Color, 2.f);
				}
				Line(C + FVector2D(-4, -1), C + FVector2D(-4, -6), Color, 2.f);
				Line(C + FVector2D(-4, -6), C + FVector2D(4, -6), Color, 2.f);
				Line(C + FVector2D(4, -6), C + FVector2D(4, -1), Color, 2.f);
				break;
			}
			case EFloorMapIcon::Cut:
				Line(C + FVector2D(-R, -R), C + FVector2D(R, R), Color, 2.5f);
				Line(C + FVector2D(-R, R), C + FVector2D(R, -R), Color, 2.5f);
				break;
			default:
				break;
			}
		}

		void StyledLine(const FVector2D& A, const FVector2D& B, EFloorMapLineStyle Style, const FLinearColor& Color) const
		{
			switch (Style)
			{
			case EFloorMapLineStyle::Solid:  Line(A, B, Color, 4.f); break;
			case EFloorMapLineStyle::Dashed: Dashed(A, B, Color, 3.f, 10.f, 6.f); break;
			case EFloorMapLineStyle::Dotted: Dashed(A, B, Color, 3.f, 3.f, 5.f); break;
			default:                         Line(A, B, Color, 1.5f); break;
			}
		}
	};

	FLinearColor LinkColor(const FFloorMapViewLink& Link)
	{
		if (Link.Style == EFloorMapLineStyle::PhysicalOnly)
		{
			return LinkUnknown;
		}
		switch (Link.Icon)
		{
		case EFloorMapIcon::Power: return LinkPower;
		case EFloorMapIcon::Bar:
		case EFloorMapIcon::Lock:  return LinkClosed;
		default:                   return LinkOpen;
		}
	}
}

void SFloorStructureMap::Construct(const FArguments& InArgs)
{
	GetScene = InArgs._Scene;
	GetCamera = InArgs._Camera;
	bShowLegend = InArgs._ShowLegend;
}

int32 SFloorStructureMap::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace FloorMapPaint;
	const FFloorMapViewScene* Scene = GetScene.IsBound() ? GetScene.Execute() : nullptr;
	const FFloorMapCamera* Camera = GetCamera.IsBound() ? GetCamera.Execute() : nullptr;
	if (!Scene || !Camera)
	{
		return LayerId;
	}
	const FVector2D Size = AllottedGeometry.GetLocalSize();
	const FFloorGridSpec& Grid = Scene->Grid;
	const float Half = Grid.HorizontalSlotSize * 0.5f;
	auto Project = [&](const FVector& W) { return Camera->Project(W, Size); };
	auto CellCenter = [&](const FIntVector& Cell) { return Grid.SlotToWorld(Cell); };

	// 下の階層から描く。同じ階層は奥から（LF-UI-002）
	TArray<const FFloorMapViewModule*> Order;
	for (const FFloorMapViewModule& M : Scene->Modules)
	{
		if (M.Emphasis != EFloorMapEmphasis::Hidden)
		{
			Order.Add(&M);
		}
	}
	auto DepthOf = [&](const FFloorMapViewModule* M)
	{
		float Depth = 0.f;
		Camera->Project(M->Cells.Num() ? CellCenter(M->Cells[0]) : FVector::ZeroVector, Size, &Depth);
		return Depth;
	};
	Order.Sort([&](const FFloorMapViewModule& A, const FFloorMapViewModule& B)
	{
		return A.Floor != B.Floor ? A.Floor < B.Floor : DepthOf(&A) < DepthOf(&B);
	});

	int32 Layer = LayerId;
	auto ModuleCenter = [&](const FFloorMapViewModule& M)
	{
		FVector Sum = FVector::ZeroVector;
		for (const FIntVector& Cell : M.Cells)
		{
			Sum += CellCenter(Cell);
		}
		return M.Cells.Num() ? Sum / M.Cells.Num() : Sum;
	};
	auto NearestCellCenter = [&](FName ModuleId, const FVector& Near)
	{
		const FFloorMapViewModule* M = Scene->FindModule(ModuleId);
		FVector Best = Near;
		float BestDist = TNumericLimits<float>::Max();
		for (const FIntVector& Cell : M ? M->Cells : TArray<FIntVector>())
		{
			const float D = FVector::DistSquared(CellCenter(Cell), Near);
			if (D < BestDist)
			{
				BestDist = D;
				Best = CellCenter(Cell);
			}
		}
		return Best;
	};

	for (const FFloorMapViewModule* M : Order)
	{
		const float Alpha = AlphaOf(M->Emphasis);
		const FPainter P{ AllottedGeometry, OutDrawElements, ++Layer };
		TSet<FIntVector> CellSet(M->Cells);
		for (const FIntVector& Cell : M->Cells)
		{
			const FVector C = CellCenter(Cell);
			const FVector2D Corners[] = {
				Project(C + FVector(-Half, -Half, 0)), Project(C + FVector(Half, -Half, 0)),
				Project(C + FVector(Half, Half, 0)), Project(C + FVector(-Half, Half, 0)) };
			// スキャン済みは塗る。進入済みは輪郭だけ（LF-UI-014）
			if (M->Knowledge == EFloorMapKnowledge::Scanned)
			{
				P.Polygon(Corners, WithAlpha(M->bMovable ? MovableFill : ScannedFill, Alpha));
			}
			// 外周の辺だけ（同じモジュールの隣接セルとの境は描かない）
			const FIntVector Neighbors[] = { Cell + FIntVector(0, -1, 0), Cell + FIntVector(1, 0, 0), Cell + FIntVector(0, 1, 0), Cell + FIntVector(-1, 0, 0) };
			for (int32 I = 0; I < 4; ++I)
			{
				if (CellSet.Contains(Neighbors[I]))
				{
					continue;
				}
				const FLinearColor Color = WithAlpha(M->bAnchored ? Anchor : Outline, Alpha);
				if (M->bMoves)
				{
					P.Dashed(Corners[I], Corners[(I + 1) % 4], Color, 2.5f, 8.f, 5.f); // 移動予定（LF-UI-006）
				}
				else
				{
					P.Line(Corners[I], Corners[(I + 1) % 4], Color, M->bAnchored ? 4.f : 2.f);
				}
			}
		}
		const FVector2D Center = Project(ModuleCenter(*M));
		// 縮小表示では文字も小さく（端末の比較マップ）
		const int32 LabelSize = FMath::Clamp(FMath::RoundToInt(11.f * Camera->GetScale() / 0.3f), 7, 12);
		P.Text(Center + FVector2D(0.f, -10.f), FloorText::ForModule(M->ModuleId), LabelSize, WithAlpha(FLinearColor::White, Alpha));
		if (M->Knowledge == EFloorMapKnowledge::Entered)
		{
			P.Text(Center + FVector2D(0.f, 8.f), FloorText::Get(TEXT("MAP_NotScanned")), 9, WithAlpha(LinkUnknown, Alpha));
		}
		if (M->bAnchored)
		{
			P.Icon(EFloorMapIcon::Lock, Center + FVector2D(0.f, 14.f), FVector2D(1, 0), WithAlpha(Anchor, Alpha));
			P.Text(Center + FVector2D(0.f, 32.f), FloorText::Get(TEXT("UI_Anchored")), 9, WithAlpha(Anchor, Alpha));
		}
	}

	// 接続（物理接続レイヤー + 通行状態, LF-UI-004/005）
	{
		const FPainter P{ AllottedGeometry, OutDrawElements, ++Layer };
		for (const FFloorMapViewLink& Link : Scene->Links)
		{
			if (Link.Emphasis == EFloorMapEmphasis::Hidden)
			{
				continue;
			}
			const FLinearColor Color = WithAlpha(LinkColor(Link), AlphaOf(Link.Emphasis));
			const FVector2D A = Project(NearestCellCenter(Link.ModuleA, Link.Location));
			const FVector2D Mid = Project(Link.Location);
			// 相手が未発見なら接続口の少し先まで（相手の中は描かない）
			const FVector2D B = Link.bOtherEndUnknown ? Mid + (Mid - A).GetSafeNormal() * 14.f : Project(NearestCellCenter(Link.ModuleB, Link.Location));
			P.StyledLine(A, Mid, Link.Style, Color);
			P.StyledLine(Mid, B, Link.Style, Color);
			P.Icon(Link.Icon, Mid, Link.bForwardAToB ? B - A : A - B, Color);
		}
		for (const FFloorMapViewOpenEnd& End : Scene->OpenEnds)
		{
			if (End.Emphasis != EFloorMapEmphasis::Hidden)
			{
				P.Icon(EFloorMapIcon::Cut, Project(End.Location), FVector2D(1, 0), WithAlpha(LinkUnknown, AlphaOf(End.Emphasis)));
			}
		}
		if (Scene->PlayerLocation.IsSet())
		{
			// 現在地: 白い菱形
			const FVector2D C = Project(Scene->PlayerLocation.GetValue());
			const FVector2D Diamond[] = { C + FVector2D(0, -9), C + FVector2D(7, 0), C + FVector2D(0, 9), C + FVector2D(-7, 0) };
			P.Polygon(Diamond, Player);
		}
	}

	// 凡例（LF-UI-014: 全状態を色以外でも読み取れる）
	if (bShowLegend)
	{
		const FPainter P{ AllottedGeometry, OutDrawElements, ++Layer };
		struct FEntry { const TCHAR* Key; TFunction<void(const FVector2D&)> Draw; };
		const FVector2D W(28.f, 0.f);
		const TArray<FEntry> Entries = {
			{ TEXT("MAP_LegendEntered"), [&](const FVector2D& C) { const FVector2D Q[] = { C - W * 0.5f + FVector2D(0, -6), C + W * 0.5f + FVector2D(0, -6), C + W * 0.5f + FVector2D(0, 6), C - W * 0.5f + FVector2D(0, 6) }; for (int32 I = 0; I < 4; ++I) { P.Line(Q[I], Q[(I + 1) % 4], Outline, 2.f); } } },
			{ TEXT("MAP_LegendScanned"), [&](const FVector2D& C) { const FVector2D Q[] = { C - W * 0.5f + FVector2D(0, -6), C + W * 0.5f + FVector2D(0, -6), C + W * 0.5f + FVector2D(0, 6), C - W * 0.5f + FVector2D(0, 6) }; P.Polygon(Q, ScannedFill); } },
			{ TEXT("MAP_LegendPhysical"), [&](const FVector2D& C) { P.StyledLine(C - W * 0.5f, C + W * 0.5f, EFloorMapLineStyle::PhysicalOnly, LinkUnknown); } },
			{ TEXT("MAP_LegendOpen"), [&](const FVector2D& C) { P.StyledLine(C - W * 0.5f, C + W * 0.5f, EFloorMapLineStyle::Solid, LinkOpen); } },
			{ TEXT("MAP_LegendOneWay"), [&](const FVector2D& C) { P.StyledLine(C - W * 0.5f, C + W * 0.5f, EFloorMapLineStyle::Solid, LinkOpen); P.Icon(EFloorMapIcon::Arrow, C, W, LinkOpen); } },
			{ TEXT("MAP_LegendDoor"), [&](const FVector2D& C) { P.StyledLine(C - W * 0.5f, C + W * 0.5f, EFloorMapLineStyle::Dashed, LinkClosed); P.Icon(EFloorMapIcon::Bar, C, W, LinkClosed); } },
			{ TEXT("MAP_LegendPower"), [&](const FVector2D& C) { P.StyledLine(C - W * 0.5f, C + W * 0.5f, EFloorMapLineStyle::Dotted, LinkPower); P.Icon(EFloorMapIcon::Power, C, W, LinkPower); } },
			{ TEXT("MAP_LegendAccess"), [&](const FVector2D& C) { P.StyledLine(C - W * 0.5f, C + W * 0.5f, EFloorMapLineStyle::Dashed, LinkClosed); P.Icon(EFloorMapIcon::Lock, C, W, LinkClosed); } },
			{ TEXT("MAP_LegendCut"), [&](const FVector2D& C) { P.Icon(EFloorMapIcon::Cut, C, W, LinkUnknown); } },
			{ TEXT("MAP_LegendAnchor"), [&](const FVector2D& C) { P.Icon(EFloorMapIcon::Lock, C, W, Anchor); } },
			{ TEXT("MAP_LegendMoves"), [&](const FVector2D& C) { P.Dashed(C - W * 0.5f, C + W * 0.5f, Outline, 2.5f, 8.f, 5.f); } },
			{ TEXT("MAP_LegendPlayer"), [&](const FVector2D& C) { const FVector2D D[] = { C + FVector2D(0, -9), C + FVector2D(7, 0), C + FVector2D(0, 9), C + FVector2D(-7, 0) }; P.Polygon(D, Player); } },
		};
		const float RowHeight = 22.f;
		FVector2D Origin(Size.X - 230.f, Size.Y - 20.f - RowHeight * Entries.Num());
		P.Text(Origin + FVector2D(0.f, -14.f), FloorText::Get(TEXT("MAP_Legend")), 11, FLinearColor::White, false);
		for (int32 I = 0; I < Entries.Num(); ++I)
		{
			const FVector2D Row = Origin + FVector2D(0.f, 12.f + I * RowHeight);
			Entries[I].Draw(Row + FVector2D(18.f, 0.f));
			P.Text(Row + FVector2D(44.f, 0.f), FloorText::Get(Entries[I].Key), 10, FLinearColor::White, false);
		}
	}
	return Layer;
}
