// LOST FLOOR - 構造マップの描画（Slate の立体投影, 05 Q-23）
// 参照仕様: LF-UI-002/004/005/007/013/014
// 表示モデル（FFloorMapViewScene）とカメラを受け取って描くだけ。状態は持たない。

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"
#include "Gameplay/FloorMapView.h"

class LOSTFLOOR_API SFloorStructureMap : public SLeafWidget
{
public:
	DECLARE_DELEGATE_RetVal(const FFloorMapViewScene*, FGetScene);
	DECLARE_DELEGATE_RetVal(const FFloorMapCamera*, FGetCamera);

	SLATE_BEGIN_ARGS(SFloorStructureMap) : _ShowLegend(true) {}
		SLATE_EVENT(FGetScene, Scene)
		SLATE_EVENT(FGetCamera, Camera)
		SLATE_ARGUMENT(bool, ShowLegend)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(640.f, 480.f); }

private:
	FGetScene GetScene;
	FGetCamera GetCamera;
	bool bShowLegend = true;
};
