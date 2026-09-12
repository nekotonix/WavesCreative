#pragma once
#include <Windows.h>
#include <cstdint>
#include <cstring>
#include <thread>
#include <vector>

#include <string>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <random>
#include <cctype>

#include "stickers.h"

#include "../core/xocore.h"
#include "../../include/json.hpp"

#include <mutex>
#include <atomic>

#include "../defines.h"

#define MAX_PATH_LEN 268

using json = nlohmann::json;
namespace fs = std::filesystem;

using namespace xocore;

namespace memoryCtrl {
	inline xocore::tMemoryDeallocate* origDeallocatorCustom;
	inline xocore::tMemoryDeallocateFallback* origDeallocatorFallback;

	inline tGetFileData* origGetFileData;
	inline tGetFileList* origGetFileList;
	
	inline tReadFile* origReadFile;
	inline tReadAsset* origReadAsset;

	inline const char* cinematicsPath;
	inline const char* movementsPath;
	inline const char* cameraAnimationsPath;
	inline const char* envPresetsPath;
	inline const char* envAvailablePath;
	inline std::string decalsConfigPath;
	inline std::string decalsLuaPath;
	inline std::string decalsPath;
	inline std::string decalsCachePath;
	inline std::string OverwriteLevelPath;
	inline std::string layoutsPath;

	inline std::string temporalImagePathTfh;
	inline std::string temporalImagePathTfd;
	inline std::string invisibleImagePathTfh;
	inline std::string invisibleImagePathTfd;
	inline std::string invisibleMdfPath;

	inline std::mutex g_myFreeSMutex;
	inline std::vector<uintptr_t> MyFreeS;

	__int64* FakeFileData(poebota* path_data, __int64* optional_buffer);

	__int64* FakeFileList(poebotaRes* result, poebota* input, int limit);

	__int64* FakeReadFile(__int64* a1, poebota* a2, __int64 a3, unsigned int a4);
	
	__int64* FakeReadAsset(__int64* a1, hyestr_noconst* a2, int a3, int a4);

	//char FakeDeallocator(__int64 a1, void* block);
	//__int64* FakeDeallocatorFeature(void* block);

	char __fastcall FakeDeallocatorCustom(unsigned __int64 block);
	void __fastcall FakeDeallocatorFallback(__int64 block);

	void ProcessPngFiles(std::vector<std::pair<std::string, std::string>> files_to_convert, std::filesystem::path hash_cache_path, json hash_cache);
	void ProcessPngFilesThread();
}