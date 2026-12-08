// LOST FLOOR - 接続口コンポーネント

#include "Structure/FloorConnectorComponent.h"

UFloorConnectorComponent::UFloorConnectorComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

bool UFloorConnectorComponent::IsPhysicallyCompatibleWith(const UFloorConnectorComponent* Other, float PositionTolerance, float HeightTolerance) const
{
	if (!Other || Other == this || Other->GetOwner() == GetOwner())
	{
		return false;
	}

	// 種別・寸法 (LF-CON-004)
	if (ConnectorType != Other->ConnectorType || !OpeningSize.Equals(Other->OpeningSize, 1.f))
	{
		return false;
	}

	const FVector A = GetComponentLocation();
	const FVector B = Other->GetComponentLocation();

	// 高さ一致 (LF-CON-003)
	if (FMath::Abs(A.Z - B.Z) > HeightTolerance)
	{
		return false;
	}

	// 水平位置一致 (LF-CON-001)
	if (FVector::Dist2D(A, B) > PositionTolerance)
	{
		return false;
	}

	// 法線が向き合う (LF-CON-002)
	constexpr float FacingThreshold = -0.99f;
	return FVector::DotProduct(GetWorldNormal(), Other->GetWorldNormal()) <= FacingThreshold;
}
