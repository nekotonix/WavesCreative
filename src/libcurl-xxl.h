#pragma once
#include <windows.h>
#include <iostream>
#include <string>
#include <unordered_map>
#include "defines.h"

#define ENSURE_INIT() if (!hCurlDll) { InitProxy(); }

void InitProxy();
inline HMODULE hOrigDll = nullptr;
inline std::string CustomAuthUrl = "http://127.0.0.1:9001/";
inline std::string CustomServerListUrl = "http://127.0.0.1:9001/serverlist";
inline std::string CustomNewsUrl = "http://127.0.0.1:9001/menu_news";
