// LOST FLOOR - 画面遷移（簡易, P3-07）
// 参照仕様: LF-FLW-001（タイトル）、002（ニューゲーム・上書き確認）、003（コンティニュー・ロード・破損の警告）、
//           004（ポーズメニュー）、005（ポーズ中の世界停止）、011（ロード表示）、013（初回だけの操作ガイド）、LF-SAV-013（緊急復帰の確認）
// 05 Q-20: C++ の Slate 基底。見た目は bShowDefaultWidget=false + UMG で差し替えられる。05 Q-33: タイトルは専用マップを作らず、
// 起動直後のワールドを止めた上に重ねる。
//
// 世界の停止はこのコンポーネントがまとめて行う（停止理由の集合: Title / Pause / Map / Loading ...）。
// 停止中は構造移動・自動変更のタイマー・安全時間・プレイ時間が進まない（各 Actor / Component は bTickEvenWhenPaused=false）。

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Save/FloorSaveSubsystem.h"
#include "FloorScreenFlowComponent.generated.h"

class SWidget;
class UFloorSaveSubsystem;

UENUM(BlueprintType)
enum class EFloorScreen : uint8
{
	/** ゲーム中（画面なし） */
	None,
	Title,
	SlotSelect,
	Confirm,
	Loading,
	Pause,
	/** 操作ガイドの再確認（LF-FLW-013） */
	Guides,
	/** ニューゲームの導入文（黒背景, LF-FLW-002）。決定・戻るで飛ばせる */
	Intro,
};

UENUM(BlueprintType)
enum class EFloorScreenAction : uint8
{
	NewGame,
	Continue,
	Load,
	Quit,
	/** スロットを選ぶ（Param = スロット番号） */
	Slot,
	Back,
	Resume,
	OpenMap,
	Guides,
	EmergencyReturn,
	ReturnToTitle,
	Yes,
	No,
	/** ガイドを表示する（Param = ガイドの番号） */
	ShowGuide,
};

USTRUCT(BlueprintType)
struct LOSTFLOOR_API FFloorScreenItem
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Screen")
	EFloorScreenAction Action = EFloorScreenAction::Back;

	UPROPERTY(BlueprintReadOnly, Category = "Screen")
	int32 Param = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "Screen")
	FText Label;

	UPROPERTY(BlueprintReadOnly, Category = "Screen")
	bool bEnabled = true;
};

UCLASS(ClassGroup = (LostFloor), meta = (BlueprintSpawnableComponent))
class LOSTFLOOR_API UFloorScreenFlowComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UFloorScreenFlowComponent();

	/** 既定の Slate 画面を出す（Q-20: UMG に差し替えるなら false） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen")
	bool bShowDefaultWidget = true;

	/** 起動直後のワールドでタイトルを出す（スタンドアロン・パッケージ） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen")
	bool bShowTitleOnBoot = true;

	/** エディタのプレイ（PIE）でもタイトルを出す。既定は出さずにすぐ遊べるようにする */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen")
	bool bShowTitleInPIE = false;

	/** ロード表示の最短秒数（LF-FLW-011）。この間は世界を止めたまま */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen", meta = (ClampMin = "0"))
	float MinLoadingSeconds = 1.2f;

	/** 操作ガイドを出す秒数（ゲーム時間。ポーズ中は減らない） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen|Guide", meta = (ClampMin = "1"))
	float GuideSeconds = 8.f;

	/** 既読ガイドを記録する設定ファイルのセクション（GameUserSettings.ini）。テストでは別の名前にする */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Screen|Guide")
	FString GuideConfigSection = TEXT("LostFloor.Guides");

	// ---- 世界の停止（LF-FLW-005）

	/** 停止理由を足す。理由が 1 つでもあれば世界を止める */
	void AddPauseReason(FName Reason);
	void RemovePauseReason(FName Reason);
	bool HasPauseReason(FName Reason) const { return PauseReasons.Contains(Reason); }
	bool IsWorldPaused() const;

	/**
	 * ゲームの操作（ジャンプ・スキャン等）を止めるか（K-09）: 画面（タイトル・ポーズ等）・構造マップ・端末メニューのどれかが開いている、
	 * または世界が止まっている。移動・視点は各画面が SetIgnoreMoveInput / 停止で止める
	 */
	static bool IsGameplayInputBlocked(const AController* Controller);

	// ---- 画面

	UFUNCTION(BlueprintPure, Category = "Screen")
	EFloorScreen GetScreen() const { return Screen; }

	/** タイトル・スロット選択・確認・ロード中（ゲームの操作を受け付けない画面） */
	bool IsFrontEndOpen() const;

	UFUNCTION(BlueprintPure, Category = "Screen")
	int32 GetSelection() const { return Selection; }

	/** 今の画面の項目 */
	UFUNCTION(BlueprintCallable, Category = "Screen")
	TArray<FFloorScreenItem> GetItems() const;

	/** 今の画面の見出しと説明（確認文・破損の警告など） */
	FText GetHeaderText() const;
	FText GetBodyText() const;
	/** 既定 Slate 用: 見出し・説明・項目（選択中に印）をまとめた文 */
	FText GetScreenText() const;
	/** ロード表示: エリア名と短いヒント（LF-FLW-011） */
	FText GetLoadingText() const;

	UFUNCTION(BlueprintCallable, Category = "Screen")
	void ShowTitle();

	/** ポーズメニューを開く（ゲーム中のみ）。開いたら true */
	UFUNCTION(BlueprintCallable, Category = "Screen")
	bool OpenPauseMenu();

	/** 再開（ポーズメニューを閉じる） */
	UFUNCTION(BlueprintCallable, Category = "Screen")
	void Resume();

	UFUNCTION(BlueprintCallable, Category = "Screen")
	void MoveSelection(int32 Delta);

	/** 選択中の項目を実行する */
	UFUNCTION(BlueprintCallable, Category = "Screen")
	void Confirm();

	/** 戻る（確認なら「いいえ」、ポーズなら再開） */
	UFUNCTION(BlueprintCallable, Category = "Screen")
	void Back();

	/** 指定の動作の項目を選ぶ（テスト・UMG 用）。見つかれば true */
	bool SelectAction(EFloorScreenAction Action, int32 Param = INDEX_NONE);

	// ---- 開始・ロード（LF-FLW-002 / 003）

	/** ニューゲーム: スロットを空にして書き込み先にし、ゲームを始める（上書きの確認は Confirm で済ませておく） */
	bool StartNewGame(int32 Slot);

	/** スロットを読み込む。セーブのマップが今と違えば、受け渡してそのマップを開く */
	bool LoadSlot(int32 Slot);

	/** コンティニューの対象（読めるスロットのうち最後に保存したもの）。無ければ INDEX_NONE */
	int32 FindContinueSlot() const;

	/** タイトルへ戻る（未保存の進行は確認済みとして扱う）。ワールドを開き直してタイトルを出す */
	void ReturnToTitle();

	// ---- 操作ガイド（LF-FLW-013）

	/** ガイドの一覧（ST のキー GUIDE_<Id>_Title / GUIDE_<Id>_Body） */
	static const TArray<FName>& GetGuideIds();

	/** 初回だけ出す（bForce なら既読でも出す）。出したら true */
	UFUNCTION(BlueprintCallable, Category = "Screen|Guide")
	bool ShowGuide(FName GuideId, bool bForce = false);

	UFUNCTION(BlueprintPure, Category = "Screen|Guide")
	bool HasSeenGuide(FName GuideId) const;

	/** 既読を消す（テスト・設定用） */
	void ResetGuides();

	FName GetActiveGuide() const { return ActiveGuide; }
	FText GetGuideText() const;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	enum class EConfirmKind : uint8 { None, OverwriteSlot, EmergencyReturn, ReturnToTitle };

	void SetScreen(EFloorScreen NewScreen, int32 InitialSelection = 0);
	void RefreshSlots();
	/** ゲームを始める（画面を閉じ、世界を動かし、最初のガイドを出す） */
	void BeginGameplay();
	void ExecuteConfirmed();
	void HandleInput();
	void UpdateGuides(float DeltaTime);
	void ApplyPause();
	UFloorSaveSubsystem* GetSave() const;

	EFloorScreen Screen = EFloorScreen::None;
	int32 Selection = 0;
	bool bSlotSelectForNewGame = true;
	EConfirmKind ConfirmKind = EConfirmKind::None;
	int32 ConfirmSlot = INDEX_NONE;
	EFloorScreen ConfirmReturnScreen = EFloorScreen::None;
	int32 ConfirmReturnSelection = 0;
	TArray<FFloorSlotSummary> Slots;
	FText Notice;

	int32 IntroIndex = 0;
	float IntroRemaining = 0.f;
	/** 導入文を飛ばす・終える */
	void FinishIntro();

	float LoadingRemaining = 0.f;
	FName LoadingAreaId;

	TSet<FName> PauseReasons;
	bool bAppliedPause = false;

	FName ActiveGuide;
	float GuideRemaining = 0.f;
	TArray<FName> GuideQueue;
	bool bGameplayStarted = false;
	/** 前のフレームでマップ・端末メニューが開いていた（同じキーで閉じたときにポーズを開かない） */
	bool bOtherUiOpenLastFrame = false;

	TSharedPtr<SWidget> Widget;
};
