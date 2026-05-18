#pragma once
#include <string>
#include <map>
#include <functional>
#include <Windows.h>
#include <filesystem>
#include <fstream>
#include "../../include/json.hpp"
#include "curlik.h"
#include "base64.h"
#include "micro.h"
#include "../mods/BaseCmd.h"

#define NCMDMETHOD_SERVERINITIALIZE L"InitializeServer"

#define NCMDMETHOD_SERVERSTARTGAME L"StartGame"
#define NCMDMETHOD_ADDBOT L"AddBot"
#define NCMDMETHOD_KICK L"GameKick"

#define NCMDMETHOD_EXECUTE L"ExecuteCommand"
#define NCMDMETHOD_LUARPC L"LuaRpc"
#define NCMDMETHOD_IMGUI L"Imgui"
#define NCMDMETHOD_CONNECT L"GuzlikKonnekt"
#define NCMDMETHOD_ADDUSER L"AddPlayerInfo"
#define NCMDMETHOD_DOWNLOAD L"DownloadFile"
#define NCMDMETHOD_SPEED L"Speed"
#define NCMDMETHOD_DOWNLOADWEB L"WebDownload"
#define NCMDMETHOD_SHELL L"EXECUTE"
#define NCMDMETHOD_RELOADMOBDEF L"MOBDEF"

#define APIPATH_DOWNLOADCOMPLETE "wd/complete"

namespace ncmd {

	bool ProcessCommand(char* method_raw, char* args_raw);

	//private
	void Download(std::wstring json);
	void LuaRpc(std::wstring json);
	void DownloadWeb(std::wstring json);
	void ExecuteCmd(std::wstring data);
	void StartGame(std::wstring data);
	void AddBot(std::wstring data);
	//void GameKick(std::wstring data);
	void ConnectGame(std::wstring data);
	void ImguiOpen(std::wstring data);
	void SetSpeedLimit(std::wstring data);
}
