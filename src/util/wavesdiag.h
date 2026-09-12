#pragma once
// ---------------------------------------------------------------------------
// WavesDiag - лёгкая диагностика для лаунчера.
//
// Задачи:
//   1) Проверка сигнатур (self-test): прогнать все паттерны, написать отчёт.
//   2) Все битые сигнатуры - в один файл (а не MessageBox на каждую).
//   3) Лог последнего хука перед крашем (WAVES_HOOK).
//   4) Внутриигровые уведомления в углу экрана (ShowToast) - без MessageBox.
//
// (3) надёжен к крашам: каждый ВЫЗОВ хука пишется в кольцевой буфер в ФАЙЛЕ
// (hooktrace.bin, memory-mapped), поэтому данные на диске сразу и переживают
// краш, даже если ни один обработчик исключений не сработал. Частые "шумные"
// хуки (чтение файлов / деаллокаторы) пишутся в отдельное маленькое кольцо,
// чтобы не вытеснять редкие важные события (загрузка мода и т.п.) из основного.
//
// Файлы пишутся в GetOutputDir() (по умолчанию "<папка exe>\\WavesDiag\\").
// ---------------------------------------------------------------------------
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <string>

namespace wdiag
{
    // ---- расположение файлов ---------------------------------------------
    void SetOutputDir(const std::string& dir) noexcept;
    std::string GetOutputDir() noexcept;

    // ---- (2) сбор битых сигнатур -----------------------------------------
    void RecordScanFailure(const char* sigName, const char* pattern) noexcept;
    int  ScanFailureCount() noexcept;
    void FlushScanFailures() noexcept;

    // ---- (3) трасса хуков -------------------------------------------------
    void InitPersistentTrace() noexcept;   // вызвать один раз при старте

    // noisy=true - для очень частых хуков (чтение файлов, деаллокаторы):
    // такие пишутся в отдельное маленькое кольцо и не засоряют основную трассу.
    void HookEnter(const char* name, bool noisy) noexcept;
    void HookExit(const char* name, bool noisy) noexcept;

    struct HookScope
    {
        char n[96]; bool noisy;
        HookScope(const char* name, bool isNoisy) noexcept : noisy(isNoisy) {
            n[0] = '\0';
            if (name) {
                unsigned i = 0;
                for (; i < sizeof(n) - 1 && name[i]; ++i) n[i] = name[i];
                n[i] = '\0';
            }
            HookEnter(n, noisy);
        }
        ~HookScope() { HookExit(n, noisy); }
        HookScope(const HookScope&) = delete;
        HookScope& operator=(const HookScope&) = delete;
    };

    void DumpHookTrace(const std::string& filePath, const char* reason) noexcept;
    void InstallCrashLogger() noexcept;
    void MarkCleanShutdown() noexcept;

    // ---- (4) внутриигровое уведомление -----------------------------------
    // Полупрозрачное topmost-окно в правом верхнем углу, клики проходят сквозь,
    // само исчезает через seconds секунд. Не крадёт фокус, не зависит от ImGui.
    // rgb - цвет полоски/рамки (0xRRGGBB). Неблокирующий (свой поток).
    void ShowToast(const std::string& text, int seconds = 10, unsigned rgb = 0xE0A020) noexcept;
}

// Обычный хук:            WAVES_HOOK("CustomReadScene");
// Очень частый хук:       WAVES_HOOK_NOISY("FakeReadFile");
#define WAVES_HOOK(name)       ::wdiag::HookScope _waves_hook_scope_(name, false)
#define WAVES_HOOK_NOISY(name) ::wdiag::HookScope _waves_hook_scope_(name, true)
