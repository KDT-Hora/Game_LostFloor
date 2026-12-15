// LOST FLOOR - ゲームインスタンス（ワールドをまたぐ画面遷移の受け渡し, P3-07）
// 参照仕様: LF-FLW-001（タイトル）、LF-FLW-003（別マップのセーブを読むときの受け渡し）、LF-FLW-004（タイトルへ戻る）

#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "LostFloorGameInstance.generated.h"

UCLASS()
class LOSTFLOOR_API ULostFloorGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	/** 次に始まるワールドでタイトルを出す（ポーズメニューの「タイトルへ戻る」） */
	void RequestTitleOnNextWorld() { bTitleOnNextWorld = true; }

	/** 次に始まるワールドでこのスロットを読み込む（セーブのマップが今のマップと違うとき） */
	void RequestLoadOnNextWorld(int32 Slot) { PendingLoadSlot = Slot; }

	/** 受け渡されたロードを取り出す。無ければ INDEX_NONE */
	int32 ConsumePendingLoad();

	/**
	 * このワールドでタイトルを出すか。起動直後の最初のワールドは bOnBoot、以後は要求があったときだけ。
	 * 一度取り出したら要求は消える
	 */
	bool ConsumeTitleRequest(bool bOnBoot);

private:
	bool bBootHandled = false;
	bool bTitleOnNextWorld = false;
	int32 PendingLoadSlot = INDEX_NONE;
};
