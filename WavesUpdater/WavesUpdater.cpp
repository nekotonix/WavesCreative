// WavesUpdater.exe
// Отдельный процесс: применяет обновление игровых файлов, которые игра держит
// открытыми (.pk2/.pak и т.п.). Без консоли (/SUBSYSTEM:WINDOWS), на wide-WinAPI —
// корректно работает с не-ASCII путями. Аргумент: путь к job-файлу (UTF-16LE).
//
// Формат job-файла (строки разделены '\n'):
//   pid / nextTries / exeDir / cmdLine / stagingDir / count
//   src1 / dst1 / ...              — пары копирования
//   delCount / del1 / ...          — пути на удаление
//
// Логика: ждём выхода игры (или убиваем по таймауту) -> копируем -> удаляем ->
// перезапускаем игру -> чистим staging. Работает тихо, без окон.

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <string>
#include <vector>
#include <filesystem>

namespace fs = std::filesystem;

static std::vector<std::wstring> ReadJobLines(const std::wstring& jobPath) {
    std::vector<std::wstring> lines;

    HANDLE h = CreateFileW(jobPath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return lines;

    LARGE_INTEGER size{};
    GetFileSizeEx(h, &size);
    std::vector<unsigned char> bytes((size_t)size.QuadPart);
    DWORD read = 0;
    if (!bytes.empty())
        ReadFile(h, bytes.data(), (DWORD)bytes.size(), &read, nullptr);
    CloseHandle(h);

    size_t offset = 0;
    if (bytes.size() >= 2 && bytes[0] == 0xFF && bytes[1] == 0xFE)
        offset = 2; // UTF-16LE BOM

    const wchar_t* wdata = reinterpret_cast<const wchar_t*>(bytes.data() + offset);
    size_t wcount = (bytes.size() - offset) / sizeof(wchar_t);

    std::wstring cur;
    for (size_t i = 0; i < wcount; ++i) {
        wchar_t c = wdata[i];
        if (c == L'\n') { lines.push_back(cur); cur.clear(); }
        else if (c == L'\r') { /* skip */ }
        else cur.push_back(c);
    }
    if (!cur.empty()) lines.push_back(cur);
    return lines;
}

static void WaitForProcessExit(DWORD pid) {
    HANDLE hProc = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (hProc == nullptr) return; // уже вышел

    DWORD wait = WaitForSingleObject(hProc, 15000);
    if (wait == WAIT_TIMEOUT) {
        CloseHandle(hProc);
        HANDLE hKill = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pid);
        if (hKill) {
            TerminateProcess(hKill, 0);
            WaitForSingleObject(hKill, 5000);
            CloseHandle(hKill);
        }
        return;
    }
    CloseHandle(hProc);
}

static void CopyWithRetry(const std::wstring& src, const std::wstring& dst) {
    std::error_code ec;
    fs::path dstPath(dst);
    if (dstPath.has_parent_path())
        fs::create_directories(dstPath.parent_path(), ec);

    for (int attempt = 0; attempt < 10; ++attempt) {
        if (CopyFileW(src.c_str(), dst.c_str(), FALSE))
            return;
        Sleep(500);
    }
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR lpCmdLine, int) {
    std::wstring jobPath = lpCmdLine ? lpCmdLine : L"";
    if (!jobPath.empty() && jobPath.front() == L'"') jobPath.erase(0, 1);
    if (!jobPath.empty() && jobPath.back() == L'"') jobPath.pop_back();
    if (jobPath.empty()) return 1;

    std::vector<std::wstring> lines = ReadJobLines(jobPath);
    if (lines.size() < 6) return 1;

    DWORD pid = (DWORD)_wtoi(lines[0].c_str());
    std::wstring nextTries = lines[1];
    std::wstring exeDir = lines[2];
    std::wstring cmdLine = lines[3];
    std::wstring stagingDir = lines[4];
    size_t count = (size_t)_wtoi(lines[5].c_str());

    std::vector<std::pair<std::wstring, std::wstring>> files;
    for (size_t i = 0; i < count; ++i) {
        size_t srcIdx = 6 + i * 2;
        size_t dstIdx = srcIdx + 1;
        if (dstIdx >= lines.size()) break;
        files.push_back({ lines[srcIdx], lines[dstIdx] });
    }

    std::vector<std::wstring> deletions;
    {
        size_t delCountIdx = 6 + count * 2;
        if (delCountIdx < lines.size()) {
            size_t delCount = (size_t)_wtoi(lines[delCountIdx].c_str());
            for (size_t i = 0; i < delCount; ++i) {
                size_t idx = delCountIdx + 1 + i;
                if (idx >= lines.size()) break;
                deletions.push_back(lines[idx]);
            }
        }
    }

    // 1) Дожидаемся выхода игры (иначе файлы залочены).
    WaitForProcessExit(pid);
    Sleep(500);

    // 2) Копируем файлы поверх оригиналов.
    for (const auto& f : files)
        CopyWithRetry(f.first, f.second);

    // 3) Удаляем помеченные файлы (с ретраями на случай блокировки).
    for (const auto& d : deletions) {
        for (int attempt = 0; attempt < 10; ++attempt) {
            if (DeleteFileW(d.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND)
                break;
            Sleep(500);
        }
    }

    // 4) Перезапускаем игру с теми же аргументами. Счётчик попыток — в env.
    SetEnvironmentVariableW(L"WAVES_UPD_TRIES", nextTries.c_str());

    std::vector<wchar_t> cmdBuf(cmdLine.begin(), cmdLine.end());
    cmdBuf.push_back(L'\0');

    STARTUPINFOW si = { sizeof(STARTUPINFOW) };
    PROCESS_INFORMATION pi = { 0 };
    CreateProcessW(
        nullptr,
        cmdBuf.data(),
        nullptr, nullptr, FALSE,
        0,
        nullptr,
        exeDir.empty() ? nullptr : exeDir.c_str(),
        &si, &pi);
    if (pi.hThread) CloseHandle(pi.hThread);
    if (pi.hProcess) CloseHandle(pi.hProcess);

    // 5) Чистим за собой (job-файл лежит внутри staging).
    std::error_code ec;
    if (!stagingDir.empty())
        fs::remove_all(stagingDir, ec);

    return 0;
}
