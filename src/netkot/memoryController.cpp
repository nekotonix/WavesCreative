#include "memoryController.h"
#include "../util/wavesdiag.h"
#include <algorithm>
using std::min; using std::max;   // MSVC pulls min/max macros from <windows.h>; MinGW does not.
using json = nlohmann::json;
namespace fs = std::filesystem;
//👉👈

std::vector<std::string> decalsXmlAddon;
std::mutex decalsMutex;
std::atomic<bool> decalsReady(false);

namespace memoryCtrl {
#pragma region fileListHook

	std::wstring utf8ToWide(const std::string& utf8) {
		if (utf8.empty()) return L"";
		int num_chars = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.length()), NULL, 0);
		if (num_chars <= 0) return L"";
		std::wstring wstr(num_chars, 0);
		MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.length()), &wstr[0], num_chars);
		return wstr;
	}

	std::string wideToUtf8(const std::wstring& wstr) {
		if (wstr.empty()) return "";
		int num_bytes = WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), static_cast<int>(wstr.length()), NULL, 0, NULL, NULL);
		if (num_bytes <= 0) return "";
		std::string str(num_bytes, 0);
		WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), static_cast<int>(wstr.length()), &str[0], num_bytes, NULL, NULL);
		return str;
	}

	std::vector<std::string> getFilePaths(const std::string& dirPath) {
		std::vector<std::string> result;

		std::wstring wDir = utf8ToWide(dirPath);
		if (wDir.empty() && !dirPath.empty()) {
			return result;
		}

		wchar_t absPathBuffer[32767];
		DWORD len = GetFullPathNameW(wDir.c_str(), 32767, absPathBuffer, nullptr);
		if (len == 0 || len >= 32767) {
			return result;
		}
		std::wstring absPath = absPathBuffer;

		if (absPath.size() > 3 && absPath.back() == L'\\') {
			absPath.pop_back();
		}

		std::wstring extendedPath;
		if (absPath.length() >= 2 && absPath[0] == L'\\' && absPath[1] == L'\\') {
			extendedPath = L"\\\\?\\UNC\\" + absPath.substr(2);
		}
		else {
			extendedPath = L"\\\\?\\" + absPath;
		}

		std::wstring searchPattern = extendedPath + L"\\*";
		WIN32_FIND_DATAW findData;
		HANDLE hFind = FindFirstFileW(searchPattern.c_str(), &findData);
		if (hFind == INVALID_HANDLE_VALUE) {
			return result;
		}

		do {
			if (findData.cFileName[0] == L'.' &&
				(findData.cFileName[1] == L'\0' ||
					(findData.cFileName[1] == L'.' && findData.cFileName[2] == L'\0'))) {
				continue;
			}

			if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
				continue;
			}

			std::wstring fullPathExtended = extendedPath + L"\\" + findData.cFileName;

			std::wstring fullPathNormal;
			if (fullPathExtended.find(L"\\\\?\\UNC\\") == 0) {
				fullPathNormal = L"\\\\" + fullPathExtended.substr(8);
			}
			else if (fullPathExtended.find(L"\\\\?\\") == 0) {
				fullPathNormal = fullPathExtended.substr(4);
			}
			else {
				fullPathNormal = fullPathExtended;
			}

			std::replace(fullPathNormal.begin(), fullPathNormal.end(), L'\\', L'/');

			size_t pos = 0;
			while ((pos = fullPathNormal.find(L"//", fullPathNormal.find(L"//") != 0 ? 2 : 0)) != std::wstring::npos) {
				fullPathNormal.replace(pos, 2, L"/");
			}

			std::string utf8Path = wideToUtf8(fullPathNormal);
			result.push_back(utf8Path);
		} while (FindNextFileW(hFind, &findData) != 0);

		FindClose(hFind);
		return result;
	}

	//MMClass is useless, RQClass also.

	void PodsosatPaths(poebotaRes* res, const char* searchPath) {
		std::vector<std::string> newfiles = getFilePaths(searchPath);
		size_t filescount = newfiles.size();

		if (res->data) {
			//delete[] poebka->data;
			res->data = nullptr;
		}

		res->data = static_cast<char*>(malloc(filescount * MAX_PATH_LEN));

		{
			std::lock_guard<std::mutex> lock(g_myFreeSMutex);
			MyFreeS.push_back(reinterpret_cast<uintptr_t>(res->data));
		}

		if (res->data == nullptr) {
			MessageBoxA(NULL, "FAILED ALLOC MEM\n", "dll:blyat", MB_OK);
			return;
		}

		res->endaddr = reinterpret_cast<__int64>(res->data) + filescount * MAX_PATH_LEN;
		size_t fcount = 0;

		for (const std::string& file : newfiles) {
			if (fcount >= filescount) break;
			char* dest = res->data + fcount * MAX_PATH_LEN;
			size_t len = file.length();
			size_t maxCopy = min(len, static_cast<size_t>(MAX_PATH_LEN - 1));
			memcpy(dest, file.c_str(), maxCopy);
			dest[maxCopy] = '\0';
			//(dest[66]) = reinterpret_cast<unsigned long long>(dest+66);

			//TODO: вместо строк на 268 символов строить 264 символов строки и 4 байта strlen
			//TODO: downdowndown
			//__debugbreak();
			dest[264] = len; //так как длина всё равно вряд ли будет 255
			dest[265] = 0;
			dest[266] = 0;
			dest[267] = 0;
			////////////////////

			//TODO: для работы мувмента нужно сделать список файлов с путями /movementrecords/... и перенаправлять запросы с 
			//levels/maps/.../rec1.xml на C:/..., так как он стучится как раз на levels/maps

			*reinterpret_cast<unsigned int*>(dest + MAX_PATH_LEN - 4) = static_cast<unsigned int>(len);
			fcount++;
		}
	}

	bool endsWith(const char* str, const char* suffix) {
		if (!str || !suffix) {
			return false;
		}
		size_t strLen = strlen(str);
		size_t suffixLen = strlen(suffix);

		if (suffixLen > strLen) {
			return false;
		}

		return strcmp(str + strLen - suffixLen, suffix) == 0;
	}

	char* normalize_xml(const char* oldData, long long oldSize) {
		// Добавляем запас для безопасности
		if (!oldData || oldSize <= 0) {
			printf("OldData is null\n");
			return NULL;
		}

		char* newData = (char*)malloc(oldSize * 2 + 1);
		if (!newData) {
			printf("Failed alloc newData\n");
			return NULL;
		}
		char* dst = newData;
		const char* src = oldData;
		const char* end = oldData + oldSize;
		printf("Prepos done\n");
		while (src < end && dst < newData + oldSize * 2) {
			// Проверяем, что осталось достаточно данных для сравнения
			if (end - src >= 15 && memcmp(src, "<DecalsLibrary ", 15) == 0) {
				if (dst + 15 >= newData + oldSize * 2) break;
				memcpy(dst, "<DecalsLibrary>", 15);
				dst += 15;
				src += 15;
			}
			else if (end - src >= 13 && memcmp(src, "<Decal Name \"", 13) == 0) {
				// Обрабатываем тег Decal
				if (dst + 13 >= newData + oldSize * 2) break;
				memcpy(dst, "<Decal Name=\"", 13);
				dst += 13;
				src += 13;

				// Копируем имя с проверкой границ
				while (src < end && dst < newData + oldSize * 2 - 1 &&
					*src != ' ' && *src != '\t' && *src != '\n' && *src != '\r') {
					*dst++ = *src++;
				}

				if (dst >= newData + oldSize * 2) break;
				*dst++ = '"';

				// Пропускаем пробелы
				while (src < end && (*src == ' ' || *src == '\t')) {
					src++;
				}

				// Обрабатываем AlbedoTexture с проверкой границ
				if (end - src >= 15 && memcmp(src, "AlbedoTexture \"", 15) == 0) {
					if (dst + 16 >= newData + oldSize * 2) break;
					memcpy(dst, " AlbedoTexture=\"", 16);
					dst += 16;
					src += 15;

					// Копируем значение текстуры
					while (src < end && dst < newData + oldSize * 2 - 1 &&
						*src != ' ' && *src != '/' && *src != '>') {
						*dst++ = *src++;
					}

					if (dst >= newData + oldSize * 2) break;
					*dst++ = '"';

					// Копируем остаток до '>'
					while (src < end && dst < newData + oldSize * 2 - 1 && *src != '>') {
						*dst++ = *src++;
					}

					if (src < end && dst < newData + oldSize * 2 - 1) {
						*dst++ = *src++;
					}
				}
			}
			else if (end - src >= 16 && memcmp(src, "</DecalsLibrary>", 16) == 0) {
				if (dst + 16 >= newData + oldSize * 2) break;
				memcpy(dst, "</DecalsLibrary>", 16);
				dst += 16;
				src += 16;
			}
			else {
				if (dst >= newData + oldSize * 2) break;
				*dst++ = *src++;
			}
		}

		*dst = '\0';
		return newData;
	}

	__int64* FakeReadFile(__int64* a1, poebota* path_data, __int64 a3, unsigned int a4) {
		std::string _dbgName = std::string("FakeReadFile: ") + (path_data && path_data->data ? reinterpret_cast<const char*>(path_data->data) : "<null>");
		WAVES_HOOK_NOISY(_dbgName.c_str());
		printf("Fake read %s (%lld, %d, %lld)\n", path_data->data, a3, a4, a1);
		char* data = reinterpret_cast<char*>(path_data->data);
		if (strcmp(data, "gamedata/camera-animations.xml") == 0)
		{
			printf("Started camrecs");
			if (std::filesystem::exists(cameraAnimationsPath)) {
				static char buffer[MAX_PATH_LEN];
				strcpy_s(buffer, MAX_PATH_LEN, cameraAnimationsPath);
				path_data->data = reinterpret_cast<__int64*>(buffer);
			}
			printf("CamRec: Done\n");
		}
		if (strstr(data, "cinematics") != nullptr && endsWith(data, ".xml")) {
			printf("Started cinematics\n");
			const char* filename = strrchr(data, '/');
			if (!filename)
				filename = strrchr(data, '\\');
			if (filename) {
				filename++;
				static char new_path[MAX_PATH_LEN];
				snprintf(new_path, sizeof(new_path), "%s%s", cinematicsPath, filename);

				path_data->data = reinterpret_cast<__int64*>(new_path);
			}
			printf("Cinematics: Done");
		}
		if (strstr(data, "parts_decals.xml") != nullptr) {
			printf("Decals orig replacement\n");
			// Bounded wait: NEVER hang the game forever. If decal init failed or
			// is stuck (e.g. a mod file was locked by a leftover process), fall
			// back to the game's original decals so everything else still loads.
			for (int waited = 0; !decalsReady.load() && waited < 1000; ++waited) {
				Sleep(10); // up to ~10 s total
			}
			if (!decalsReady.load()) {
				printf("Decals not ready after timeout, using original decals\n");
				return origReadFile(a1, path_data, a3, a4);
			}
			try {
				if (xocore::fReaderCtor && xocore::fReaderDtor) {
					__int64 tempReader[40] = { 0 };
					xocore::fReaderCtor(tempReader);

					poebota origPathData;
					static char origPathBuf[MAX_PATH_LEN];
					strcpy_s(origPathBuf, MAX_PATH_LEN, data);
					origPathData.data = reinterpret_cast<__int64*>(origPathBuf);
					origPathData.size = strlen(origPathBuf);

					origReadFile(tempReader, &origPathData, a3, a4);

					char* oldData = *(char**)((char*)tempReader + 224);
					unsigned int oldSize = *(long long*)((char*)tempReader + 216);

					if (oldData && oldSize > 0) {
						for (long long i = 0; i < oldSize; ++i) {
							oldData[i] = (oldData[i] == '\0') ? ' ' : oldData[i];
						}
						char* timedOutData = normalize_xml(oldData, oldSize);

						std::filesystem::path configPath(decalsConfigPath);
						auto parentDir = configPath.parent_path();
						if (!std::filesystem::exists(parentDir)) {
							std::filesystem::create_directories(parentDir);
						}

						std::ofstream file(decalsConfigPath, std::ios::trunc);
						if (file.is_open()) {
							file << (timedOutData ? timedOutData : "");
							file.close();
						}
						if (timedOutData) free(timedOutData);

						std::ifstream inFile(decalsConfigPath);
						if (inFile.is_open()) {
							std::vector<std::string> lines;
							std::string line;
							while (std::getline(inFile, line)) {
								lines.push_back(line);
							}
							inFile.close();

							int insertPosition = max(0, static_cast<int>(lines.size()) - 5);
							lines.insert(lines.begin() + insertPosition, decalsXmlAddon.begin(), decalsXmlAddon.end());

							std::ofstream outFile(decalsConfigPath, std::ios::trunc);
							for (size_t i = 0; i < lines.size(); ++i) {
								outFile << lines[i];
								if (i != lines.size() - 1) {
									outFile << std::endl;
								}
							}
							outFile.close();
						}
					}
					xocore::fReaderDtor(tempReader);
				}

				if (std::filesystem::exists(decalsConfigPath) && std::filesystem::file_size(decalsConfigPath) > 0) {
					static char buffer[MAX_PATH_LEN];
					strcpy_s(buffer, MAX_PATH_LEN, decalsConfigPath.c_str());
					path_data->data = reinterpret_cast<__int64*>(buffer);
				}
			}
			catch (const std::exception& e) {
				printf("Failed to patch decals: %s\n", e.what());
			}
			catch (...) {
				printf("Failed to patch decals (non-std)\n");
			}
			printf("Decals: Done\n");
		}
		/*if (strstr(data, "scene.mxml") != nullptr) {
			MessageBoxA(NULL,"scene","a",MB_OK);
			char buffer[MAX_PATH_LEN];
			strcpy_s(buffer, MAX_PATH_LEN, "C:/mods/scene.mxml");
			path_data->data = reinterpret_cast<__int64*>(buffer);
		}*/
		const char* prefix = "levels/maps/";
		const char* prefix_ptr = strstr(data, prefix);

		// Проверяем наличие и префикса, и расширения
		if (prefix_ptr != nullptr && strstr(data, "mxml") != nullptr) {
			const char* level_start = prefix_ptr + strlen(prefix);
			const char* level_end = strchr(level_start, '/');

			if (level_end != nullptr) {
				std::string level_name(level_start, level_end - level_start);

				std::string file_name(level_end);
				std::string new_path = OverwriteLevelPath + level_name + file_name;

				// 4. Проверяем, существует ли файл
				if (std::filesystem::exists(new_path)) {
					static char buffer_mapp[MAX_PATH_LEN];
					strcpy_s(buffer_mapp, MAX_PATH_LEN, new_path.c_str());
					path_data->data = reinterpret_cast<__int64*>(buffer_mapp);
				}
			}
		}
		if (strstr(data, "envsettings.mxml") != nullptr) {
			printf("Initialize envsettings\n");
			if (strstr(data, "screenshot") != nullptr) {
				//do nothing!!
				//or.. your weather will be broken..
			}
			else if (strstr(data, "assets") != nullptr) {
				//read presets
				if (std::filesystem::exists(envPresetsPath)) {
					static char buffer[MAX_PATH_LEN];
					strcpy_s(buffer, MAX_PATH_LEN, envPresetsPath);
					path_data->data = reinterpret_cast<__int64*>(buffer);
				}
			}
			else {
				if (std::filesystem::exists(envAvailablePath)) {
					static char buffer[MAX_PATH_LEN];
					strcpy_s(buffer, MAX_PATH_LEN, envAvailablePath);
					path_data->data = reinterpret_cast<__int64*>(buffer);
				}

			}
			printf("Envsettings: Done\n");
		}
		return origReadFile(a1, path_data, a3, a4);
	}

	__int64* FakeFileList(poebotaRes* result, poebota* input, int limit) {
		std::string _dbgName = std::string("FakeFileList: ") + (input && input->data ? (char*)&(input->data[0]) : "<null>");
		WAVES_HOOK(_dbgName.c_str());
		static char buffer[MAX_PATH_LEN]; // game limit is 268
		sprintf_s(buffer, sizeof(buffer), "%s", (char*)&(input->data[0]));
		printf("FakeFileList: %s\n", buffer);
		unsigned long long startaddr = reinterpret_cast<unsigned long long>(result->data);
		unsigned long long endaddr = result->endaddr;
		/*if (startaddr != endaddr) { //if elemcount > 0
			for (unsigned long long i = startaddr, ct = 0; i < endaddr; i += MAX_PATH_LEN) {
				char* nextString = reinterpret_cast<char*>((result->data)) + (MAX_PATH_LEN * ct);
				utils::FakeLog(0, 0, 0, "(%llx) (%d)->LIST: %s", reinterpret_cast<unsigned long long>(nextString), ct, nextString);
				ct++;
			}
		}*/

		if (endsWith(buffer, "cinematics/*.xml")) {
			PodsosatPaths(result, cinematicsPath);
		}

		else if (endsWith(buffer, "movementrecords/*.bin")) {
			PodsosatPaths(result, movementsPath);
		}
		else {
			__int64* orig = origGetFileList(result, input, limit);
			return orig;
		}

		//оригинальный вызов
		return 0;
	}

	/*char FakeDeallocator(__int64 a1, void* block) {
		uintptr_t blockAddress = reinterpret_cast<uintptr_t>(block);
		auto it = std::find(MyFreeS.begin(), MyFreeS.end(), blockAddress);
		if (it != MyFreeS.end()) {
			return 0;
		}
		return origDeallocator(a1, block);
	}

	__int64* FakeDeallocatorFeature(void* block) {
		uintptr_t blockAddress = reinterpret_cast<uintptr_t>(block);
		auto it = std::find(MyFreeS.begin(), MyFreeS.end(), blockAddress);
		if (it != MyFreeS.end()) {
			free(block);
			MyFreeS.erase(it);
			return nullptr;
		}
		return origDeallocatorFeature(block);
	}*/
	char __fastcall FakeDeallocatorCustom(unsigned __int64 block) {
		WAVES_HOOK_NOISY("FakeDeallocatorCustom");
		{
			std::lock_guard<std::mutex> lock(g_myFreeSMutex);
			auto it = std::find(MyFreeS.begin(), MyFreeS.end(), block);
			if (it != MyFreeS.end()) {
				// Если блок наш, возвращаем 1 (успех).
				// Это скажет движку: "блок успешно удален", и он не пойдет вызывать HeapFree.
				return 1;
			}
		}
		return origDeallocatorCustom(block);
	}

	// 2. Хук запасного аллокатора (sub_1422878FC)
	void __fastcall FakeDeallocatorFallback(__int64 block) {
		WAVES_HOOK_NOISY("FakeDeallocatorFallback");
		{
			std::lock_guard<std::mutex> lock(g_myFreeSMutex);
			auto it = std::find(MyFreeS.begin(), MyFreeS.end(), block);
			if (it != MyFreeS.end()) {
				// Очищаем так, как ты это делал раньше в FakeDeallocatorFeature
				free(reinterpret_cast<void*>(block));
				MyFreeS.erase(it);
				return;
			}
		}
		origDeallocatorFallback(block);
	}
	/*
	{
	  "name": "fProcessFileList2.17",
	  "pattern": "48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 20 44 89 44 24 18 55 48",
	  "rva": false
	},
	/

*/


#pragma region routeFiles
	__int64* FakeFileData(poebota* path_data, __int64* optional_buffer) {
		WAVES_HOOK_NOISY("FakeFileData");
		//можно использовать для пероенаправления путей. например распаковать игру в C:/mods/ucross/ и загружаться оттуда, эта функция хавает пути типа C:/
		//utils::FakeLog(NULL, NULL, NULL, "requested bb (%d): %s",path_data->size, path_data->data);
		//ориг
		char* data = reinterpret_cast<char*>(path_data->data);
		if (endsWith(data, ".xml") && strstr(data, "cinematics") != nullptr) {
			//__debugbreak();
			const char* lastSlash = strrchr(data, '/');
			const char* fileName;
			if (lastSlash != nullptr) {
				fileName = lastSlash + 1;
			}
			else {
				fileName = data; // No '/' found, use the whole path
			}
			const char* newPathPrefix = cinematicsPath;
			char newPath[256]; // Make sure this is large enough to hold the new path
			sprintf_s(newPath, sizeof(newPath), "%s%s", newPathPrefix, fileName);
			path_data->data = reinterpret_cast<long long*>(newPath);
			path_data->size = strlen(newPath);
		}
		return origGetFileData(path_data, optional_buffer);
	}
#pragma endregion
	// Функция для вычисления хеша файла (упрощенная версия)
	std::string CalculateFileHash(const fs::path& file_path) {
		try {
			auto file_time = fs::last_write_time(file_path);
			auto file_size = fs::file_size(file_path);

			// Комбинируем время модификации и размер для простого хеша
			return std::to_string(file_time.time_since_epoch().count()) +
				"_" + std::to_string(file_size);
		}
		catch (const std::exception& e) {
			return ""; // В случае ошибки возвращаем пустой хеш
		}
	}

	const char charset[] =
		"0123456789"
		"ABCDEFGHIJKLMNOPQRSTUVWXYZ"
		"abcdefghijklmnopqrstuvwxyz_";

	bool is_valid_name(const std::string& name) {
		for (char c : name) {
			if (!std::isalnum(c) && c != '_') {
				return false;
			}
		}
		return true;
	}

	// Функция для генерации случайного имени
	std::string generate_random_name(size_t length = 10) {
		static std::random_device rd;
		static std::mt19937 gen(rd());
		static std::uniform_int_distribution<size_t> dis(0, sizeof(charset) - 2);

		std::string result;
		result.reserve(length);
		for (size_t i = 0; i < length; ++i) {
			result += charset[dis(gen)];
		}
		return result;
	}

	// Функция для переименования файлов с недопустимыми именами
	void rename_invalid_files(const fs::path& input_dir) {
		if (!fs::exists(input_dir)) {
			return;
		}
		for (const auto& entry : fs::directory_iterator(input_dir)) {
			if (entry.is_regular_file() && entry.path().extension() == ".png") {
				std::string filename = entry.path().stem().string();

				if (!is_valid_name(filename)) {
					// Генерируем новое имя и пытаемся переименовать
					std::string new_name;
					fs::path new_path;
					bool renamed = false;

					// Пытаемся сгенерировать уникальное имя (максимум 5 попыток)
					for (int attempt = 0; attempt < 5; ++attempt) {
						new_name = generate_random_name();
						new_path = entry.path().parent_path() / (new_name + ".png");

						if (!fs::exists(new_path)) {
							try {
								fs::rename(entry.path(), new_path);
								renamed = true;
								break;
							}
							catch (const fs::filesystem_error&) {
								// Продолжаем попытки
							}
						}
					}

					if (!renamed) {
						// Если переименовать не удалось, оставляем исходное имя
						// В основном цикле будет использован хеш
					}
				}
			}
		}
	}

	void ProcessPngFilesThread() {
		// Backstop: whatever happens below (exception, early return, a locked
		// file), mark decals "ready" on scope exit so FakeReadFile()'s wait on
		// parts_decals.xml can never hang the game. Worst case = no custom
		// decals this session, but the rest of the mods still load.
		struct DecalsReadyGuard { ~DecalsReadyGuard() { decalsReady = true; } } _decalsReadyGuard;
		try {
		//MessageBoxA(MB_OK, "Process thread", "AAA", NULL);
		fs::path input_dir(decalsPath);
		fs::path output_dir(decalsCachePath);
		// Создаем выходную директорию если не существует
		if (!fs::exists(output_dir)) {
			fs::create_directories(output_dir);
			if (!fs::exists(output_dir)) { //failed to create
				MessageBoxA(NULL, "Failed to create cache path", "Failed to save hash cache", MB_OK);
				return;
			}
		}
		if (!fs::exists(decalsPath)) {
			fs::create_directories(decalsPath);
			if (!fs::exists(decalsPath)) { //failed to create
				MessageBoxA(NULL, "Failed to create decals path", "Failed to save hash cache", MB_OK);
				return;
			}
		}
		// Загружаем кэш хешей
		fs::path hash_cache_path = output_dir / "image_hashes.json";
		json hash_cache;
		if (fs::exists(hash_cache_path)) {
			try {
				std::ifstream hash_file(hash_cache_path);
				if (hash_file.peek() != std::ifstream::traits_type::eof()) {
					hash_file >> hash_cache;
				}
			}
			catch (const json::parse_error& e) {
				hash_cache = json::object();
			}
			catch (const std::exception& e) {
				hash_cache = json::object();
			}
		}
		else {
			hash_cache = json::object();
		}
		std::vector<std::pair<std::string, std::string>> files_to_convert;
		std::vector<std::string> pngResult;
		// Ищем все PNG файлы
		std::ofstream lua_file(decalsLuaPath);
		rename_invalid_files(input_dir);
		printf("Started png conversion\n");
		for (const auto& entry : fs::directory_iterator(input_dir)) {
			if (entry.is_regular_file() && entry.path().extension() == ".png") {
				std::string filename = entry.path().stem().string();
				std::string full_png_path = entry.path().string();

				fs::path tfh_path = output_dir / (filename + ".tfh");
				fs::path dds_path = output_dir / (filename + ".dds");

				std::string tech_name = filename;

				if (!is_valid_name(filename)) {
					tech_name = std::to_string(std::hash<std::string>{}(filename));
				}

				// Записываем LUA данные
				if (lua_file.is_open()) {
					lua_file << "Def.DLC_" << tech_name << " = {}\n";
					lua_file << "Def.DLC_" << tech_name << ".rarity = \"COMMON\"\n";
					lua_file << "Def.DLC_" << tech_name << ".item_type = \"decal\"\n";
					lua_file << "Def.DLC_" << tech_name << ".ui_part_filter = \"7_Dye\"\n";
					lua_file << "Def.DLC_" << tech_name << ".ui_part_type = \"70_20_Decals\"\n";
					lua_file << "Def.DLC_" << tech_name << ".ui_part_type_icon = \"type_skin\"\n";
					lua_file << "Def.DLC_" << tech_name << ".ui_desc = \"#Decal_default_Desc\"\n";
					lua_file << "Def.DLC_" << tech_name << ".decal = \"DLC_" << tech_name << "\"\n";
				}
				// Добавляем XML строку
				std::string decal_line = "  <Decal Name=\"DLC_" + tech_name +
					"\" AlbedoTexture=\"" + dds_path.make_preferred().string() + "\" />";
				pngResult.push_back(decal_line);

				// Проверяем нужно ли конвертировать файл
				std::string current_hash = CalculateFileHash(entry.path());
				std::string cached_hash;
				if (hash_cache.contains(tech_name) && hash_cache[tech_name].is_string()) {
					cached_hash = hash_cache[tech_name].get<std::string>();
				}

				bool needs_conversion = true;
				if (!cached_hash.empty() && cached_hash == current_hash) {
					// Проверяем существуют ли выходные файлы
					if (fs::exists(tfh_path)) {
						needs_conversion = false;
					}
				}

				if (needs_conversion) {
					files_to_convert.push_back({ full_png_path, tfh_path.string() });
					// Не добавляем хеш сразу, добавим после успешной конвертации
				}
			}
		}
		printf("Png conversion done\n");
		lua_file.close();
		{
			std::lock_guard<std::mutex> lock(decalsMutex);
			decalsXmlAddon = pngResult;
			decalsReady = true;
		}

		if (!files_to_convert.empty()) {
			std::thread worker_thread(ProcessPngFiles,
				files_to_convert,
				hash_cache_path,
				hash_cache);
			worker_thread.detach();
		}
		else {
			printf("No files need conversion\n");
		}
		}
		catch (const std::exception& e) {
			printf("ProcessPngFilesThread failed: %s\n", e.what());
		}
		catch (...) {
			printf("ProcessPngFilesThread failed (non-std)\n");
		}
	}

	void ProcessPngFiles(std::vector<std::pair<std::string, std::string>> files_to_convert, fs::path hash_cache_path, json hash_cache) {
		// Загружаем существующий кэш при запуске
		json current_hash_cache;
		if (fs::exists(hash_cache_path)) {
			try {
				std::ifstream hash_file(hash_cache_path);
				if (hash_file.peek() != std::ifstream::traits_type::eof()) {
					hash_file >> current_hash_cache;
				}
			}
			catch (...) {
				current_hash_cache = json::object();
			}
		}
		else {
			current_hash_cache = json::object();
		}

		// Конвертируем файлы по одному
		for (const auto& [input_path, output_path] : files_to_convert) {
			try {
				// Получаем имя файла без расширения
				fs::path input_file_path(input_path);
				std::string filename = input_file_path.stem().string();
				std::string tech_name = filename;

				if (!is_valid_name(filename)) {
					tech_name = std::to_string(std::hash<std::string>{}(filename));
				}
				stickers::ExportPics(input_path, output_path);
				std::string current_hash = CalculateFileHash(input_file_path);
				current_hash_cache[tech_name] = current_hash;
				std::ofstream hash_file(hash_cache_path);
				hash_file << current_hash_cache.dump(4);

				printf("Successfully converted and cached: %s\n", filename);
			}
			catch (const std::exception& e) {
				printf("Failed to convert: %s - %s\n", input_path, e.what());
			}
		}

		printf("Pics export done");
	}


}

bool EndsWith(const char* str, const char* suffix)
{
	if (!str || !suffix)
		return 0;
	size_t lenstr = strlen(str);
	size_t lensuffix = strlen(suffix);
	if (lensuffix > lenstr)
		return 0;
	return strncmp(str + lenstr - lensuffix, suffix, lensuffix) == 0;
}

__int64* memoryCtrl::FakeReadAsset(__int64* a1, hyestr_noconst* a2, int a3, int a4) {
	std::string _dbgName = std::string("FakeReadAsset: ") + (a2 && a2->data ? a2->data : "<null>");
	WAVES_HOOK_NOISY(_dbgName.c_str());
	if (!a2 || !a2->data) {
		return origReadAsset(a1, a2, a3, a4);
	}

	std::string targetPath = "";

	if (strncmp(a2->data, "ui/layouts", 10) == 0) {
		const char* remainder = a2->data + 10;
		if (*remainder == '/' || *remainder == '\\') remainder++;

		std::string fullPath = layoutsPath;
		if (!fullPath.empty() && fullPath.back() != '/' && fullPath.back() != '\\') {
			fullPath += "/";
		}
		fullPath += remainder;

		if (std::filesystem::exists(fullPath)) {
			targetPath = fullPath;
		}
	}
	else if (strncmp(a2->data, "ui/textures/login/logo", 22) == 0) {
		if (EndsWith(a2->data, "tfh") && std::filesystem::exists(temporalImagePathTfh)) targetPath = temporalImagePathTfh;
		else if (EndsWith(a2->data, "tfd") && std::filesystem::exists(temporalImagePathTfd)) targetPath = temporalImagePathTfd;
	}
#ifdef DONT_WRITE_TEMP
	else if (strstr(a2->data, "login") != nullptr) {
		if (EndsWith(a2->data, "tfh") && std::filesystem::exists(temporalImagePathTfh)) targetPath = temporalImagePathTfh;
		else if (EndsWith(a2->data, "tfd") && std::filesystem::exists(temporalImagePathTfd)) targetPath = temporalImagePathTfd;
	}
#endif

	if (!targetPath.empty()) {
		hyestr_noconst* pbt = (hyestr_noconst*)calloc(1, sizeof(hyestr_noconst));
		if (pbt != nullptr) {
			size_t len = targetPath.length();
			pbt->data = (char*)malloc(len + 1);

			if (pbt->data != nullptr) {
				strcpy_s(pbt->data, len + 1, targetPath.c_str());
				pbt->length = (uint32_t)len;

				{
					std::lock_guard<std::mutex> lock(g_myFreeSMutex);
					MyFreeS.push_back(reinterpret_cast<uintptr_t>(pbt->data));
					MyFreeS.push_back(reinterpret_cast<uintptr_t>(pbt));
				}

				return origReadAsset(a1, pbt, a3, a4);
			}
			else {
				free(pbt);
			}
		}
	}

	return origReadAsset(a1, a2, a3, a4);
}