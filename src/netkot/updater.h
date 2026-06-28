// updater.h
// Докачка/обновление игровых файлов до инициализации игры.
//
// Поток:
//   1) DLL рано (до инициализации игры) спрашивает у сервера манифест:
//        POST /launcher/manifest -> {"data/newfile.pk2":"md5hash", ...}
//      Ключ — путь относительно корня игры (папка с Crossout.exe).
//   2) Считаем md5 реальных файлов, собираем те, что не совпали/отсутствуют.
//   3) Если есть что обновлять — качаем во временную папку .waves_update/,
//      сверяем md5.
//   4) Игровые .pk2/.pak держатся открытыми всю сессию, поэтому заменять их «вживую»
//      нельзя (файл залочен). Пишем job-файл (UTF-16) и запускаем ОТДЕЛЬНЫЙ процесс
//      WavesUpdater.exe (без консоли, /SUBSYSTEM:WINDOWS), затем гасим игру. Апдейтер
//      дожидается выхода игры, копирует скачанные файлы поверх оригиналов и
//      перезапускает игру с теми же аргументами.
//   5) На новом запуске манифест уже совпадёт => апдейта не будет (идемпотентно).
//      Счётчик в env защищает от бесконечной петли.
//
// Все пути — wide (std::wstring), чтобы корректно работать с путями с не-ASCII
// символами (напр. русские буквы в пути установки игры).
//
// Header-only (inline), чтобы не трогать .vcxproj DLL.
#pragma once

#include <Windows.h>
#include <wincrypt.h>
#include <string>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <cctype>
#include <filesystem>
#include <fstream>

#include "../../include/curl/curl.h"
#include "../../include/json.hpp"
#include "curlik.h"
#include "wavesupdater_exe.h" // встроенный WavesUpdater.exe (байтовый массив)

#pragma comment(lib, "advapi32.lib")

namespace updater {
    namespace fs = std::filesystem;
    using json = nlohmann::json;

    constexpr const wchar_t* kStagingDirName = L".waves_update";
    constexpr const wchar_t* kUpdaterExeName = L"WavesUpdater.exe";
    constexpr const char* kEnvTries = "WAVES_UPD_TRIES";
    constexpr int kMaxTries = 3;

    inline std::wstring Utf8ToWide(const std::string& s) {
        if (s.empty()) return L"";
        int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
        std::wstring out(len, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &out[0], len);
        return out;
    }

    // Папка с самим Crossout.exe — манифест задаёт пути относительно неё.
    inline std::wstring GameRootDir() {
        wchar_t path[MAX_PATH] = { 0 };
        GetModuleFileNameW(NULL, path, MAX_PATH);
        try { return fs::path(path).parent_path().wstring(); }
        catch (...) { return L""; }
    }

    // Папка, где лежит сама DLL (рядом с ней распаковывается WavesUpdater.exe).
    inline std::wstring SelfDllDir() {
        HMODULE hSelf = nullptr;
        if (GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&SelfDllDir), &hSelf)) {
            wchar_t path[MAX_PATH] = { 0 };
            GetModuleFileNameW(hSelf, path, MAX_PATH);
            try { return fs::path(path).parent_path().wstring(); }
            catch (...) {}
        }
        return L"";
    }

    // MD5 файла в нижнем регистре hex. "" если файла нет/не прочитать.
    inline std::string Md5OfFile(const std::wstring& filePath) {
        if (!fs::exists(filePath)) return "";

        FILE* fp = nullptr;
        _wfopen_s(&fp, filePath.c_str(), L"rb");
        if (!fp) return "";

        HCRYPTPROV hProv = 0;
        HCRYPTHASH hHash = 0;
        std::string result;

        if (CryptAcquireContextW(&hProv, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT)) {
            if (CryptCreateHash(hProv, CALG_MD5, 0, 0, &hHash)) {
                std::vector<BYTE> buf(64 * 1024);
                size_t read = 0;
                bool ok = true;
                while ((read = fread(buf.data(), 1, buf.size(), fp)) > 0) {
                    if (!CryptHashData(hHash, buf.data(), (DWORD)read, 0)) { ok = false; break; }
                }
                if (ok) {
                    BYTE digest[16] = { 0 };
                    DWORD digestLen = sizeof(digest);
                    if (CryptGetHashParam(hHash, HP_HASHVAL, digest, &digestLen, 0)) {
                        static const char* hex = "0123456789abcdef";
                        result.reserve(32);
                        for (DWORD i = 0; i < digestLen; ++i) {
                            result.push_back(hex[digest[i] >> 4]);
                            result.push_back(hex[digest[i] & 0x0F]);
                        }
                    }
                }
                CryptDestroyHash(hHash);
            }
            CryptReleaseContext(hProv, 0);
        }
        fclose(fp);
        return result;
    }

    inline std::string ToLower(std::string s) {
        for (char& c : s) c = (char)tolower((unsigned char)c);
        return s;
    }

    // Минимальное url-encode для значения form-поля (path=...). rel — UTF-8.
    inline std::string UrlEncode(const std::string& s) {
        static const char* hex = "0123456789ABCDEF";
        std::string out;
        out.reserve(s.size() * 3);
        for (unsigned char c : s) {
            if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~' || c == '/') {
                out.push_back((char)c);
            }
            else {
                out.push_back('%');
                out.push_back(hex[c >> 4]);
                out.push_back(hex[c & 0x0F]);
            }
        }
        return out;
    }

    inline size_t WriteToFileCb(void* ptr, size_t size, size_t nmemb, void* stream) {
        return fwrite(ptr, size, nmemb, (FILE*)stream);
    }

    // Скачивает один файл POST-ом (path=relUtf8) в outPath (wide). Без короткого
    // таймаута — файлы могут быть большими.
    inline bool DownloadFile(const std::string& fileUrl, const std::string& relUtf8, const std::wstring& outPath) {
        try {
            fs::path p(outPath);
            if (p.has_parent_path()) fs::create_directories(p.parent_path());
        }
        catch (...) { return false; }

        FILE* fp = nullptr;
        _wfopen_s(&fp, outPath.c_str(), L"wb");
        if (!fp) return false;

        CURL* curl = curl_easy_init();
        if (!curl) { fclose(fp); return false; }

        std::string postData = "path=" + UrlEncode(relUtf8);

        curl_easy_setopt(curl, CURLOPT_URL, fileUrl.c_str());
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, postData.c_str());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, postData.size());
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteToFileCb);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, fp);
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
        curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(curl, CURLOPT_USERAGENT, "Waves-Updater/1.0");

        CURLcode res = curl_easy_perform(curl);
        long code = 0;
        if (res == CURLE_OK)
            curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
        curl_easy_cleanup(curl);
        fclose(fp);

        if (res != CURLE_OK || code != 200) {
            _wremove(outPath.c_str());
            return false;
        }
        return true;
    }

    // Распаковывает встроенный WavesUpdater.exe на диск. Пишет рядом с DLL,
    // при неудаче — в %TEMP%. Если файл уже есть и совпадает по размеру — не
    // перезаписывает. Возвращает путь к exe или "" при неудаче.
    inline std::wstring ExtractEmbeddedUpdater() {
        auto tryWrite = [](const std::wstring& dir) -> std::wstring {
            if (dir.empty()) return L"";
            std::wstring dest = (fs::path(dir) / kUpdaterExeName).wstring();

            std::error_code ec;
            if (fs::exists(dest) && fs::file_size(dest, ec) == wavesupdater_exe_size && !ec)
                return dest; // уже распакован, версия совпадает по размеру

            FILE* fp = nullptr;
            _wfopen_s(&fp, dest.c_str(), L"wb");
            if (!fp) return L"";
            size_t written = fwrite(wavesupdater_exe_data, 1, wavesupdater_exe_size, fp);
            fclose(fp);
            if (written != wavesupdater_exe_size) {
                _wremove(dest.c_str());
                return L"";
            }
            return dest;
        };

        std::wstring p = tryWrite(SelfDllDir());
        if (!p.empty()) return p;

        wchar_t tmp[MAX_PATH] = { 0 };
        if (GetTempPathW(MAX_PATH, tmp) > 0)
            return tryWrite(tmp);
        return L"";
    }

    inline int RelaunchTries() {
        char buf[16] = { 0 };
        if (GetEnvironmentVariableA(kEnvTries, buf, sizeof(buf)) > 0)
            return atoi(buf);
        return 0;
    }

    // Пишет UTF-16 job-файл и запускает WavesUpdater.exe (без окна, detached).
    // staged — пары {staged-файл (wide), оригинал (wide)}.
    // toDelete — абсолютные пути (wide) файлов на удаление у клиента.
    // Не возвращается при успехе.
    inline void LaunchUpdaterAndExit(const std::wstring& stagingDir,
        const std::vector<std::pair<std::wstring, std::wstring>>& staged,
        const std::vector<std::wstring>& toDelete) {

        std::wstring origCmdLine = GetCommandLineW();  // та же командная строка процесса
        wchar_t exePathW[MAX_PATH] = { 0 };
        GetModuleFileNameW(NULL, exePathW, MAX_PATH);
        std::wstring exeDir;
        try { exeDir = fs::path(exePathW).parent_path().wstring(); }
        catch (...) {}

        std::wstring updaterExe = ExtractEmbeddedUpdater();
        if (updaterExe.empty()) {
            MessageBoxW(NULL,
                L"Could not unpack the updater.\nUpdate skipped, launching as-is.",
                L"Waves::Update", MB_OK | MB_ICONWARNING);
            return; // не ломаем игру — просто без обновления
        }

        std::wstring jobPath = (fs::path(stagingDir) / L"job.txt").wstring();

        // Формат job-файла (UTF-16LE, разделитель строк '\n'):
        //   pid / nextTries / exeDir / originalCommandLine / stagingDir / count
        //   src1 / dst1 / src2 / dst2 / ...
        //   delCount
        //   del1 / del2 / ...
        std::wstring job;
        job += std::to_wstring(GetCurrentProcessId());            job += L'\n';
        job += std::to_wstring(RelaunchTries() + 1);              job += L'\n';
        job += exeDir;                                            job += L'\n';
        job += origCmdLine;                                       job += L'\n';
        job += stagingDir;                                        job += L'\n';
        job += std::to_wstring(staged.size());                   job += L'\n';
        for (const auto& pr : staged) {
            job += pr.first;  job += L'\n';
            job += pr.second; job += L'\n';
        }
        job += std::to_wstring(toDelete.size());                 job += L'\n';
        for (const auto& d : toDelete) {
            job += d; job += L'\n';
        }

        std::ofstream out(jobPath, std::ios::binary);
        if (!out.is_open()) {
            MessageBoxW(NULL, L"Failed to write update job file.", L"Waves::Update", MB_OK | MB_ICONERROR);
            return;
        }
        const unsigned char bom[2] = { 0xFF, 0xFE }; // UTF-16LE BOM
        out.write(reinterpret_cast<const char*>(bom), 2);
        out.write(reinterpret_cast<const char*>(job.data()), (std::streamsize)(job.size() * sizeof(wchar_t)));
        out.close();

        // Запуск апдейтера: WavesUpdater.exe "<jobPath>"
        std::wstring cmd = L"\"" + updaterExe + L"\" \"" + jobPath + L"\"";
        std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
        cmdBuf.push_back(L'\0');

        STARTUPINFOW si = { sizeof(STARTUPINFOW) };
        PROCESS_INFORMATION pi = { 0 };

        std::wstring workDir = SelfDllDir();
        BOOL ok = CreateProcessW(
            updaterExe.c_str(),
            cmdBuf.data(),
            nullptr, nullptr, FALSE,
            DETACHED_PROCESS,
            nullptr,
            workDir.empty() ? nullptr : workDir.c_str(),
            &si, &pi);

        if (ok) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            ExitProcess(0); // освобождаем хэндлы файлов -> апдейтер сможет их перезаписать
        }
        else {
            MessageBoxW(NULL, L"Failed to start WavesUpdater.exe.\nPlease restart game manually.",
                L"Waves::Update", MB_OK | MB_ICONERROR);
        }
    }

    // Главная точка входа. baseHost — напр. "http://109.172.46.203:9001".
    inline void CheckAndApplyUpdates(const std::string& baseHost) {
        std::string baseUrl = baseHost;
        if (baseUrl.find("http") != 0) baseUrl = "http://" + baseUrl;
        const std::string manifestUrl = baseUrl + "/launcher/manifest";
        const std::string fileUrl = baseUrl + "/launcher/file";
        const std::string deletionsUrl = baseUrl + "/launcher/deletions";

        std::wstring root = GameRootDir();
        if (root.empty()) return;

        // --- Файлы на обновление (манифест md5) ---
        struct Pending { std::string rel; std::string expected; std::wstring local; };
        std::vector<Pending> outdated;
        try {
            json manifest = json::parse(curlik::postRequest(manifestUrl, ""));
            if (manifest.is_object()) {
                for (auto it = manifest.begin(); it != manifest.end(); ++it) {
                    if (!it.value().is_string()) continue;
                    std::string rel = it.key();                    // UTF-8, относительный путь
                    std::string expected = ToLower(it.value().get<std::string>());
                    std::wstring local = (fs::path(root) / Utf8ToWide(rel)).wstring();
                    if (ToLower(Md5OfFile(local)) != expected)
                        outdated.push_back({ rel, expected, local });
                }
            }
        }
        catch (...) {}

        // --- Файлы на удаление (берём только реально существующие у клиента) ---
        std::vector<std::wstring> toDelete;
        try {
            json dels = json::parse(curlik::postRequest(deletionsUrl, ""));
            if (dels.is_array()) {
                fs::path rootNorm = fs::path(root).lexically_normal();
                for (const auto& v : dels) {
                    if (!v.is_string()) continue;
                    fs::path local = (fs::path(root) / Utf8ToWide(v.get<std::string>())).lexically_normal();
                    // Защита: удаляем только то, что реально лежит ВНУТРИ папки игры.
                    std::wstring rel = local.lexically_relative(rootNorm).wstring();
                    if (rel.empty() || rel == L".." || rel.rfind(L"..\\", 0) == 0 || rel.rfind(L"../", 0) == 0)
                        continue;
                    if (fs::exists(local))
                        toDelete.push_back(local.wstring());
                }
            }
        }
        catch (...) {}

        if (outdated.empty() && toDelete.empty())
            return;

        if (RelaunchTries() >= kMaxTries) {
            // Что-то не сходится после нескольких перезапусков — не зацикливаемся.
            MessageBoxW(NULL,
                L"Game files could not be updated after several attempts.\nLaunching as-is.",
                L"Waves::Update", MB_OK | MB_ICONWARNING);
            return;
        }

        std::wstring stagingDir = (fs::path(root) / kStagingDirName).wstring();
        std::error_code ec;
        fs::remove_all(stagingDir, ec);
        fs::create_directories(stagingDir, ec);

        std::vector<std::pair<std::wstring, std::wstring>> staged; // {stagedAbs, targetAbs}

        for (const auto& item : outdated) {
            std::wstring stagedAbs = (fs::path(stagingDir) / Utf8ToWide(item.rel)).wstring();

            if (!DownloadFile(fileUrl, item.rel, stagedAbs))
                continue;
            if (ToLower(Md5OfFile(stagedAbs)) != item.expected)
                continue;
            staged.push_back({ stagedAbs, item.local });
        }

        // Нечего применять (все закачки упали и удалять нечего) — выходим.
        if (staged.empty() && toDelete.empty()) {
            fs::remove_all(stagingDir, ec);
            return;
        }

        LaunchUpdaterAndExit(stagingDir, staged, toDelete); // не возвращается при успехе
    }
}
