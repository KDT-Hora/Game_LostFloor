// LOST FLOOR - 構造解析装置（スキャン）と進入判定（Phase 2 / P2-03）
// 参照仕様: LF-SCN-001〜004, LF-UI-003、05_仕様確認事項 Q-22（範囲パルス方式）
// PlayerController に付ける。入力 F（パッド Y）で ScanDuration 秒かけてスキャンし、その間は移動速度を落とす。

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Structure/FloorTypes.h"
#include "FloorScannerComponent.generated.h"

class AFloorStructureManager;
class UInputAction;
class UInputMappingContext;

/** スキャンで分かる接続口の情報（LF-SCN-004） */
USTRUCT(BlueprintType)
struct FFloorScannedConnector
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Scan")
	FName ConnectorId;

	UPROPERTY(BlueprintReadOnly, Category = "Scan")
	EFloorLinkState State = EFloorLinkState::Disconnected;

	UPROPERTY(BlueprintReadOnly, Category = "Scan")
	FName PartnerModule;
};

/** スキャンで分かるモジュールの情報（LF-SCN-003: ID・用途・接続口・稼働状態・移動可否） */
USTRUCT(BlueprintType)
struct FFloorModuleScanInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Scan")
	FName ModuleId;

	UPROPERTY(BlueprintReadOnly, Category = "Scan")
	FText Purpose;

	UPROPERTY(BlueprintReadOnly, Category = "Scan")
	bool bMovable = false;

	UPROPERTY(BlueprintReadOnly, Category = "Scan")
	bool bAnchored = false;

	/** 電力ノードの数と給電中の数（0 なら電力設備なし） */
	UPROPERTY(BlueprintReadOnly, Category = "Scan")
	int32 PowerNodes = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Scan")
	int32 PoweredNodes = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Scan")
	TArray<FFloorScannedConnector> Connectors;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnFloorScanCompleted, const TArray<FName>&, ScannedModules);

UCLASS(ClassGroup = (LostFloor), meta = (BlueprintSpawnableComponent))
class LOSTFLOOR_API UFloorScannerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UFloorScannerComponent();

	/** スキャンにかかる秒数（LF-SCN-002: 使用中は減速） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scan", meta = (ClampMin = "0"))
	float ScanDuration = 1.f;

	/** スキャン中の移動速度倍率 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scan", meta = (ClampMin = "0", ClampMax = "1"))
	float ScanSpeedMultiplier = 0.5f;

	/** スキャン範囲 cm（モジュール中心までの距離） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scan", meta = (ClampMin = "0"))
	float ScanRadius = 1000.f;

	/** 結果パネルの表示秒数 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scan", meta = (ClampMin = "0"))
	float ResultDisplayTime = 8.f;

	UPROPERTY(BlueprintAssignable, Category = "Scan")
	FOnFloorScanCompleted OnScanCompleted;

	void SetupInput(UInputComponent* InputComponent);

	/** スキャンを始める。構造変更中・スキャン中は false */
	UFUNCTION(BlueprintCallable, Category = "Scan")
	bool StartScan();

	/** 待たずにスキャンを確定する（テスト・デバッグ用）。スキャン済みにしたモジュールを返す */
	TArray<FName> CompleteScanNow();

	UFUNCTION(BlueprintPure, Category = "Scan")
	bool IsScanning() const { return ScanRemaining > 0.f; }

	/** 0〜1 */
	float GetScanProgress() const { return ScanDuration > 0.f ? 1.f - ScanRemaining / ScanDuration : 1.f; }

	/** 今の位置でスキャンしたら対象になるモジュール（範囲内 ∧ 今いるモジュール自身かそれと物理接続している, Q-22） */
	TArray<FName> FindScanTargets() const;

	/** モジュールのスキャン情報（今の状態, LF-SCN-003/004） */
	FFloorModuleScanInfo DescribeModule(FName ModuleId) const;

	/** 直近のスキャン結果（表示中のみ） */
	const TArray<FName>& GetLastScanned() const { return LastScanned; }
	bool IsShowingResult() const { return ResultRemaining > 0.f && LastScanned.Num() > 0; }

	/** 結果パネルの文言 */
	FText GetResultText() const;

	/** プレイヤーが今いるモジュールを進入済みにする（毎フレーム, LF-UI-003） */
	void UpdateEntered();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** モジュールの所属 Manager */
	AFloorStructureManager* FindManagerOf(FName ModuleId) const;
	/** プレイヤーが今いるモジュールとその Manager */
	FName GetCurrentModule(AFloorStructureManager*& OutManager) const;
	void SetSlowdown(bool bOn);

	float ScanRemaining = 0.f;
	float ResultRemaining = 0.f;
	TArray<FName> LastScanned;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> MappingContext;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ScanAction;
};
