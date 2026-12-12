// LOST FLOOR - 表示文言の参照（String Table, LF-REL-004）
// 文言は Content/Data/StringTables/ST_UI.csv に置き、C++ にはキーだけを書く。

#pragma once

#include "CoreMinimal.h"

namespace FloorText
{
	/** String Table のID */
	inline const FName TableId(TEXT("ST_UI"));

	/** ST_UI のキーから文言を引く */
	inline FText Get(const TCHAR* Key)
	{
		return FText::FromStringTable(TableId, Key);
	}

	inline FText Get(const FString& Key)
	{
		return FText::FromStringTable(TableId, Key);
	}

	/** <Prefix><列挙子名> のキー（例: REASON_PlayerOccupied） */
	template <typename TEnum>
	FText ForEnum(const TCHAR* Prefix, TEnum Value)
	{
		return Get(FString(Prefix) + StaticEnum<TEnum>()->GetNameStringByValue((int64)Value));
	}
}

#include "Internationalization/StringTableRegistry.h"
#include "Internationalization/StringTableCore.h"

namespace FloorText
{
	/** キーがあれば文言、なければ Fallback（ID をそのまま出す等） */
	inline FText GetOr(const FString& Key, const FText& Fallback)
	{
		FStringTableConstPtr Table = FStringTableRegistry::Get().FindStringTable(TableId);
		FString Source;
		if (Table.IsValid() && Table->GetSourceString(FTextKey(Key), Source))
		{
			return FText::FromStringTable(TableId, Key);
		}
		return Fallback;
	}

	/** モジュール表示名（MODULE_<ModuleId>） */
	inline FText ForModule(FName ModuleId)
	{
		return GetOr(TEXT("MODULE_") + ModuleId.ToString(), FText::FromName(ModuleId));
	}
}
