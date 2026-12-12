// Copyright Epic Games, Inc. All Rights Reserved.

#include "LostFloor.h"
#include "Modules/ModuleManager.h"
#include "Internationalization/StringTableRegistry.h"

/** ゲームモジュール。起動時に UI 文言の String Table（CSV）を登録する (LF-REL-004) */
class FLostFloorModule : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override
	{
		FDefaultGameModuleImpl::StartupModule();
		// Content/Data/StringTables/ST_UI.csv。パッケージには DefaultGame.ini の DirectoriesToAlwaysStageAsUFS で含める
		LOCTABLE_FROMFILE_GAME("ST_UI", "ST_UI", "Data/StringTables/ST_UI.csv");
	}
};

IMPLEMENT_PRIMARY_GAME_MODULE( FLostFloorModule, LostFloor, "LostFloor" );

DEFINE_LOG_CATEGORY(LogLostFloor)
