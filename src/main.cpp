#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <TlHelp32.h>
#include <cstdint>
#include <string>
#include <thread>
#include <atomic>

#include "defines.h"
//#include "util/console.h" //легаси, вылетает и глючит
#include "util/memory.h"
#include "util/wavesdiag.h"
#include "core/xocore.h"
#include "netkot/micro.h"

#ifdef CONSOLE
//#include "util/UI.h"
#include "util/OverlayManager.h"
#include "util/Drawing.h"
//ImGuiConsole console;
#endif


#include "netkot/netkot.h"
#include "netkot/config.h"


#include "netkot/networksysController.h"
#include "netkot/memoryController.h"
#include "netkot/unlimitEditor.h"
#include "../ext/minhook/MinHook.h"
#pragma comment(lib, "version.lib")

#include "util/localGameReplay.h"

#include "util/gui/WorldEditor.h"
#include "netkot/gameloopwork.h"

#include "netkot/assets/logo_tfh.cpp"
#include "netkot/assets/logo_tfd.cpp"
#include "netkot/assets/invisible_texture_tfh.cpp"
#include "netkot/assets/invisible_texture_tfd.cpp"
#include "netkot/assets/invisible_mdf.cpp"

#include "libcurl-xxl.h"

inline Config GlobalConfig = ConfigManager::loadOrCreate();


struct NetPaths {
	std::string signLink;
	std::string versionLink;
	std::string knowledgeLink;

	NetPaths(const std::string& hostAddress) {
		std::string baseUrl = hostAddress;

		if (baseUrl.find("http") != 0) {
			baseUrl = "http://" + baseUrl;
		}

		signLink = baseUrl + "/launcher/sign";
		versionLink = baseUrl + "/launcher/version";
		
		knowledgeLink = "https://git.nekotonix.cc/MICROCROSS/creative-mods/raw/branch/main/_knowledge_base.lua"/*baseUrl + "/launcher/knowledgemod"*/;
	}
};

NetPaths netpaths(GlobalConfig.hostAddress);

struct ConfigPathes {
	std::string cinematicPath =		GlobalConfig.workPath	+	"cinematics/";
	std::string movementPath =		GlobalConfig.workPath	+	"movrec/";
	std::string carCameraPath =		GlobalConfig.workPath	+	"camera-animations.xml";
	std::string envPresetsPath =	GlobalConfig.workPath	+	"envpresets.mxml";
	std::string envAvailablePath =	GlobalConfig.workPath	+	"envsettings.mxml";
	std::string decalsPath =		GlobalConfig.workPath	+	"decals/";
	std::string decalsCachePath =	GlobalConfig.workPath	+	"cache/";
	std::string luaModPath =		GlobalConfig.workPath	+	"mod.lua";
	std::string tempPropsPath =		GlobalConfig.workPath	+	"_props.lua";
	std::string overwriteLevelPath =GlobalConfig.workPath	+	"levels/";
#ifdef DONT_WRITE_TEMP
	std::string temporalImagePathTfh =GlobalConfig.workPath +	"model/Untitled001.tfh";
	std::string temporalImagePathTfd =GlobalConfig.workPath +	"model/Untitled001.tfd";
#else
	std::string temporalImagePathTfh =GlobalConfig.workPath +	"temp.tfh";
	std::string temporalImagePathTfd =GlobalConfig.workPath +	"temp.tfd";
#endif
	std::string invisibleImagePathTfh =GlobalConfig.workPath+	"invis.tfh";
	std::string invisibleImagePathTfd =GlobalConfig.workPath+	"invis.tfd";
	std::string invisibleMdfPath =	GlobalConfig.workPath	+	"invis.mdf";
	std::string customLayoutPath =	GlobalConfig.workPath	+	"layouts/";

	void validateAndCreate() const {
		// Собираем все пути в список для обработки
		// Если путей станет больше, просто добавьте их в этот список
		const std::string* allPaths[] = {
			&cinematicPath, &movementPath, &carCameraPath,
			&envPresetsPath, &envAvailablePath, &decalsPath,
			&decalsCachePath, &luaModPath, &tempPropsPath,
			&overwriteLevelPath, &temporalImagePathTfh, &temporalImagePathTfd,
			& customLayoutPath, & invisibleImagePathTfh, &invisibleImagePathTfd,
			& invisibleMdfPath
		};

		for (const std::string* pathStr : allPaths) {
			fs::path p(*pathStr);
			fs::path dirToCreate;

			if (p.has_extension()) {
				dirToCreate = p.parent_path();
			}
			else {
				dirToCreate = p;
			}

			if (!dirToCreate.empty() && !fs::exists(dirToCreate)) {
				try {
					if (fs::create_directories(dirToCreate)) {
						std::cout << "[Path] Created: " << dirToCreate << std::endl;
					}
				}
				catch (...) {
					MessageBoxA(MB_OK, pathStr->c_str(), "Could not create directory or file", NULL);
				}
			}
		}
		std::cout << "[Path] Validating done" << std::endl;
	}
} pathes;


#define HOOKS_TRY_COUNT 5
bool HookFactory(LPVOID target, LPVOID detour, LPVOID* original, const char* errorMsg);

inline bool isServer = true;

void WriteDataToFile(const std::string& path, const unsigned char* data, size_t size) {
	try {
		std::ofstream outFile(path, std::ios::binary | std::ios::out | std::ios::trunc);
		if (outFile.is_open()) {
			outFile.write(reinterpret_cast<const char*>(data), size);
			outFile.close();
		}
	}
	catch(...){
		MessageBoxA(MB_OK,"Could not create temp img file","Error",MB_OK);
	}
}

bool IsGitInstalled() {
	STARTUPINFOA si = { sizeof(STARTUPINFOA) };
	PROCESS_INFORMATION pi;
	si.dwFlags = STARTF_USESHOWWINDOW;
	si.wShowWindow = SW_HIDE;

	char cmd[] = "git --version";
	if (CreateProcessA(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
		WaitForSingleObject(pi.hProcess, INFINITE);
		DWORD exitCode = 0;
		GetExitCodeProcess(pi.hProcess, &exitCode);
		CloseHandle(pi.hProcess);
		CloseHandle(pi.hThread);
		return exitCode == 0;
	}
	return false;
}

bool RunGitCommand(const std::string& args, const std::string& workingDir) {
	STARTUPINFOA si = { sizeof(STARTUPINFOA) };
	PROCESS_INFORMATION pi;
	si.dwFlags = STARTF_USESHOWWINDOW;
	si.wShowWindow = SW_HIDE;

	std::string cmdStr = "git " + args;
	std::vector<char> cmdBuf(cmdStr.begin(), cmdStr.end());
	cmdBuf.push_back('\0');

	if (CreateProcessA(NULL, cmdBuf.data(), NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, workingDir.c_str(), &si, &pi)) {
		WaitForSingleObject(pi.hProcess, INFINITE);
		DWORD exitCode = 0;
		GetExitCodeProcess(pi.hProcess, &exitCode);
		CloseHandle(pi.hProcess);
		CloseHandle(pi.hThread);
		return exitCode == 0;
	}
	return false;
}

// Как RunGitCommand, но захватывает stdout+stderr git в outText.
int RunGitCapture(const std::string& args, const std::string& workingDir, std::string& outText) {
	SECURITY_ATTRIBUTES sa = { sizeof(sa), nullptr, TRUE };
	HANDLE rd = nullptr, wr = nullptr;
	if (!CreatePipe(&rd, &wr, &sa, 0)) return -1;
	SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);

	STARTUPINFOA si = { sizeof(STARTUPINFOA) };
	si.dwFlags = STARTF_USESHOWWINDOW | STARTF_USESTDHANDLES;
	si.wShowWindow = SW_HIDE;
	si.hStdOutput = wr;
	si.hStdError = wr;
	si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

	PROCESS_INFORMATION pi = {};
	std::string cmdStr = "git " + args;
	std::vector<char> cmdBuf(cmdStr.begin(), cmdStr.end());
	cmdBuf.push_back('\0');

	if (!CreateProcessA(NULL, cmdBuf.data(), NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, workingDir.c_str(), &si, &pi)) {
		CloseHandle(rd); CloseHandle(wr);
		return -1;
	}
	CloseHandle(wr); // закрываем свой конец записи, иначе ReadFile не завершится

	char tmp[512]; DWORD got = 0;
	while (ReadFile(rd, tmp, sizeof(tmp) - 1, &got, nullptr) && got > 0)
		outText.append(tmp, got);

	WaitForSingleObject(pi.hProcess, INFINITE);
	DWORD code = 0; GetExitCodeProcess(pi.hProcess, &code);
	CloseHandle(pi.hProcess); CloseHandle(pi.hThread); CloseHandle(rd);
	return static_cast<int>(code);
}

void SyncMods() {
	if (GlobalConfig.disableModsPull) {
		std::cout << "Git disabled. Skipping..." << std::endl;
		return;
	}

	if (!IsGitInstalled()) {
		std::cout << "Git is not installed. Skipping mods pull..." << std::endl;
		return;
	}

	std::string repoUrl = "https://git.nekotonix.cc/MICROCROSS/creative-mods.git";
	fs::path workPath(GlobalConfig.workPath);
	fs::path gitPath = workPath / ".git";

	if (fs::exists(gitPath)) {
		std::cout << "Repo found. git pull..." << std::endl;
		std::string out;
		int code = RunGitCapture("pull origin main", workPath.string(), out);
		std::cout << out << std::endl;

		bool conflict = out.find("CONFLICT") != std::string::npos
			|| out.find("Aborting") != std::string::npos
			|| out.find("local changes") != std::string::npos
			|| out.find("would be overwritten") != std::string::npos;

		if (conflict) {
			wdiag::ShowToast(
				"Mods update conflict (git pull).\n"
				"Local changes in the mods folder block the update - "
				"revert them, otherwise mods are outdated.", 12, 0xE04030);
		}
		else if (code != 0 || out.find("error:") != std::string::npos || out.find("fatal:") != std::string::npos) {
			wdiag::ShowToast(
				"Failed to update mods (git pull).\n"
				"Possibly no network. Mods may be outdated.", 10, 0xE0A020);
		}
	}
	else {
		std::cout << "Initializing repo..." << std::endl;
		RunGitCommand("init", workPath.string());
		RunGitCommand("remote add origin " + repoUrl, workPath.string());
		RunGitCommand("fetch origin", workPath.string());
		RunGitCommand("checkout main", workPath.string());
		RunGitCommand("branch --set-upstream-to=origin/main main", workPath.string());
	}
}

bool xocoreIsInitialized = false;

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

void FastLoad() {
	if (!HookFactory(
		reinterpret_cast<LPVOID>(xocore::fReadAsset),
		reinterpret_cast<LPVOID>(&memoryCtrl::FakeReadAsset),
		reinterpret_cast<LPVOID*>(&memoryCtrl::origReadAsset),
		"Failed to enable hooks (3-33)!"))
	{
		return;
	}
}

void ReinitializationThread() {
	printf("rethread start!\n");

	// --- self-test сигнатур ДО реальной инициализации -------------------
	// Ждём паттерны с сервера, прогоняем все сигнатуры и пишем отчёт
	// WavesDiag\\signature_report.txt. Если что-то отвалилось - один
	// MessageBox с указанием на файл, а не поток окон в цикле ниже.
	xocore::WaitForSignatures(5000);
	int badSigs = xocore::RunSignatureDiagnostics();
	if (badSigs > 0) {
		char msg[512];
		std::string report = wdiag::GetOutputDir() + "signature_report.txt";
		wsprintfA(msg,
			"Self-test: %d broken signature(s).\n\n"
			"Full report (alive / dead):\n%s",
			badSigs, report.c_str());
		MessageBoxA(NULL, msg, "Waves::SignatureCheck", MB_OK | MB_ICONWARNING);
	}
	printf("signature self-test: %d broken\n", badSigs);

	xocore::Setup();

	while (!xocore::isSetup) {
		std::this_thread::sleep_for(std::chrono::milliseconds(50));
		//MessageBoxA(NULL, "Peregruzochka", "Waves::ERROR", MB_ICONERROR);
	}
	// Setup() тоже сканирует сигнатуры (memory::PatternScan). Все провалы
	// накопились в один файл вместо кучи MessageBox'ов - выгружаем.
	wdiag::FlushScanFailures();
	FastLoad();
	while (!xocore::InitializeVariables()) {
		std::this_thread::sleep_for(std::chrono::milliseconds(50));
		//MessageBoxA(NULL, "Peregruzochka", "Waves::ERROR", MB_ICONERROR);
	}
	xocoreIsInitialized = true;
	printf("rethread done!\n");
}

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
		MessageBoxA(NULL, "Failed to enable MinHook!", "Waves::ERROR", MB_ICONERROR);
		return false;
	}
	
	return true;
}


bool HookFactory(LPVOID target, LPVOID detour, LPVOID* original, const char* errorMsg) {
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
	MessageBoxA(NULL, errorMsg, "Waves::ERROR", MB_ICONERROR);
	return false;
};

inline const char* susStr;

void SpawnMessageBox() {
	MessageBoxA(NULL,"You can close this window","loading",MB_OK);
}
void SpawnNetScrap() {
	//xocore::SuspendThreads();

	printf("netscrap start!\n");
	xocore::NetScrap(netpaths.signLink, GetCrossoutVersion());
	printf("netscrap done!\n");

	//xocore::ResumeThreads();
}



xocore::tGpuFeatureLevel* ftr_orig = nullptr;

void PauseHostThreads(bool pause) {
	// No-op: Suspending all host threads via CreateToolhelp32Snapshot is dangerous and causes deadlocks/crashes
	// on Wine/Proton/Android (due to wineserver, DXVK and Unix backend threads).
	(void)pause;
}

void NetcoreSetup() {
	//SpawnMessageBox();
	//важно в начале хукать, одна из первых функций
	try {
		

		micro::myServerLink = GlobalConfig.hostAddress.c_str();

		micro::tempPropsPath = pathes.tempPropsPath;

		micro::luamodenabled = GlobalConfig.luaModEnable;
		micro::luamodLink = pathes.luaModPath;
		micro::knowledgeLink = netpaths.knowledgeLink;

		memoryCtrl::OverwriteLevelPath = pathes.overwriteLevelPath;
		memoryCtrl::cameraAnimationsPath = pathes.carCameraPath.c_str();
		memoryCtrl::movementsPath = pathes.movementPath.c_str();
		memoryCtrl::cinematicsPath = pathes.cinematicPath.c_str();
		memoryCtrl::envPresetsPath = pathes.envPresetsPath.c_str();
		memoryCtrl::envAvailablePath = pathes.envAvailablePath.c_str();
		memoryCtrl::layoutsPath = pathes.customLayoutPath.c_str();

#ifndef DONT_WRITE_TEMP
		WriteDataToFile(pathes.temporalImagePathTfh.c_str(), logotfh_data, logotfh_size);
		WriteDataToFile(pathes.temporalImagePathTfd.c_str(), logotfd_data, logotfd_size);
#endif
		memoryCtrl::temporalImagePathTfd = pathes.temporalImagePathTfd.c_str();
		memoryCtrl::temporalImagePathTfh = pathes.temporalImagePathTfh.c_str();
		/*WriteDataToFile(pathes.invisibleImagePathTfh.c_str(), invisible_texture_tfh, invisible_texture_tfh_size);
		WriteDataToFile(pathes.invisibleImagePathTfd.c_str(), invisible_texture_tfd, invisible_texture_tfd_size);
		WriteDataToFile(pathes.invisibleMdfPath.c_str(), invisible_mdf, invisible_mdf_size);
		memoryCtrl::invisibleImagePathTfh = pathes.invisibleImagePathTfh.c_str();
		memoryCtrl::invisibleImagePathTfd = pathes.invisibleImagePathTfd.c_str();
		memoryCtrl::invisibleMdfPath = pathes.invisibleMdfPath.c_str();*/
	}
	catch (const std::exception& e) {
		printf("Exception in basic (std)\n");
		printf("%s\n",e.what());
	}
	catch (...) {
		printf("Exception in basic\n");
	}

	printf("Basic initialized\n");

	try {
		memoryCtrl::decalsConfigPath = pathes.decalsCachePath + "lib.xml";
		memoryCtrl::decalsLuaPath = pathes.decalsCachePath + "decal.lua";
		memoryCtrl::decalsCachePath = pathes.decalsCachePath;
		memoryCtrl::decalsPath = pathes.decalsPath;
		micro::decalsLuaPath = pathes.decalsCachePath + "decal.lua";


		std::this_thread::sleep_for(std::chrono::milliseconds(1000));
	}
	catch (const std::exception& e) {
		printf("Exception in decset (std)\n");
		printf("%s\n",e.what());
	}
	catch (...) {
		printf("Exception in decset\n");
	}

	//cmd on urls
	//CreateThread(nullptr, 0, WindowMonitorThread, nullptr, 0, nullptr);

	//xocore::SuspendThreads();
	std::thread(ReinitializationThread).detach();

	printf("decset: dll\n");
	//xocore::ResumeThreads();
	//std::this_thread::sleep_for(std::chrono::milliseconds(1000));

	while (!xocore::hooksInitialized) {

		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}

	PauseHostThreads(true);
	try {
		if (!HookFactory(
			reinterpret_cast<LPVOID>(xocore::fReadLua),
			reinterpret_cast<LPVOID>(&micro::CustomExecLua),
			reinterpret_cast<LPVOID*>(&micro::ExecLuaOrig),
			"Failed to enable hooks (4)!"))
		{
			return;
		}
	}
	catch (const std::exception& e) {
		printf("Exception in first hooks (std)\n");
		printf("%s\n",e.what());
	}
	catch (...) {
		printf("Exception in first hooks\n");
	}
	PauseHostThreads(false);

	while (!xocoreIsInitialized) {
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}

	//хуки на память
	PauseHostThreads(true);
	try {
		if (!HookFactory(
			reinterpret_cast<LPVOID>(xocore::fGetFileData),
			reinterpret_cast<LPVOID>(&memoryCtrl::FakeFileData),
			reinterpret_cast<LPVOID*>(&memoryCtrl::origGetFileData),
			"Failed to enable hooks (3-1)!"))
		{
			return;
		}
		if (!HookFactory(
			reinterpret_cast<LPVOID>(xocore::fGetFileList),
			reinterpret_cast<LPVOID>(&memoryCtrl::FakeFileList),
			reinterpret_cast<LPVOID*>(&memoryCtrl::origGetFileList),
			"Failed to enable hooks (3-2)!"))
		{
			return;
		}
		/*if (!HookFactory(
			reinterpret_cast<LPVOID>(xocore::fMemoryDeallocate),
			reinterpret_cast<LPVOID>(&memoryCtrl::FakeDeallocator),
			reinterpret_cast<LPVOID*>(&memoryCtrl::origDeallocator),
			"Failed to enable hooks (3-3)!"))
		{
			return;
		}
		if (!HookFactory(
			reinterpret_cast<LPVOID>(xocore::fMemoryDeallocateFeature),
			reinterpret_cast<LPVOID>(&memoryCtrl::FakeDeallocatorFeature),
			reinterpret_cast<LPVOID*>(&memoryCtrl::origDeallocatorFeature),
			"Failed to enable hooks (3-4)!"))
		{
			return;
		}*/
		if (!HookFactory( // Хукаем sub_140204270
			reinterpret_cast<LPVOID>(xocore::fMemoryDeallocate),
			reinterpret_cast<LPVOID>(&memoryCtrl::FakeDeallocatorCustom),
			reinterpret_cast<LPVOID*>(&memoryCtrl::origDeallocatorCustom),
			"Failed to enable hooks (Custom Dealloc)!"))
		{
			return;
		}

		if (!HookFactory( // Хукаем sub_1422878FC
			reinterpret_cast<LPVOID>(xocore::fMemoryDeallocateFallback),
			reinterpret_cast<LPVOID>(&memoryCtrl::FakeDeallocatorFallback),
			reinterpret_cast<LPVOID*>(&memoryCtrl::origDeallocatorFallback),
			"Failed to enable hooks (Fallback Dealloc)!"))
		{
			return;
		}
		if (!HookFactory(
			reinterpret_cast<LPVOID>(xocore::fReadFile),
			reinterpret_cast<LPVOID>(&memoryCtrl::FakeReadFile),
			reinterpret_cast<LPVOID*>(&memoryCtrl::origReadFile),
			"Failed to enable hooks (3-4)!"))
		{
			return;
		}
	}
	catch (const std::exception& e) {
		printf("Exception in hooks (std)\n");
		printf("%s\n",e.what());
	}
	catch (...) {
		printf("Exception in hooks\n");
	}
	//lua baza
	PauseHostThreads(false);
	printf("Hooks part 1\n");

	std::vector<std::string> cmdBeforeStart = {
			"bind w \"+cam_moveForward\"\t\t\t1",
			"bind a \"+cam_strafeLeft\"\t\t\t1",
			"bind s \"+cam_moveBackward\"\t\t\t1",
			"bind d \"+cam_strafeRight\"\t\t\t1",
			"bind x \"+cam_strafeDown\"\t\t\t1",
			"bind q \"+cam_rollLeft\"\t\t\t1",
			"bind e \"+cam_rollRight\"\t\t\t1",
			"bind space \"+cam_strafeUp\"\t\t\t1",
			"bind shift+w \"+cam_moveForwardFast\"\t\t\t1",
			"bind shift+a \"+cam_strafeLeftFast\"\t\t\t1",
			"bind shift+s \"+cam_moveBackwardFast\"\t\t\t1",
			"bind shift+d \"+cam_strafeRightFast\"\t\t\t1",
			"bind shift+x \"+cam_strafeDownFast\"\t\t\t1",
			"bind shift+q \"+cam_rollLeftFast\"\t\t\t1",
			"bind shift+e \"+cam_rollRightFast\"\t\t\t1",
			"bind shift+space \"+cam_strafeUpFast\"\t\t\t1",
			"bind alt+c \"toggle cam_mode 0 10\"\t*",
			"bind alt+shift+c \"toggle cam_mode 0 13\" *",
			"bind num1 \"set cam_speed 1\"\t\t\t\t1",
			"bind num2 \"set cam_speed 10\"\t\t\t1",
			"bind num3 \"set cam_speed 100\"\t\t\t1",
			"bind num4 \"+cam_speedSlow\" \t\t\t1",
			"bind num5 \"+cam_speedFast\" \t\t\t1",
			"bind ins \"incVar cam_fpsFovInit 0 180 -5\"\t1",
			"bind del \"incVar cam_fpsFovInit 0 180 5\"\t1",
			"bind pause \"run Timer_TogglePause()\" \t\t*",
			"bind pgup+1 \"toggle timer_timeScale 0.1 1\"\t*",
			"bind pgup+2 \"toggle timer_timeScale 0.2 1\"\t*",
			"bind pgup+3 \"toggle timer_timeScale 0.3 1\"\t*",
			"bind pgup+4 \"toggle timer_timeScale 0.4 1\"\t*",
			"bind pgup+5 \"toggle timer_timeScale 0.5 1\"\t*",
			"bind pgup+6 \"toggle timer_timeScale 0.6 1\"\t*",
			"bind pgup+7 \"toggle timer_timeScale 0.7 1\"\t*",
			"bind pgup+8 \"toggle timer_timeScale 0.8 1\"\t*",
			"bind pgup+9 \"toggle timer_timeScale 0.9 1\"\t*",
			"bind pgup+0 \"toggle timer_timeScale 0.05 1\"\t*",

			"bind f1 'cam_copy' *",
			"bind f2 'toggle ai_think' *",
			"bind f3 'replay_ui' *",
			"bind f5 'carMovement_startRecord' *",
			"bind f6 'carMovement_stopRecord' *",
			"bind uparrow '+car_forward' *",
			"bind downarrow '+car_reverse' *",
			"bind leftarrow '+car_left' *",
			"bind rightarrow '+car_right' *",
			"bind shift + backspace 'car_suicide' *",
			"bind ctrl + backspace 'car_despawn' *"
	};
	for (int i = 0; i < cmdBeforeStart.size(); ++i) {
		BaseCommands::ExecuteDebugCommand(cmdBeforeStart[i].c_str());
	}
	printf("Lua autopatch\n");
	/////////////
	
	//хук на серверные вызовы (nrpc)
	if (!HookFactory(
		reinterpret_cast<LPVOID>(xocore::fGetClientLogs),
		reinterpret_cast<LPVOID>(&netKod::cExecuteFromServer),
		reinterpret_cast<LPVOID*>(&netKod::cg_original),
		"Failed to enable hooks (2)!"))
	{
		return;
	}
	//хук на спавн ботов
	/*if (!HookFactory(
		reinterpret_cast<LPVOID>(xocore::fSpawnBot),
		reinterpret_cast<LPVOID>(&micro::CustomSpawnBot),
		reinterpret_cast<LPVOID*>(&micro::SpawnBotOrig),
		"Failed to enable hooks (7)!"))
	{
		return;
	}*/
	//хук на свои ссылке сервера
	//UPD: Теперь хук curl за это отвечает

	//хук на редактор без лимитов
	if (!HookFactory(
		reinterpret_cast<LPVOID>(xocore::fShowError),
		reinterpret_cast<LPVOID>(&Editor::FakeShowError),
		reinterpret_cast<LPVOID*>(&Editor::ShowErrorOrig),
		"Failed to enable hooks (111)!"))
	{
		return;
	}
	
	//хук на редактор без лимитов 2
	if (!HookFactory(
		reinterpret_cast<LPVOID>(xocore::fTurnBackPart),
		reinterpret_cast<LPVOID>(&Editor::FakeTurnBackPart),
		reinterpret_cast<LPVOID*>(&Editor::TurnBackOrig),
		"Failed to enable hooks (222)!"))
	{
		return;
	}

	if (!HookFactory(
		reinterpret_cast<LPVOID>(xocore::fReadScene),
		reinterpret_cast<LPVOID>(&micro::CustomReadScene),
		reinterpret_cast<LPVOID*>(&micro::ReadSceneOrig),
		"Failed to enable hooks (456)!"))
	{
		return;
	}
	//реплеи в локальной игре
	if (!HookFactory(
		reinterpret_cast<LPVOID>(xocore::fStartReplayRecord),
		reinterpret_cast<LPVOID>(&LocalGameReplay::CustomStartReplay),
		reinterpret_cast<LPVOID*>(&LocalGameReplay::StartReplayOrig),
		"Failed to enable hooks (456z)!"))
	{
		return;
	}
	//реплеи в локальной игре
	if (!HookFactory(
		reinterpret_cast<LPVOID>(xocore::fIsHangar),
		reinterpret_cast<LPVOID>(&LocalGameReplay::CustomIsHangar),
		reinterpret_cast<LPVOID*>(&LocalGameReplay::IsHangarOrig),
		"Failed to enable hooks (456x)!"))
	{
		return;
	}
	//game loop
	if (!HookFactory(
		reinterpret_cast<LPVOID>(xocore::fGAMELOOP),
		reinterpret_cast<LPVOID>(&GameLoopWork::CustomGameLoop),
		reinterpret_cast<LPVOID*>(&GameLoopWork::GameLoopOrig),
		"Failed to enable hooks (456x)!"))
	{
		return;
	}
	//для перевода интерфейса онли
	/*if (!HookFactory(
		reinterpret_cast<LPVOID>(xocore::fGetLocalize),
		reinterpret_cast<LPVOID>(&micro::CustomLocalize),
		reinterpret_cast<LPVOID*>(&micro::LocalizeOrig),
		"Failed to enable hooks (localize)!"))
	{
		return;
	}*/
	if (!HookFactory(
		reinterpret_cast<LPVOID>(xocore::fGetLocalizeNames),
		reinterpret_cast<LPVOID>(&micro::CustomLocalizeSecond),
		reinterpret_cast<LPVOID*>(&micro::LocalizeSecondOrig),
		"Failed to enable hooks (localize)!"))
	{
		return;
	}
	micro::AddLocalization("LOGIN_NOT_MY_PC","Немой комп");


	//servo-keys
	micro::ReplaceProtoKey(GlobalConfig.protoKey.data());
	micro::ReplaceRakKey(GlobalConfig.publicRakKey.data(), GlobalConfig.privateRakKey.data());

	auto funcAddr = reinterpret_cast<unsigned long long*>(xocore::vNetworkFuncTable)[NetworkTableFuncPosition::IsServerRunning];
	if (!HookFactory(
		reinterpret_cast<LPVOID>(funcAddr),
		reinterpret_cast<LPVOID>(&networkCtrl::FakeIsRunningWithMake),
		reinterpret_cast<LPVOID*>(&networkCtrl::origChechOnline),
		"Failed to enable hooks (5)!"))
	{
		return;
	}
	
	if (!GlobalConfig.ignoreUpdate) {
		// Version check
		std::string postData = "version=" + currentVersion;

		std::string response = curlik::postRequest(netpaths.versionLink, postData);


		if (response == "0") {
			std::string errorMsg = "Launcher is outdated.\nPlease update launcher mod.\n@nekotonix";
			MessageBoxA(NULL, errorMsg.c_str(), "Waves::Error", MB_OK | MB_ICONERROR);
			//xocore::SuspendThreads();
			abort();
			return;
		}
	}

	printf("Initialization done\n");
}

// unload and destroy every single traces back
void Escape(const HMODULE instance) {
	//IUCon::Remove();
	MH_RemoveHook(MH_ALL_HOOKS);
	MH_Uninitialize();
	FreeLibraryAndExitThread(instance, 0);
}

bool isBackAlreadyPressed = false;
#ifdef CONSOLE
OverlayManager g_Overlay;
#endif

struct SearchData {
	std::wstring target; // Что ищем
	HWND foundHandle;    // Сюда запишем результат
};
BOOL CALLBACK EnumWindowsProc(HWND hwnd, LPARAM lParam) {
	SearchData* data = (SearchData*)lParam;

	DWORD windowPid = 0;
	GetWindowThreadProcessId(hwnd, &windowPid);

	// Опрашиваем только окна НАШЕГО процесса
	if (windowPid != GetCurrentProcessId()) {
		return TRUE;
	}

	int length = GetWindowTextLength(hwnd);
	if (length == 0) return TRUE;

	std::wstring title;
	title.resize(length + 1);
	GetWindowText(hwnd, &title[0], length + 1);

	if (title.find(data->target) != std::wstring::npos) {
		data->foundHandle = hwnd;
		return FALSE; // Нашли, стоп
	}

	return TRUE;
}

void BackgroundImguiThread(const HMODULE instance) {
	DWORD currentPid = GetCurrentProcessId();
	bool windowFound = false;

	printf("Overlay awaiting started\n");

	while (!windowFound) {
		std::pair<DWORD, bool*> monitorData(currentPid, &windowFound);
		EnumWindows([](HWND hwnd, LPARAM lParam) -> BOOL {
			auto* data = reinterpret_cast<std::pair<DWORD, bool*>*>(lParam);
			DWORD processId = 0;
			GetWindowThreadProcessId(hwnd, &processId);

			if (processId == data->first && IsWindowVisible(hwnd)) {
				// Получаем размер клиентской области окна
				RECT clientRect;
				if (GetClientRect(hwnd, &clientRect)) {
					int width = clientRect.right - clientRect.left;
					int height = clientRect.bottom - clientRect.top;

					// Проверяем, что разрешение больше 640x360
					if (width > 800 && height > 600) {
						*(data->second) = true;
						return FALSE; // Прерываем перебор окон
					}
				}
			}
			return TRUE; // Продолжаем перебор
			}, reinterpret_cast<LPARAM>(&monitorData));
		//иначе фриз и пизда инпуту
		if (windowFound) {
			std::this_thread::sleep_for(std::chrono::milliseconds(100));
			
			SearchData sd;
			sd.target = L"NXCREATE";
			sd.foundHandle = NULL;

			EnumWindows(EnumWindowsProc, (LPARAM)&sd);
			if (!sd.foundHandle) {
				continue;
			}
			HWND hGame = sd.foundHandle;
			if (!hGame) {
				std::cout << "Cant find game window!\n";
				return;
			}

#ifdef CONSOLE
			if (!g_Overlay.Initialize(hGame)) {
				std::cout << "Cant initialize overlay!\n";
				return;
			}

			Drawing drawer(hGame);
			WorldEditor editor(hGame);

			// Добавляем переменную для отслеживания состояния F12
			bool isF12AlreadyPressed = false;

			g_Overlay.RenderLoop([&editor, &drawer, &hGame, &isF12AlreadyPressed]() {
				POINT p;
				GetCursorPos(&p);
				ImGuiIO& io = ImGui::GetIO();
				io.MousePos = ImVec2((float)p.x, (float)p.y);

				drawer.Draw();
				editor.DrawAndInput();

				//x mirror
				bool isKeyDown = (GetAsyncKeyState('X') & 0x8000);
				if (GetForegroundWindow() == hGame && isKeyDown && !isBackAlreadyPressed) {
					Editor::MirrorSelectedCarEditor();
				}
				isBackAlreadyPressed = isKeyDown;

				bool isF12Down = (GetAsyncKeyState(VK_F12) & 0x8000);
				if (GetForegroundWindow() == hGame && isF12Down && !isF12AlreadyPressed) {
					char enable = 1;
					if (*xocore::vui_inspector == 1)
						enable = 0;
					else
						enable = 1;
					*xocore::vui_inspector = enable;
				}
				isF12AlreadyPressed = isF12Down;
				});
			g_Overlay.Shutdown();
#else
			bool isBackAlreadyPressed = false;
			bool isF12AlreadyPressed = false;
			char enable = 1;

			while (true) {
				if (!IsWindow(hGame)) {
					break;
				}

				bool isKeyDown = (GetAsyncKeyState('X') & 0x8000);
				bool isF12Down = (GetAsyncKeyState(VK_F12) & 0x8000);

				if (GetForegroundWindow() == hGame) {
					//x mirror
					if (isKeyDown && !isBackAlreadyPressed) {
						Editor::MirrorSelectedCarEditor();
					}

					//f12 ui insp
					if (isF12Down && !isF12AlreadyPressed) {
						if (*xocore::vui_inspector == 1)
							enable = 0;
						else
							enable = 1;
						*xocore::vui_inspector = enable;
					}
				}

				isBackAlreadyPressed = isKeyDown;
				isF12AlreadyPressed = isF12Down; // Запоминаем состояние клавиши F12

				std::this_thread::sleep_for(std::chrono::milliseconds(10));
			}
#endif

			return;
		}

	}
}

namespace fs = std::filesystem;
void UtilityMainThread(const HMODULE instance) noexcept {
	//главный поток DLL создаёт ещё
	const HANDLE thread = CreateThread(
		nullptr, NULL,
		reinterpret_cast<LPTHREAD_START_ROUTINE>(SpawnNetScrap),
		instance, NULL, nullptr
	);

#ifdef GLOBAL_ENABLE_LUA
	// git pull в ФОНЕ, не блокируя установку хуков. Раньше SyncMods() был
	// синхронным ДО NetcoreSetup, из-за чего хук на fReadLua вставал только
	// после git-пулла — а игра успевала прочитать gamedata/def/sounds.lua
	// раньше, и mod.lua не грузился (работало только со 2-го запуска).
	// Теперь хуки встают сразу; CustomExecLua внутри ждёт g_SyncCompleted,
	// поэтому mod.lua подхватится ровно когда моды докачаются.
	std::thread([] {
		SyncMods();
		micro::g_SyncCompleted.store(true);
	}).detach();
#else
	// Lua-моды и их синхронизация с git отключены (см. GLOBAL_ENABLE_LUA в
	// defines.h). SyncMods() не вызывается, но флаг g_SyncCompleted обязательно
	// нужно взвести, иначе CustomExecLua уйдёт в вечное ожидание
	// (while (!g_SyncCompleted)) и поток игры зависнет на первом же Lua-exec.
	micro::g_SyncCompleted.store(true);
#endif

	NetcoreSetup();

	//UI
	const HANDLE imguiThread = CreateThread(
		nullptr, NULL,
		reinterpret_cast<LPTHREAD_START_ROUTINE>(BackgroundImguiThread),
		instance, NULL, nullptr
	);
	/*const HANDLE thread = CreateThread(
		nullptr, NULL,
		reinterpret_cast<LPTHREAD_START_ROUTINE>(SpawnMessageBox),
		instance, NULL, nullptr
	);*/

}

//todo: скормить
/*
Отлично!
Только один момент:
После фукусировке на основном окне (клик внутри основного окна но не на imgui) мышь и клавиатура не взаимодействуют с imgui, хотя они включены. Данные о mousepos также перестают приходить, но вот отрисовка работает. Анимации ховера также нет
После переоткрытия окна взаимодействие опять работает
*/


//автоскип __debugbreak() (EXCEPTION_BREAKPOINT / 0x80000003)
LONG WINAPI VectoredHandler(PEXCEPTION_POINTERS ExceptionInfo)
{
	if (ExceptionInfo && ExceptionInfo->ExceptionRecord)
	{
		DWORD code = ExceptionInfo->ExceptionRecord->ExceptionCode;
		if (code == EXCEPTION_BREAKPOINT || code == 0x80000003)
		{
#if defined(_WIN64) || defined(_M_X64) || defined(__x86_64__)
			ExceptionInfo->ContextRecord->Rip++;
#else
			ExceptionInfo->ContextRecord->Eip++;
#endif
			return EXCEPTION_CONTINUE_EXECUTION;
		}
	}
	return EXCEPTION_CONTINUE_SEARCH;
}

#ifdef wincmd
void CreateConsole() {
	if (!AllocConsole()) return;

	FILE* f;
	// 1. Привязываем stdout к консоли
	freopen_s(&f, "CONOUT$", "w", stdout);
	freopen_s(&f, "CONOUT$", "w", stderr);
	freopen_s(&f, "CONIN$", "r", stdin);

	// 2. Самое важное: синхронизируем iostream с новыми дескрипторами
	std::cout.clear();
	std::cerr.clear();
	std::cin.clear();

	// В некоторых случаях (особенно в VS) старый добрый std::cout 
	// всё равно может капризничать. Это "лечится" так:
	std::ios::sync_with_stdio(true);

	std::cout << R"(
							shopa.kekw3
       ________  __          __                .__        
  ____ \_____  \|  | _______/  |_  ____   ____ |__|__  ___
 /    \  _(__  <|  |/ /  _ \   __\/  _ \ /    \|  \  \/  /
|   |  \/       \    <  <_> )  | (  <_> )   |  \  |>    < 
|___|  /______  /__|_ \____/|__|  \____/|___|  /__/__/\_ \
     \/       \/     \/                      \/         \/
							made with C++, coffee, love and enjoyment
)" << std::endl;

}
#endif

//entry point
int __stdcall DllMain(
	const HMODULE instance,
	const std::uintptr_t reason,
	const void* reserved
) {
	if (reason == DLL_PROCESS_ATTACH) {
#ifndef GLOBAL_ENABLE_LUA
		GlobalConfig.luaModEnable = false;
#endif

		pathes.validateAndCreate();

		// Диагностика лаунчера: файлы (отчёт сигнатур, битые сигнатуры,
		// лог хуков перед крашем) кладём в рабочую папку мода.
		wdiag::SetOutputDir(GlobalConfig.workPath);
		wdiag::InitPersistentTrace();   // маппит hooktrace.bin + разбор прошлого краша
		wdiag::InstallCrashLogger();
#ifdef wincmd
		CreateThread(NULL, 0, (LPTHREAD_START_ROUTINE)CreateConsole, NULL, 0, NULL);
#endif
		CustomAuthUrl = "http://" + GlobalConfig.hostAddress + "/"; //наёбка v2
		CustomServerListUrl = "http://" + GlobalConfig.hostAddress + "/server_list"; //наёбка v2
		CustomNewsUrl = "http://" + GlobalConfig.hostAddress + "/menu_news"; //наёбка v2

		try {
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
			MessageBoxA(NULL, errorMsg, "Waves::ERR", MB_OK);
			MessageBoxA(NULL, errorMsg, "Waves::ERR", MB_OK);
			MessageBoxA(NULL, errorMsg, "Waves::ERR", MB_OK);
		}
	}
	else if (reason == DLL_PROCESS_DETACH) {
		// Cleanup code here
		wdiag::MarkCleanShutdown();   // чистое завершение - не считать это крашем
#ifdef wincmd
		FreeConsole();
#endif
	}
	return 1;
}