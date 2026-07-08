#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <TlHelp32.h>
#include <cstdint>
#include <string>
#include <thread>
#include <atomic>
#include <filesystem>
//#include "util/console.h" //легаси, вылетает и глючит
#include "netkot/micro.h"

//#define CONSOLE
#include "../ext/minhook/MinHook.h"
#include "netkot/file.h"
#include "netkot/updater.h"
#include "netkot/logreader.h"

#pragma comment(lib, "version.lib")
#pragma comment(lib, "crypt32.lib")

#define HOOKS_TRY_COUNT 5



std::uint8_t* PatternScan(const char* pattern, LPCWSTR moduleName = nullptr) noexcept
{
	static auto patternToByte = [](const char* pattern) noexcept -> const std::vector<std::int32_t>
		{
			std::vector<std::int32_t> bytes = std::vector<std::int32_t>{ };
			char* start = const_cast<char*>(pattern);
			const char* end = const_cast<char*>(pattern) + std::strlen(pattern);

			for (auto current = start; current < end; ++current)
			{
				if (*current == '?')
				{
					++current;

					if (*current == '?')
						++current;

					bytes.push_back(-1);
				}
				else
					bytes.push_back(std::strtoul(current, &current, 16));
			}

			return bytes;
		};

	const HINSTANCE handle = GetModuleHandle(moduleName);

	if (!handle)
		return nullptr;

	const PIMAGE_DOS_HEADER dosHeader = reinterpret_cast<PIMAGE_DOS_HEADER>(handle);
	const PIMAGE_NT_HEADERS ntHeaders =
		reinterpret_cast<PIMAGE_NT_HEADERS>(reinterpret_cast<std::uint8_t*>(handle) + dosHeader->e_lfanew);

	const std::uintptr_t size = ntHeaders->OptionalHeader.SizeOfImage;
	const std::vector<std::int32_t> bytes = patternToByte(pattern);
	std::uint8_t* scanBytes = reinterpret_cast<std::uint8_t*>(handle);

	const std::size_t s = bytes.size();
	const std::int32_t* d = bytes.data();

	for (std::size_t i = 0ul; i < size - s; ++i)
	{
		bool found = true;

		for (std::size_t j = 0ul; j < s; ++j)
		{
			if (scanBytes[i + j] != d[j] && d[j] != -1)
			{
				found = false;
				break;
			}
		}

		if (found)
			return &scanBytes[i];
	}
	return nullptr;
}



const char* v1 = "Hello, yet another reverse engineer";
const char* v2 = "Glad to see u";
const char* v3 = "I'm n3k, dev of this dll and.. launcher? maybe";
const char* v4 = "MABEP is holding me hostage";
const char* v5 = "Pls contact me on discord @node3k to help me";
typedef struct {
	const char* message;
	int id;
} SecretMessage;
static const SecretMessage messages[] = {
	{v1, 1},
	{v2, 2},
	{v3, 3},
	{v4, 4},
	{v5, 5}
};
const char* get_message_by_id(int id) {
	for (int i = 0; i < sizeof(messages) / sizeof(messages[0]); i++) {
		if (messages[i].id == id) {
			return messages[i].message;
		}
	}
	return NULL;
}





std::string GetDLLVersion(const std::string& dllPath) {
	DWORD handle;
	DWORD size = GetFileVersionInfoSizeA(dllPath.c_str(), &handle);
	if (size == 0) {
		return "0.0.0.0";
	}

	std::vector<BYTE> buffer(size);
	if (!GetFileVersionInfoA(dllPath.c_str(), handle, size, buffer.data())) {
		return "0.0.0.0";
	}

	VS_FIXEDFILEINFO* fileInfo;
	UINT len;
	if (!VerQueryValueA(buffer.data(), "\\", (LPVOID*)&fileInfo, &len)) {
		return "0.0.0.0";
	}

	DWORD major = HIWORD(fileInfo->dwProductVersionMS);
	DWORD minor = LOWORD(fileInfo->dwProductVersionMS);
	DWORD build = HIWORD(fileInfo->dwProductVersionLS);
	DWORD revision = LOWORD(fileInfo->dwProductVersionLS);

	return std::to_string(major) + "." + std::to_string(minor) + "." + std::to_string(build) + "." + std::to_string(revision);
}

std::string getCurrentModulePath() {
	HMODULE hModule = nullptr;

	// Получаем handle текущего модуля
	if (!GetModuleHandleEx(
		GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
		GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
		(LPCWSTR)getCurrentModulePath,
		&hModule
	)) {
		return "";
	}

	char path[MAX_PATH];
	DWORD length = GetModuleFileNameA(hModule, path, MAX_PATH);

	return (length > 0) ? std::string(path) : "";
}

std::string currentVersion = GetDLLVersion(getCurrentModulePath());

std::string GetCrossoutVersion() {
	// Получаем путь к текущему исполняемому файлу
	char modulePath[MAX_PATH];
	GetModuleFileNameA(NULL, modulePath, MAX_PATH);

	// Получаем размер информации о версии
	DWORD dummy;
	DWORD size = GetFileVersionInfoSizeA(modulePath, &dummy);
	if (size == 0) return "0.0.0.0";

	// Выделяем память для информации о версии
	std::vector<BYTE> versionInfo(size);
	if (!GetFileVersionInfoA(modulePath, 0, size, versionInfo.data())) {
		return "0.0.0.0";
	}

	// Получаем информацию о версии
	VS_FIXEDFILEINFO* pFileInfo = nullptr;
	UINT puLenFileInfo = 0;
	if (!VerQueryValueA(versionInfo.data(), "\\", (LPVOID*)&pFileInfo, &puLenFileInfo)) {
		return "0.0.0.0";
	}

	// Извлекаем компоненты версии продукта
	DWORD dwProductVersionMS = pFileInfo->dwProductVersionMS;
	DWORD dwProductVersionLS = pFileInfo->dwProductVersionLS;

	WORD major = HIWORD(dwProductVersionMS);
	WORD minor = LOWORD(dwProductVersionMS);
	WORD build = HIWORD(dwProductVersionLS);
	WORD revision = LOWORD(dwProductVersionLS);

	// Форматируем в строку
	char version[32];
	snprintf(version, sizeof(version), "%u.%u.%u.%u", major, minor, build, revision);
	return version;
}

bool ImideateSetup() {
	if (MH_Initialize() != MH_OK) {
		//MessageBoxA(NULL, "mhfail", "error", MB_OK);
		exit(1);
	}
	
	return true;
}

namespace fs = std::filesystem;

std::string saveAndGetPath(const uint8_t* data, size_t size, const std::string& filename) {
	try {
		// Создаем путь во временной директории
		fs::path tempPath = fs::temp_directory_path() / filename;

		// Открываем файл в бинарном режиме
		std::ofstream outFile(tempPath, std::ios::out | std::ios::binary);

		if (outFile) {
			// Используем write вместо << для записи бинарных данных
			// Требуется приведение типов к const char*, так как write ожидает именно его
			outFile.write(reinterpret_cast<const char*>(data), size);
			outFile.close();

			// Возвращаем абсолютный путь
			return tempPath.string();
		}
	}
	catch (const fs::filesystem_error& e) {
		std::cerr << "Filesystem error: " << e.what() << std::endl;
	}
	catch (const std::exception& e) {
		std::cerr << "General error: " << e.what() << std::endl;
	}

	return ""; // В случае ошибки возвращаем пустую строку
}


bool HookFactory(LPVOID target, LPVOID detour, LPVOID* original/*,const char* errorMsg*/) {
	int attempts = HOOKS_TRY_COUNT;
	MH_STATUS status;

	while (attempts-- > 0) {
		status = MH_CreateHook(target, detour, original);
		if (status == MH_OK) {
			status = MH_EnableHook(target);
			if (status == MH_OK) return true;
		}
		std::this_thread::sleep_for(std::chrono::seconds(1));
	}

	MH_Uninitialize();
	//MessageBoxA(NULL, errorMsg, "Waves::ERROR", MB_ICONERROR);
	return false;
};


LONG WINAPI VectoredExceptionHandler(PEXCEPTION_POINTERS pExceptionInfo)
{
	if (pExceptionInfo->ExceptionRecord->ExceptionCode == 2147483651) //int3
	{
#ifdef _M_IX86
		pExceptionInfo->ContextRecord->Eip += 1;
#elif _M_X64
		pExceptionInfo->ContextRecord->Rip += 1;
#endif

		return EXCEPTION_CONTINUE_EXECUTION;
	}

	// Логирование информации об исключении
	if (pExceptionInfo->ExceptionRecord->ExceptionCode == 1080890248) {
		return EXCEPTION_CONTINUE_EXECUTION;
	}

	if (pExceptionInfo->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION ||
		pExceptionInfo->ExceptionRecord->ExceptionCode == EXCEPTION_IN_PAGE_ERROR)
	{
		return EXCEPTION_CONTINUE_EXECUTION; // Пусть обрабатывает система
	}

	return EXCEPTION_CONTINUE_EXECUTION;
}

void NetcoreSetup() {
	std::string requrl;
	{
		//ССЫЛКА НА netmod
		//current: http://109.172.46.203:9001/launcher/netmod
		const char data[] = {
	0x68, 0x74, 0x74, 0x70, 0x3A, 0x2F, 0x2F, 0x31, 0x30, 0x39, 0x2E, 0x31, 0x37, 0x32, 0x2E, 0x34,
	0x36, 0x2E, 0x32, 0x30, 0x33, 0x3A, 0x39, 0x30, 0x30, 0x31, 0x2F, 0x6C, 0x61, 0x75, 0x6E, 0x63,
	0x68, 0x65, 0x72, 0x2F, 0x6E, 0x65, 0x74, 0x6D, 0x6F, 0x64,
		};
		for (int i = 0; data[i]; i++) requrl += data[i];
	}
	micro::netmodLink = requrl;
	micro::netmodVersion = "33";
	micro::missionLink = "http://109.172.46.203:9001/launcher/missionmod";

	std::string pattrn;
	{
		const char data[] = {
	0x34, 0x38, 0x20, 0x38, 0x39, 0x20, 0x35, 0x43, 0x20, 0x32, 0x34, 0x20, 0x3F, 0x20, 0x34, 0x38,
	0x20, 0x38, 0x39, 0x20, 0x34, 0x43, 0x20, 0x32, 0x34, 0x20, 0x3F, 0x20, 0x35, 0x35, 0x20, 0x35,
	0x37, 0x20, 0x34, 0x31, 0x20, 0x35, 0x34, 0x20, 0x34, 0x31, 0x20, 0x35, 0x36,
		};
		for (int i = 0; data[i]; i++) pattrn += data[i];
	}
	micro::tReadLua* vv = (micro::tReadLua*)PatternScan(pattrn.c_str());

	if (!HookFactory(
		reinterpret_cast<LPVOID>(vv),
		reinterpret_cast<LPVOID>(&micro::CustomExecLua),
		reinterpret_cast<LPVOID*>(&micro::ExecLuaOrig)
		))
	{
		//MessageBoxA(NULL,"hookerr","error",MB_OK);
		exit(1313);
	}

	std::string pattrn2;
	{
		const char data[] = {
	0x34, 0x38, 0x20, 0x38, 0x39, 0x20, 0x35, 0x43, 0x20, 0x32, 0x34, 0x20, 0x3F, 0x20, 0x34, 0x38,
	0x20, 0x38, 0x39, 0x20, 0x37, 0x34, 0x20, 0x32, 0x34, 0x20, 0x3F, 0x20, 0x35, 0x37, 0x20, 0x34,
	0x38, 0x20, 0x38, 0x33, 0x20, 0x45, 0x43, 0x20, 0x3F, 0x20, 0x3F, 0x20, 0x3F, 0x20, 0x3F, 0x20,
	0x34, 0x38, 0x20, 0x38, 0x44, 0x20, 0x33, 0x35, 0x20, 0x3F, 0x20, 0x3F, 0x20, 0x3F, 0x20, 0x3F,
	0x20, 0x38, 0x42, 0x20, 0x44, 0x41,
		};
		for (int i = 0; data[i]; i++) pattrn2 += data[i];
	}
	micro::tGetLocalize* vv2 = (micro::tGetLocalize*)PatternScan(pattrn2.c_str());

	if (!HookFactory(
		reinterpret_cast<LPVOID>(vv2),
		reinterpret_cast<LPVOID>(&micro::CustomLocalize),
		reinterpret_cast<LPVOID*>(&micro::LocalizeOrig)
		))
	{
		//MessageBoxA(NULL,"hookerr","error",MB_OK);
		exit(1313);
	}


	//read logs
	// Инициализируем лог-мост боевого сервера. Активен только если заданы
	// WAVES_SERVER_UID / WAVES_SERVER_KEY в окружении (на обычных клиентах — выключен).
	logreader::LogBridge::Init();

	logreader::tLogPrint* v4444 = (logreader::tLogPrint*)PatternScan("48 8B C4 48 89 58 ? 48 89 68 ? 48 89 70 ? 57 41 56 41 57 48 81 EC ? ? ? ? 33 DB");

	if (!HookFactory(
		reinterpret_cast<LPVOID>(v4444),
		reinterpret_cast<LPVOID>(&logreader::CustomLogPrint),
		reinterpret_cast<LPVOID*>(&logreader::LogPrintOrig)
		))
	{
		//MessageBoxA(NULL,"hookerr","error",MB_OK);
		exit(253);
	}

	/*std::string pattrn3;
	{
		const char data[] = {
	0x34, 0x38, 0x20, 0x38, 0x39, 0x20, 0x35, 0x43, 0x20, 0x32, 0x34, 0x20, 0x3F, 0x20, 0x34, 0x43,
	0x20, 0x38, 0x39, 0x20, 0x34, 0x34, 0x20, 0x32, 0x34, 0x20, 0x3F, 0x20, 0x34, 0x38, 0x20, 0x38,
	0x39, 0x20, 0x35, 0x34, 0x20, 0x32, 0x34, 0x20, 0x3F, 0x20, 0x34, 0x38, 0x20, 0x38, 0x39, 0x20,
	0x34, 0x43, 0x20, 0x32, 0x34, 0x20, 0x3F, 0x20, 0x35, 0x35, 0x20, 0x35, 0x36, 0x20, 0x35, 0x37,
	0x20, 0x34, 0x31, 0x20, 0x35, 0x34, 0x20, 0x34, 0x31, 0x20, 0x35, 0x35, 0x20, 0x34, 0x31, 0x20,
	0x35, 0x36, 0x20, 0x34, 0x31, 0x20, 0x35, 0x37, 0x20, 0x34, 0x38, 0x20, 0x38, 0x44, 0x20, 0x41,
	0x43, 0x20, 0x32, 0x34, 0x20, 0x3F, 0x20, 0x3F, 0x20, 0x3F, 0x20, 0x3F, 0x20, 0x42, 0x38, 0x20,
	0x3F, 0x20, 0x3F, 0x20, 0x3F, 0x20, 0x3F, 0x20, 0x45, 0x38, 0x20, 0x3F, 0x20, 0x3F, 0x20, 0x3F,
	0x20, 0x3F, 0x20, 0x34, 0x38, 0x20, 0x32, 0x42, 0x20, 0x45, 0x30, 0x20, 0x34, 0x44, 0x20, 0x38,
	0x42, 0x20, 0x45, 0x31,
		};
		for (int i = 0; data[i]; i++) pattrn3 += data[i];
	}
	micro::tLogin* vv3 = (micro::tLogin*)PatternScan(pattrn3.c_str());

	if (!HookFactory(
		reinterpret_cast<LPVOID>(vv3),
		reinterpret_cast<LPVOID>(&micro::CustomLogin),
		reinterpret_cast<LPVOID*>(&micro::LoginOrig)
		))
	{
		//MessageBoxA(NULL,"hookerr","error",MB_OK);
		exit(1313);
	}

	micro::tReadAsset* vv4 = (micro::tReadAsset*)PatternScan("44 89 4C 24 ? 44 89 44 24 ? 55 53 57 41 54 41 55 41 56");

	if (!HookFactory(
		reinterpret_cast<LPVOID>(vv4),
		reinterpret_cast<LPVOID>(&micro::CustomReadAsset),
		reinterpret_cast<LPVOID*>(&micro::ReadAssetOrig)
		))
	{
		MessageBoxA(NULL,"cant hook","error",MB_OK);
		exit(1313);
	}*/

	std::string path = saveAndGetPath(file_, file__size,"t_bin_form_a_41.xml");
	micro::loginPath = path;
}

// unload and destroy every single traces back
void Escape(const HMODULE instance) {
	//IUCon::Remove();
	MH_RemoveHook(MH_ALL_HOOKS);
	MH_Uninitialize();
	FreeLibraryAndExitThread(instance, 0);
}

namespace fs = std::filesystem;

// «Придержка» главного цикла игры на время апдейта. Хук ставится на функцию
// внутри главного цикла и заморозит её (главный поток крутится в детуре, пока
// идёт загрузка). Ставим ТОЛЬКО когда апдейт реально нужен и снимаем сразу
// после — в кадре хук иначе стоил бы лишних тактов.
namespace holdloop {
	// Сигнатура функции главного цикла (дана вручную). Аргументы форвардим как
	// есть: на x64 первые 4 идут в rcx/rdx/r8/r9, для такого тика этого хватает.
	using tTick = void* (*)(void*, void*, void*, void*);
	static tTick TickOrig = nullptr;
	static std::atomic<bool> g_hold{ false };
	static void* g_target = nullptr;
	static bool  g_created = false;

	static void* TickDetour(void* a, void* b, void* c, void* d) {
		// Пока идёт апдейт — не пускаем игру дальше по кадру.
		while (g_hold.load(std::memory_order_acquire))
			Sleep(16);
		return TickOrig(a, b, c, d);
	}

	// Заморозить главный цикл. Идемпотентно.
	void Hold() {
		g_hold.store(true, std::memory_order_release);
		if (!g_created) {
			g_target = PatternScan("48 89 5C 24 ? 48 89 6C 24 ? 57 48 83 EC ? 48 8B 3D");
			if (!g_target) return; // не нашли — молча не держим
			if (MH_CreateHook(g_target, reinterpret_cast<LPVOID>(&TickDetour),
				reinterpret_cast<LPVOID*>(&TickOrig)) != MH_OK) {
				g_target = nullptr;
				return;
			}
			g_created = true;
		}
		MH_EnableHook(g_target);
	}

	// Отпустить игру и снять патч кадра (MH_DisableHook возвращает оригинальный
	// пролог, так что per-frame оверхед пропадает полностью).
	void Release() {
		g_hold.store(false, std::memory_order_release);
		if (g_created && g_target)
			MH_DisableHook(g_target);
	}
}

void UtilityMainThread(const HMODULE instance) noexcept {
	// Регистрируем «придержку» игры для апдейтера (вызовется только если есть
	// что качать/удалять).
	updater::HoldGameLoopCb = &holdloop::Hold;
	updater::ReleaseGameLoopCb = &holdloop::Release;

	// Докачка игровых файлов до инициализации игры. Если что-то обновилось —
	// перезапустит процесс с теми же аргументами и не вернётся отсюда.
	try {
		updater::CheckAndApplyUpdates("http://109.172.46.203:9001");
	}
	catch (...) {}

	NetcoreSetup();
}

LONG WINAPI VectoredHandler(PEXCEPTION_POINTERS ExceptionInfo)
{
	if (ExceptionInfo->ExceptionRecord->ExceptionCode == EXCEPTION_BREAKPOINT)
	{
		DWORD_PTR address = (DWORD_PTR)ExceptionInfo->ExceptionRecord->ExceptionAddress;

#ifdef _WIN64
		ExceptionInfo->ContextRecord->Rip++;
#else
		ExceptionInfo->ContextRecord->Eip++;
#endif
		return EXCEPTION_CONTINUE_EXECUTION;
	}
	return EXCEPTION_CONTINUE_SEARCH;
}


//entry point
int __stdcall DllMain(
	const HMODULE instance,
	const std::uintptr_t reason,
	const void* reserved
) {
	if (reason == DLL_PROCESS_ATTACH) {
		try {
			//MessageBoxA(NULL,"yaz","yazv",MB_OK);

			AddVectoredExceptionHandler(1, VectoredHandler);


			DisableThreadLibraryCalls(instance);

			if (ImideateSetup()) {
				const HANDLE thread = CreateThread(
					nullptr, NULL,
					reinterpret_cast<LPTHREAD_START_ROUTINE>(UtilityMainThread),
					instance, NULL, nullptr
				);
				if (thread) CloseHandle(thread);
			}
			//xocore::ResumeThreads();
		}
		catch (const char* errorMsg) {
			//MessageBoxA(NULL, errorMsg, "loading error", MB_OK);
			exit(1);
		}
	}
	else if (reason == DLL_PROCESS_DETACH) {
		// Cleanup code here
	}
	return 1;
}