// LOST FLOOR - テストマップと Layout アセットを生成するコマンドレット（T14, LF-DEV-010）

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "FloorBuildTestMapsCommandlet.generated.h"

/** -run=FloorBuildTestMaps */
UCLASS()
class UFloorBuildTestMapsCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	virtual int32 Main(const FString& Params) override;
};
