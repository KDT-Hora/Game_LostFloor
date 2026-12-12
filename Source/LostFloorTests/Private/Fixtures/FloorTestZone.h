// LOST FLOOR - 自動テスト用のワールドと初期パズル A01P01 の組み立て
// 配置は 03_初期パズル詳細設計 §2〜§4 と同じ。座標は決定書 §6。

#pragma once

#include "CoreMinimal.h"

class UWorld;
class AFloorStructureManager;
class AFloorModule;
class AFloorDoor;
class UFloorLayoutData;
class UFloorConnectorComponent;
class UFloorPowerNodeComponent;
enum class EFloorPowerNodeType : uint8;

/** テスト用の一時ゲームワールド（GameMode なし。生成した Actor は即 BeginPlay される） */
class FFloorTestWorld
{
public:
	FFloorTestWorld();
	~FFloorTestWorld();

	UWorld* Get() const { return World; }

	/** Seconds 秒ぶん Step 刻みで Tick する */
	void Tick(float Seconds, float Step = 1.f / 30.f);

	/** Condition が true になるまで最大 MaxSeconds Tick する。成立したら true */
	bool TickUntil(TFunctionRef<bool()> Condition, float MaxSeconds = 10.f, float Step = 1.f / 30.f);

private:
	UWorld* World = nullptr;
	uint64 CachedFrameCounter = 0;
};

/** 初期パズル A01P01 一式 */
struct FFloorA01P01Zone
{
	AFloorStructureManager* Manager = nullptr;
	AFloorModule* A = nullptr;
	AFloorModule* B = nullptr;
	AFloorModule* C = nullptr;
	AFloorModule* D = nullptr;
	AFloorDoor* DoorCD = nullptr;
	UFloorLayoutData* P0 = nullptr;
	UFloorLayoutData* P1 = nullptr;
	UFloorLayoutData* P2 = nullptr;

	/** 区画を生成する。プレイヤー位置は PLAYER_START (−100,0,0) に置いた扱い */
	static FFloorA01P01Zone Spawn(UWorld* World);

	static const FName ZoneId;
	static const FName IdA, IdB, IdC, IdD;
};

/** テスト用の部品生成 */
namespace FloorTestBuild
{
	AFloorModule* SpawnModule(UWorld* World, FName ZoneId, FName ModuleId, const FIntVector& Slot, bool bMovable, TArray<FIntVector> AllowedSlots = {});
	UFloorConnectorComponent* AddConnector(AFloorModule* Module, FName ConnectorId, const FVector& LocalLocation, float LocalYaw);
	UFloorPowerNodeComponent* AddPowerNode(AActor* Owner, FName NodeId, EFloorPowerNodeType Type, bool bInitiallyOn, TArray<FName> Links, FName BoundConnectorId = NAME_None);
	UFloorLayoutData* MakeLayout(FName LayoutId, FName ZoneId, TArray<TPair<FName, FIntVector>> Targets,
		TArray<FName> Required = {}, TArray<FName> ExpectedBlocked = {}, TArray<FName> AllowedIsolated = {});
}
