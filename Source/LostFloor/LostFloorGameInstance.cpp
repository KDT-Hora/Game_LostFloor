// LOST FLOOR - ゲームインスタンス（P3-07）

#include "LostFloorGameInstance.h"

int32 ULostFloorGameInstance::ConsumePendingLoad()
{
	const int32 Slot = PendingLoadSlot;
	PendingLoadSlot = INDEX_NONE;
	if (Slot != INDEX_NONE)
	{
		bBootHandled = true;
		bTitleOnNextWorld = false;
	}
	return Slot;
}

bool ULostFloorGameInstance::ConsumeTitleRequest(bool bOnBoot)
{
	if (bTitleOnNextWorld)
	{
		bTitleOnNextWorld = false;
		bBootHandled = true;
		return true;
	}
	if (!bBootHandled)
	{
		bBootHandled = true;
		return bOnBoot;
	}
	return false;
}
