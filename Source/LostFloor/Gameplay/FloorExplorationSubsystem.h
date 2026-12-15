// LOST FLOOR - 探索状態（未発見 / 進入済み / スキャン済み）
// 参照仕様: LF-UI-003（進入で発見済み、詳細はスキャン後）、LF-SCN-001（調査済み情報だけをマップに反映）
// 進入済みとスキャン済みは別々の状態として持つ。パズル初期化では消えない（永続収集と同じ扱い, REV-017）。

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "FloorExplorationSubsystem.generated.h"

/** モジュールの探索状態 */
USTRUCT(BlueprintType)
struct FFloorModuleDiscovery
{
	GENERATED_BODY()

	/** モジュール内へ入った（LF-UI-003） */
	UPROPERTY(BlueprintReadOnly, Category = "Exploration")
	bool bEntered = false;

	/** スキャンで詳細を取得した（LF-SCN-001） */
	UPROPERTY(BlueprintReadOnly, Category = "Exploration")
	bool bScanned = false;

	bool IsDiscovered() const { return bEntered || bScanned; }
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnFloorDiscoveryChanged, FName, ModuleId, FFloorModuleDiscovery, Discovery);

UCLASS()
class LOSTFLOOR_API UFloorExplorationSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category = "Exploration")
	FFloorModuleDiscovery GetDiscovery(FName ModuleId) const;

	/** 進入済みにする。状態が変わったら true */
	UFUNCTION(BlueprintCallable, Category = "Exploration")
	bool MarkEntered(FName ModuleId);

	/** スキャン済みにする。状態が変わったら true */
	UFUNCTION(BlueprintCallable, Category = "Exploration")
	bool MarkScanned(FName ModuleId);

	/** 全部忘れる（ニューゲーム・テスト用） */
	UFUNCTION(BlueprintCallable, Category = "Exploration")
	void ResetAll();

	const TMap<FName, FFloorModuleDiscovery>& GetAll() const { return Discoveries; }

	/** セーブから戻す（P3-03）。通知は出さない */
	void RestoreAll(const TMap<FName, FFloorModuleDiscovery>& InDiscoveries) { Discoveries = InDiscoveries; }

	UPROPERTY(BlueprintAssignable, Category = "Exploration")
	FOnFloorDiscoveryChanged OnDiscoveryChanged;

private:
	TMap<FName, FFloorModuleDiscovery> Discoveries;
};
