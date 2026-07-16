#pragma once
// ---------------------------------------------------------------------------
// WavesDiag - лёгкая диагностика для лаунчера.
//
// Три задачи:
//   1) Проверка сигнатур (self-test): прогнать все паттерны и написать отчёт,
//      какие живы, а какие отвалились. Работает в Release, без отладчика.
//   2) Вместо MessageBox на каждую битую сигнатуру - собрать ВСЕ битые в один
//      файл (memory::PatternScan -> RecordScanFailure -> FlushScanFailures).
//   3) Лог последнего вызванного хука перед крашем (WAVES_HOOK).
//
// Как устроен (3) - надёжно к крашам:
//   - Каждый ВЫЗОВ хука (не создание!) пишется в кольцевой буфер, который
//     лежит в ФАЙЛЕ через memory-mapping (hooktrace.bin). Поэтому данные
//     оказываются на диске сразу и переживают краш, даже если ни один
//     обработчик исключений не сработал (частая беда: игра/анти-чит
//     перезатирают SetUnhandledExceptionFilter).
//   - Время каждого вызова - GetTickCount64 (чтение из shared-страницы, без
//     syscall, тайминги хуков не портит).
//   - При краше Vectored Exception Handler дополнительно рендерит удобный
//     текстовый crash_hooklog.txt (последний хук в потоке краша + история).
//   - На СЛЕДУЮЩЕМ запуске InitPersistentTrace() видит, что прошлый процесс
//     не закрылся чисто, и раскладывает прошлый hooktrace.bin в
//     last_crash_hooklog.txt - на случай, если в момент краша записать текст
//     не удалось.
//
// Файлы пишутся в GetOutputDir() (по умолчанию "<папка exe>\\WavesDiag\\").
// ---------------------------------------------------------------------------
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <string>

namespace wdiag
{
    // ---- расположение файлов диагностики ----------------------------------
    void SetOutputDir(const std::string& dir) noexcept;
    std::string GetOutputDir() noexcept;

    // ---- (2) сбор битых сигнатур ------------------------------------------
    void RecordScanFailure(const char* sigName, const char* pattern) noexcept;
    int  ScanFailureCount() noexcept;
    void FlushScanFailures() noexcept;

    // ---- (3) трасса хуков -------------------------------------------------
    // Вызвать ОДИН раз при старте (после SetOutputDir). Маппит hooktrace.bin
    // и, если прошлый запуск упал, выгружает прошлую трассу в
    // last_crash_hooklog.txt. Безопасно, если не вызвать (будет in-memory
    // буфер без персистентности).
    void InitPersistentTrace() noexcept;

    void HookEnter(const char* name) noexcept;
    void HookExit(const char* name) noexcept;

    struct HookScope
    {
        const char* n;
        explicit HookScope(const char* name) noexcept : n(name) { HookEnter(name); }
        ~HookScope() { HookExit(n); }
        HookScope(const HookScope&) = delete;
        HookScope& operator=(const HookScope&) = delete;
    };

    // Отрендерить текущую трассу в текстовый файл (ручной вызов).
    void DumpHookTrace(const std::string& filePath, const char* reason) noexcept;

    // Поставить обработчики краша (VEH + запасной unhandled-фильтр), которые
    // пишут crash_hooklog.txt с последним хуком перед крашем.
    void InstallCrashLogger() noexcept;

    // Отметить чистое завершение (в DLL_PROCESS_DETACH), чтобы следующий
    // запуск не счёл прошлый сеанс крашем.
    void MarkCleanShutdown() noexcept;
}

// Первая строка в теле детура:
//   __int64 micro::CustomReadScene(...) { WAVES_HOOK("CustomReadScene"); ... }
#define WAVES_HOOK(name) ::wdiag::HookScope _waves_hook_scope_(name)
