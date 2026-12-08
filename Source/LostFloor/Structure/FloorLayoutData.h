// LOST FLOOR - 構造パターン (Layout Data)
// 参照仕様: LF-TEC-005 / LF-TEC-019 / 07_構造パターン

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Structure/FloorTypes.h"
#include "FloorLayoutData.generated.h"

/**
 * 事前設計された構造パターン。完全ランダム生成は行わない (GR-01)。
 * LayoutId は <ZoneId>_<パターン名>、アセット名は DA_Layout_<ZoneId>_<P番号> とする。
 */
UCLASS(BlueprintType)
class LOSTFLOOR_API UFloorLayoutData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** 内部ID (LF-LAY-002) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layout")
	FName LayoutId;

	/** 対象パズル区画 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layout")
	FName ZoneId;

	/** プレイヤー向け表示名 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layout")
	FText DisplayName;

	/** 各モジュールの目標配置。区画内の全移動モジュールを絶対配置で記載する（決定書 §5） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layout")
	TArray<FFloorModulePlacement> Placements;

	/** 到達性検証の目的地モジュールID (LF-CON-008) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layout|Validation")
	TArray<FName> RequiredDestinations;

	/** 電力未復旧など、意図的に到達不可としてよい目的地 (GR-08) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layout|Validation")
	TArray<FName> ExpectedBlockedDestinations;

	/** 意図的な孤立を許可するモジュールID（理由はコメント必須, LF-CON-012） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layout|Validation")
	TMap<FName, FString> AllowedIsolatedModules;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override
	{
		return FPrimaryAssetId(TEXT("FloorLayout"), GetFName());
	}
};
