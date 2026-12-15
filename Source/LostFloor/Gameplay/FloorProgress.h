// LOST FLOOR - エリアの進行（目的文の連鎖・進行トリガー・記録・ヒント・導入文, P3-08）
// 参照仕様: LF-PUZ-011（ヒントは仕組みを教え、答えを出さない）、LF-PUZ-012（目的）、LF-CNT-012 / 013（記録）、
//           LF-FLW-002（導入シーケンス）、LF-SAV-001（進行フラグで自動保存）、08 AREA01 詳細設計 §2〜8
// 進行は全て「進行フラグ」（UFloorSaveSubsystem, セーブされる）で表す。目的文・チェックポイント・ヒントはフラグを見て切り替わる。
// 見た目・演出は BP で足す（GR-13）。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Gameplay/FloorInteractable.h"
#include "FloorProgress.generated.h"

class AFloorStructureEvent;
class AFloorStructureManager;
class UFloorLayoutData;

/** 目的文の 1 段（Flag が立っていれば有効。後ろの段ほど優先） */
USTRUCT(BlueprintType)
struct LOSTFLOOR_API FFloorObjectiveStep
{
	GENERATED_BODY()

	/** この段が有効になる進行フラグ。None なら最初から有効 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Objective")
	FName Flag;

	/** この段が無効になる進行フラグ（例: 予兆中だけの「待避する」）。None なら消えない */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Objective")
	FName UntilFlag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Objective")
	FText Text;
};

/** エリアの設定（1 マップに 1 つ）: エリア ID、導入文、目的文の連鎖 */
UCLASS(Blueprintable)
class LOSTFLOOR_API AFloorAreaSettings : public AActor
{
	GENERATED_BODY()

public:
	AFloorAreaSettings();

	/** セーブのエリア ID（ST: AREA_<Id>） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Area")
	FName AreaId;

	/** ニューゲームで黒背景に出す導入文（各 IntroLineSeconds 秒、スキップ可, LF-FLW-002） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Area")
	TArray<FText> IntroLines;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Area", meta = (ClampMin = "0.5"))
	float IntroLineSeconds = 3.f;

	/** 目的文の連鎖（LF-PUZ-012）。有効な段のうち最後のものを出す */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Area")
	TArray<FFloorObjectiveStep> Objectives;

	/** 今の目的文（有効な段が無ければ空） */
	FText GetCurrentObjective() const;

	static AFloorAreaSettings* Find(const UWorld* World);

protected:
	virtual void BeginPlay() override;
};

/** 指定のモジュールに入ったら進行フラグを立てる（到達・エリアクリア, 08 §4 / §7） */
UCLASS(Blueprintable)
class LOSTFLOOR_API AFloorProgressTrigger : public AActor
{
	GENERATED_BODY()

public:
	AFloorProgressTrigger();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Progress")
	FName ZoneId;

	/** 入ったら発生するモジュール */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Progress")
	FName ModuleId;

	/** このフラグが立つまで発生しない。None なら常に */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Progress")
	FName RequiredFlag;

	/** 立てる進行フラグ（自動保存される, LF-SAV-001） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Progress")
	FName SetFlag;

	/** 発生したときに出す文（String Table） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Progress")
	FText Message;

	virtual void Tick(float DeltaSeconds) override;

protected:
	TWeakObjectPtr<AFloorStructureManager> CachedManager;
};

/** 記録（ログ）。調べると収集記録に入り、本文を出す（LF-CNT-012 / 013） */
UCLASS(Blueprintable)
class LOSTFLOOR_API AFloorRecordPickup : public AFloorInteractable
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Record")
	FName RecordId;

	/** 本文（String Table） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Record")
	FText RecordText;

	virtual FText Interact(APlayerController* Controller) override;
	/** 構造変更中でも読める */
	virtual bool CanInteract(const APawn* Pawn) const override;
};

UENUM(BlueprintType)
enum class EFloorHintCondition : uint8
{
	/** 区画にいる時間が Seconds を超えた（bRequireUnscanned なら区画のどこもスキャンしていないときだけ数える） */
	TimeInZone,
	/** ModuleId に入った */
	EnterModule,
	/** 区画で Layout（LayoutIds のどれか。空なら全て）が Count 回適用された */
	LayoutApplied,
	/** Event の延期・保留が Seconds 続いた */
	EventDeferred,
	/** AfterHint が出てから Seconds たった */
	AfterHint,
	/** Flag が立ってから Seconds たった */
	AfterFlag,
};

/**
 * ヒント（LF-PUZ-011: 仕組みを教え、答えは出さない）。条件を満たしたら 1 回だけメッセージで出す。
 * SolvedFlag が立っていれば出さない（解けた後に出さない）。
 */
UCLASS(Blueprintable)
class LOSTFLOOR_API AFloorHint : public AActor
{
	GENERATED_BODY()

public:
	AFloorHint();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hint")
	FName ZoneId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hint")
	EFloorHintCondition Condition = EFloorHintCondition::TimeInZone;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hint")
	float Seconds = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hint")
	bool bRequireUnscanned = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hint")
	TArray<FName> ModuleIds;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hint")
	TArray<FName> LayoutIds;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hint")
	int32 Count = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hint")
	TObjectPtr<AFloorStructureEvent> Event;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hint")
	TObjectPtr<AFloorHint> AfterHint;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hint")
	FName Flag;

	/** 立っていたら出さない（解決済み） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hint")
	FName SolvedFlag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hint")
	FText Text;

	bool WasShown() const { return bShown; }
	float GetShownAt() const { return ShownAt; }

	/** 主条件に加えて、区画で Layout（LayoutIds）が Count 回適用されたときにも出す（OR。例: 「120 秒、または 4 回実行」） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hint")
	bool bAlsoOnLayoutCount = false;

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void HandleLayoutApplied(const UFloorLayoutData* Layout);

	bool IsConditionMet() const;
	void Show();

	AFloorStructureManager* GetManager() const;

	bool bShown = false;
	float ShownAt = 0.f;
	float Elapsed = 0.f;
	int32 AppliedCount = 0;
	mutable TWeakObjectPtr<AFloorStructureManager> CachedManager;
};
