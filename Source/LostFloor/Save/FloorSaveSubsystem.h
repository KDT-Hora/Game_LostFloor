// LOST FLOOR - セーブの基盤（P3-03）
// 参照仕様: LF-SAV-001（安定状態でのみ確定・重複要求の集約）、LF-SAV-002 / 003 / 005 / 011 / 014（保存項目）、
//           LF-SAV-009（保存通知）、LF-SAV-010（データバージョン）、LF-SAV-015（3 スロット・手動保存・保存禁止状態の拒否）、
//           LF-TST-014 / 031、05 Q-29（USaveGame, Saved/SaveGames/LF_Slot{1..3}.sav）
//
// ワールドごとのサブシステム。進行情報（フラグ・記録・権限・イベント履歴）の実行時の正本もここに置く。
// タイトル画面からのスロット選択とレベルをまたぐ受け渡しは P3-07 で GameInstance 側に足す。

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Save/LostFloorSaveGame.h"
#include "FloorSaveSubsystem.generated.h"

UENUM(BlueprintType)
enum class EFloorSaveResult : uint8
{
	Saved,
	/** 安定状態になるまで待つ（自動保存のみ。確定したら 1 回だけ書く） */
	Deferred,
	/** 構造変更中などの保存禁止状態（手動保存, LF-SAV-015）。ファイルは触らない */
	RejectedUnstable,
	/** 書き込み先のスロットがない */
	RejectedNoSlot,
	/** 書き込みに失敗した */
	Failed,
};

UENUM(BlueprintType)
enum class EFloorLoadResult : uint8
{
	Loaded,
	NoData,
	/** 読めない・別の型（元ファイルは触らない, LF-SAV-010） */
	Corrupt,
	/** 未知のデータバージョン（元ファイルは触らない, LF-SAV-010） */
	UnknownVersion,
};

/** スロット一覧の 1 行（タイトル画面用, LF-FLW-003） */
USTRUCT(BlueprintType)
struct LOSTFLOOR_API FFloorSlotSummary
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Save")
	int32 Slot = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Save")
	EFloorLoadResult State = EFloorLoadResult::NoData;

	UPROPERTY(BlueprintReadOnly, Category = "Save")
	FName AreaId;

	UPROPERTY(BlueprintReadOnly, Category = "Save")
	FName CheckpointId;

	UPROPERTY(BlueprintReadOnly, Category = "Save")
	FDateTime SavedAt;

	UPROPERTY(BlueprintReadOnly, Category = "Save")
	float PlaySeconds = 0.f;
};

/** ロード時の検証と復旧の結果（P3-04, LF-SAV-008 / LF-TST-015） */
USTRUCT(BlueprintType)
struct LOSTFLOOR_API FFloorLoadReport
{
	GENERATED_BODY()

	/** 不整合があり、一部の区画を開始状態へ戻した */
	UPROPERTY(BlueprintReadOnly, Category = "Save")
	bool bRecovered = false;

	/** 開始状態へ戻した区画 */
	UPROPERTY(BlueprintReadOnly, Category = "Save")
	TArray<FName> ResetZones;

	UPROPERTY(BlueprintReadOnly, Category = "Save")
	TArray<FFloorDataIssueEntry> Issues;

	/** 復旧したとき元ファイルを残した先のスロット名（LoadAndApplySlot のみ） */
	UPROPERTY(BlueprintReadOnly, Category = "Save")
	FString BackupSlotName;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnFloorSaved, int32, Slot, bool, bAuto);

UCLASS()
class LOSTFLOOR_API UFloorSaveSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static constexpr int32 NumSlots = 3;

	/** スロットのファイル名の接頭辞（LF_Slot1.sav〜）。テストは別の接頭辞を使って本番のスロットを汚さない */
	FString SlotPrefix = TEXT("LF_Slot");

	/** エリア（レベルが設定する。スロット一覧の表示用） */
	UPROPERTY(BlueprintReadWrite, Category = "Save")
	FName CurrentAreaId;

	UPROPERTY(BlueprintAssignable, Category = "Save")
	FOnFloorSaved OnSaved;

	// ---- スロット

	FString GetSlotName(int32 Slot) const;
	static bool IsValidSlot(int32 Slot) { return Slot >= 1 && Slot <= NumSlots; }

	/** 自動保存の書き込み先（1〜3, なしは 0） */
	UFUNCTION(BlueprintPure, Category = "Save")
	int32 GetActiveSlot() const { return ActiveSlot; }

	/** ニューゲーム / ロードで書き込み先を決める */
	UFUNCTION(BlueprintCallable, Category = "Save")
	void SetActiveSlot(int32 Slot);

	UFUNCTION(BlueprintCallable, Category = "Save")
	FFloorSlotSummary GetSlotSummary(int32 Slot) const;

	/** スロットを消す（ニューゲームで上書きするとき。確認は UI 側, LF-FLW-002） */
	UFUNCTION(BlueprintCallable, Category = "Save")
	bool DeleteSlot(int32 Slot);

	// ---- 進行情報（永続）

	const FFloorPersistentProgress& GetProgress() const { return Progress; }

	UFUNCTION(BlueprintPure, Category = "Save")
	bool HasFlag(FName Flag) const { return Progress.Flags.Contains(Flag); }

	/** 主要進行フラグを立て、自動保存を要求する（LF-SAV-001）。新しく立ったら true */
	UFUNCTION(BlueprintCallable, Category = "Save")
	bool SetFlag(FName Flag);

	/** 記録を取得済みにし、自動保存を要求する（LF-SAV-001 / 014）。新規なら true */
	UFUNCTION(BlueprintCallable, Category = "Save")
	bool AddRecord(FName RecordId);

	UFUNCTION(BlueprintPure, Category = "Save")
	bool IsEventCompleted(FName EventId) const { return Progress.CompletedEvents.Contains(EventId); }

	/** 1 回だけのイベントの完了を記録する（LF-SAV-005）。保存要求は呼び出し側（イベント完了時）で行う */
	void MarkEventCompleted(FName EventId) { Progress.CompletedEvents.AddUnique(EventId); }

	/** 権限を設定し、全区画の Manager に反映する */
	UFUNCTION(BlueprintCallable, Category = "Save")
	void SetAccessLevel(int32 Level);

	// ---- 保存

	/**
	 * 自動保存を要求する（チェックポイント・進行フラグ・記録取得, LF-SAV-001）。
	 * 構造変更中などは Deferred にして、安定したら 1 回だけ書く（複数の要求は集約）。
	 */
	EFloorSaveResult RequestAutoSave(FName Reason);

	/** 手動保存（整備端末, LF-SAV-015）。保存禁止状態なら RejectedUnstable で何も書かない。成功したらそのスロットが書き込み先になる */
	UFUNCTION(BlueprintCallable, Category = "Save")
	EFloorSaveResult ManualSave(int32 Slot);

	/** 保存してよい状態か: 構造変更中でない・チェックポイント復元の待ちがない（LF-SAV-001 / 015） */
	UFUNCTION(BlueprintPure, Category = "Save")
	bool IsStable() const;

	bool HasPendingAutoSave() const { return bPendingAuto; }

	/** 今の状態からセーブデータを作る（書き込みはしない） */
	ULostFloorSaveGame* CaptureSaveGame();

	/** 書き込んだ回数（テスト用） */
	int32 GetWriteCount() const { return WriteCount; }

	/** 最後に保存してからの秒数（保存通知の表示用, LF-SAV-009）。未保存なら大きな値 */
	float GetSecondsSinceLastSave() const;

	// ---- 読み込み

	/** スロットを読む。読めなければ理由を返し、元ファイルには触らない（LF-SAV-010） */
	EFloorLoadResult LoadSlot(int32 Slot, ULostFloorSaveGame*& OutSave) const;

	/**
	 * セーブデータをこのワールドへ反映する: 進行情報・探索状態・各区画のスナップショット・チェックポイントと自キャラの位置。
	 * 区画ごとに ValidateSnapshot で検証し、不整合のある区画は開始状態へ戻す（LF-SAV-008 / LF-TST-015）。セーブにない区画も開始状態。
	 * 構造変更中の区画は終わってから戻す。不整合が無ければ true
	 */
	bool ApplySaveGame(const ULostFloorSaveGame* Save, FFloorLoadReport* OutReport = nullptr);

	/**
	 * スロットを読んで反映し、そのスロットを書き込み先にする。読めない・未知の版なら何もしない（元ファイルを上書きしない, LF-SAV-010）。
	 * 不整合を復旧したときは、元ファイルを "<スロット名>_Backup" に残してから続ける。
	 */
	EFloorLoadResult LoadAndApplySlot(int32 Slot, FFloorLoadReport* OutReport = nullptr);

	// ---- ファイル形式（LF-SAV-010）
	// [識別子 "LFSV" uint32][データバージョン int32][本体の長さ int32][本体の CRC32 uint32][本体 = USaveGame の直列化]
	// 本体を直列化し直す前にヘッダ・長さ・CRC を確かめる（壊れたデータをエンジンの読み込みに渡すと停止するため）。

	static constexpr uint32 FileMagic = 0x5653464C; // "LFSV"

	/** セーブデータをファイルの中身にする（ヘッダのデータバージョンは Save->DataVersion） */
	static bool EncodeSave(ULostFloorSaveGame* Save, TArray<uint8>& OutBytes);

	/** ファイルの中身を確かめてから読む */
	static EFloorLoadResult DecodeSave(const TArray<uint8>& Bytes, ULostFloorSaveGame*& OutSave);

	// ---- UTickableWorldSubsystem
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

protected:
	EFloorSaveResult Write(int32 Slot, bool bAuto);

	FFloorPersistentProgress Progress;
	int32 ActiveSlot = 0;
	bool bPendingAuto = false;
	int32 WriteCount = 0;
	double LastSaveTime = -1.0;
	float PlaySeconds = 0.f;
};
