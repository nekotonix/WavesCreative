#pragma once
#include <cstdint>
#include "../core/xocore.h"
#include <filesystem>
#include "curlik.h"
#include "base64.h"
#include "entity.h"
#include <iostream>
#include "gameloopwork.h"
#include <atomic>


namespace micro {
	inline std::atomic<bool> g_SyncCompleted{ false };

	inline xocore::tReadScene* ReadSceneOrig;
	__int64 CustomReadScene(__int64 a1, __int64 a2, __m128* a3);

	inline xocore::tReadLua* ExecLuaOrig;
	bool CustomExecLua(__int64 a1, poebota_c* a2, char a3);

	inline xocore::tSpawnBot* SpawnBotOrig;
	long long CustomSpawnBot(uintptr_t* classptr, int playerscount, char isUnkn);
	void SpawnBots(int count);

	//inline xocore::tGetLocalize* LocalizeOrig;
	//const char8_t* CustomLocalize(poebota_c* a1);
	inline xocore::tGetLocalizeNames* LocalizeSecondOrig;
	__int64 CustomLocalizeSecond(__int64 a1, poebota_c* a2);

	inline const char* myServerLink;
	inline bool luamodenabled;
	inline std::string luamodLink;
	inline std::string knowledgeLink;

	inline std::string decalsLuaPath;

	void ReplaceProtoKey(char* key);
	void ReplaceRakKey(char* publicKey, char* privateKey);

	int ScriptWriteFile(lua_State* lua);
	int ScriptDeleteFile(lua_State* lua);

	void AddLocalization(const std::string& orig, const std::string& translation);
	void RemoveLocalization(const std::string& orig);
	int __fastcall ScriptAddLocalization(lua_State* Ls);
	int __fastcall ScriptRemoveLocalization(lua_State* Ls);
	int __fastcall ScriptDebugBreak(lua_State* Ls);

	inline std::string tempPropsPath;
}