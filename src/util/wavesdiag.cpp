#include "wavesdiag.h"

#include <atomic>
#include <mutex>
#include <vector>
#include <string>
#include <cstdio>
#include <cstring>

namespace wdiag
{
    // ======================================================================
    //  Расположение файлов
    // ======================================================================
    static std::mutex  g_dirMtx;
    static std::string g_outDir;   // с завершающим слэшем

    static std::string DefaultOutputDir() noexcept
    {
        char buf[MAX_PATH] = { 0 };
        DWORD n = GetModuleFileNameA(nullptr, buf, MAX_PATH); // путь к игровому exe
        std::string p = (n > 0) ? std::string(buf, n) : std::string();
        size_t slash = p.find_last_of("\\/");
        std::string dir = (slash == std::string::npos) ? std::string() : p.substr(0, slash + 1);
        dir += "WavesDiag\\";
        return dir;
    }

    void SetOutputDir(const std::string& dir) noexcept
    {
        std::lock_guard<std::mutex> lk(g_dirMtx);
        g_outDir = dir;
        if (!g_outDir.empty())
        {
            char b = g_outDir.back();
            if (b != '\\' && b != '/')
                g_outDir += '\\';
        }
    }

    std::string GetOutputDir() noexcept
    {
        std::lock_guard<std::mutex> lk(g_dirMtx);
        if (g_outDir.empty())
            g_outDir = DefaultOutputDir();
        CreateDirectoryA(g_outDir.c_str(), nullptr); // no-op если уже есть
        return g_outDir;
    }

    static void NowStamp(char* out) noexcept
    {
        SYSTEMTIME st; GetLocalTime(&st);
        wsprintfA(out, "%04d-%02d-%02d %02d:%02d:%02d",
            st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    }

    // ======================================================================
    //  (2) Сбор битых сигнатур
    // ======================================================================
    struct SigFail { std::string name; std::string pattern; };
    static std::mutex           g_failMtx;
    static std::vector<SigFail> g_failures;

    void RecordScanFailure(const char* sigName, const char* pattern) noexcept
    {
        std::lock_guard<std::mutex> lk(g_failMtx);
        g_failures.push_back(SigFail{ sigName ? sigName : "<unnamed>", pattern ? pattern : "" });
    }

    int ScanFailureCount() noexcept
    {
        std::lock_guard<std::mutex> lk(g_failMtx);
        return static_cast<int>(g_failures.size());
    }

    void FlushScanFailures() noexcept
    {
        std::vector<SigFail> failures;
        {
            std::lock_guard<std::mutex> lk(g_failMtx);
            if (g_failures.empty()) return;
            failures.swap(g_failures);
        }

        std::string path = GetOutputDir() + "bad_signatures.txt";
        char stamp[32]; NowStamp(stamp);

        if (FILE* f = fopen(path.c_str(), "w"))
        {
            fprintf(f, "=== WavesDiag :: bad signatures ===\n");
            fprintf(f, "time   : %s\n", stamp);
            fprintf(f, "broken : %zu\n", failures.size());
            fprintf(f, "----------------------------------------------------\n");
            fprintf(f, "Эти сигнатуры не найдены в памяти игры (отвалились).\n");
            fprintf(f, "Обнови паттерн на сервере sign для каждой из них.\n\n");
            for (size_t i = 0; i < failures.size(); ++i)
            {
                fprintf(f, "[%zu] %s\n", i + 1, failures[i].name.c_str());
                fprintf(f, "     %s\n\n", failures[i].pattern.c_str());
            }
            fclose(f);
        }

        char msg[512];
        wsprintfA(msg, "Отвалилось сигнатур: %d\n\nСписок сохранён в файл:\n%s",
            static_cast<int>(failures.size()), path.c_str());
        MessageBoxA(nullptr, msg, "Waves::BadSignatures", MB_OK | MB_ICONWARNING);
    }

    // ======================================================================
    //  (3) Персистентная трасса хуков (memory-mapped hooktrace.bin)
    // ======================================================================
    static constexpr unsigned kRing    = 256;   // записей в кольце
    static constexpr unsigned kNameLen = 48;    // макс длина имени хука
    static constexpr unsigned kMagic   = 0x47445657; // 'WVDG'
    static constexpr unsigned kVersion = 1;

    struct PersistEntry
    {
        volatile unsigned long long seq;
        volatile DWORD              tid;
        volatile unsigned long long tick;   // GetTickCount64, мс
        volatile char               phase;  // 'E' / 'X'
        char                        name[kNameLen];
    };

    struct PersistHeader
    {
        volatile unsigned magic;
        volatile unsigned version;
        volatile unsigned ringCap;
        volatile unsigned entrySize;
        volatile unsigned long long seq;       // всего событий
        volatile DWORD    lastTid;
        volatile unsigned running;             // 1 пока процесс жив
        volatile unsigned long long startTick;
        char              lastHook[kNameLen];
        // дальше в файле идёт PersistEntry ring[kRing]
    };

    // Указатели в мапнутый файл. Если маппинг не удался - фолбэк на статический
    // буфер в памяти (без персистентности, но HookEnter продолжит работать).
    static PersistHeader* g_hdr  = nullptr;
    static PersistEntry*  g_ring = nullptr;
    static HANDLE         g_mapFile = INVALID_HANDLE_VALUE;
    static HANDLE         g_mapObj  = nullptr;

    static PersistHeader  g_fallbackHdr{};
    static PersistEntry   g_fallbackRing[kRing]{};

    static void CopyName(char* dst, const char* src) noexcept
    {
        // bounded copy, всегда 0-terminated
        unsigned i = 0;
        if (src) for (; i < kNameLen - 1 && src[i]; ++i) dst[i] = src[i];
        dst[i] = '\0';
    }

    static void UseFallbackBuffers() noexcept
    {
        g_hdr = &g_fallbackHdr;
        g_ring = g_fallbackRing;
        g_hdr->magic = kMagic; g_hdr->version = kVersion;
        g_hdr->ringCap = kRing; g_hdr->entrySize = sizeof(PersistEntry);
        g_hdr->seq = 0; g_hdr->running = 1;
        g_hdr->startTick = GetTickCount64();
        g_hdr->lastHook[0] = '\0'; g_hdr->lastTid = 0;
    }

    // Рендер прошлой (упавшей) трассы в текст, если процесс не закрылся чисто.
    static void DumpTextFromCurrent(const char* path, const char* reason, DWORD crashTid) noexcept;

    void InitPersistentTrace() noexcept
    {
        std::string binPath = GetOutputDir() + "hooktrace.bin";
        const DWORD fileSize = sizeof(PersistHeader) + kRing * sizeof(PersistEntry);

        // Сначала посмотрим на ПРОШЛЫЙ файл: если running==1, значит прошлый
        // сеанс не закрылся чисто (краш) - выгрузим его в текст до перезаписи.
        {
            HANDLE hPrev = CreateFileA(binPath.c_str(), GENERIC_READ, FILE_SHARE_READ,
                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (hPrev != INVALID_HANDLE_VALUE)
            {
                static std::vector<char> prev; prev.resize(fileSize);
                DWORD got = 0;
                if (ReadFile(hPrev, prev.data(), fileSize, &got, nullptr) && got >= sizeof(PersistHeader))
                {
                    PersistHeader* ph = reinterpret_cast<PersistHeader*>(prev.data());
                    if (ph->magic == kMagic && ph->running == 1 && ph->seq > 0)
                    {
                        // временно подставим прошлые буферы и отрендерим
                        g_hdr = ph;
                        g_ring = reinterpret_cast<PersistEntry*>(prev.data() + sizeof(PersistHeader));
                        std::string txt = GetOutputDir() + "last_crash_hooklog.txt";
                        DumpTextFromCurrent(txt.c_str(), "recovered from previous session (bin)", 0);
                        g_hdr = nullptr; g_ring = nullptr;
                    }
                }
                CloseHandle(hPrev);
            }
        }

        // Теперь создаём/пересоздаём файл под маппинг.
        g_mapFile = CreateFileA(binPath.c_str(), GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (g_mapFile == INVALID_HANDLE_VALUE) { UseFallbackBuffers(); return; }

        g_mapObj = CreateFileMappingA(g_mapFile, nullptr, PAGE_READWRITE, 0, fileSize, nullptr);
        if (!g_mapObj) { CloseHandle(g_mapFile); g_mapFile = INVALID_HANDLE_VALUE; UseFallbackBuffers(); return; }

        void* base = MapViewOfFile(g_mapObj, FILE_MAP_ALL_ACCESS, 0, 0, fileSize);
        if (!base) { CloseHandle(g_mapObj); g_mapObj = nullptr; CloseHandle(g_mapFile); g_mapFile = INVALID_HANDLE_VALUE; UseFallbackBuffers(); return; }

        memset(base, 0, fileSize);
        g_hdr = reinterpret_cast<PersistHeader*>(base);
        g_ring = reinterpret_cast<PersistEntry*>(reinterpret_cast<char*>(base) + sizeof(PersistHeader));

        g_hdr->magic = kMagic; g_hdr->version = kVersion;
        g_hdr->ringCap = kRing; g_hdr->entrySize = sizeof(PersistEntry);
        g_hdr->seq = 0; g_hdr->running = 1;         // помечаем "процесс жив"
        g_hdr->startTick = GetTickCount64();
        g_hdr->lastHook[0] = '\0'; g_hdr->lastTid = 0;
    }

    static inline PersistHeader* Hdr() noexcept
    {
        if (!g_hdr) UseFallbackBuffers();
        return g_hdr;
    }

    void HookEnter(const char* name) noexcept
    {
        PersistHeader* hdr = Hdr();
        unsigned long long s = static_cast<unsigned long long>(
            InterlockedIncrement64(reinterpret_cast<volatile LONG64*>(&hdr->seq))) - 1;
        PersistEntry& e = g_ring[s % kRing];
        e.seq   = s;
        e.tid   = GetCurrentThreadId();
        e.tick  = GetTickCount64();     // дёшево, из shared-страницы
        e.phase = 'E';
        CopyName(e.name, name);

        hdr->lastTid = e.tid;
        CopyName(const_cast<char*>(hdr->lastHook), name);
    }

    void HookExit(const char* name) noexcept
    {
        PersistHeader* hdr = Hdr();
        unsigned long long s = static_cast<unsigned long long>(
            InterlockedIncrement64(reinterpret_cast<volatile LONG64*>(&hdr->seq))) - 1;
        PersistEntry& e = g_ring[s % kRing];
        e.seq   = s;
        e.tid   = GetCurrentThreadId();
        e.tick  = GetTickCount64();
        e.phase = 'X';
        CopyName(e.name, name);
    }

    void MarkCleanShutdown() noexcept
    {
        if (g_hdr) g_hdr->running = 0;   // следующий запуск не сочтёт это крашем
    }

    // ---- рендер трассы в текст -------------------------------------------
    static void RawWrite(HANDLE h, const char* s) noexcept
    {
        DWORD written = 0;
        WriteFile(h, s, lstrlenA(s), &written, nullptr);
    }

    static void DumpTextFromCurrent(const char* path, const char* reason, DWORD crashTid) noexcept
    {
        PersistHeader* hdr = g_hdr;
        PersistEntry*  ring = g_ring;
        if (!hdr || !ring) return;

        HANDLE h = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ,
            nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) return;

        char line[600];
        char stamp[32]; NowStamp(stamp);

        unsigned long long cur = hdr->seq;
        unsigned long long start = (cur > (unsigned long long)kRing) ? cur - kRing : 0;
        unsigned long long nowTick = GetTickCount64();

        // подозреваемый: последний ВХОД (E) в потоке краша
        const char* suspect = nullptr;
        char suspectBuf[kNameLen] = { 0 };
        if (crashTid != 0)
        {
            for (unsigned long long i = cur; i > start; --i)
            {
                PersistEntry& e = ring[(i - 1) % kRing];
                if (e.seq != (i - 1)) continue;
                if (e.tid == crashTid && e.phase == 'E')
                {
                    CopyName(suspectBuf, e.name); suspect = suspectBuf; break;
                }
            }
        }

        RawWrite(h, "=== WavesDiag :: hook trace ===\r\n");
        wsprintfA(line, "time   : %s\r\n", stamp);                             RawWrite(h, line);
        wsprintfA(line, "reason : %s\r\n", reason ? reason : "(manual)");      RawWrite(h, line);
        wsprintfA(line, "crash thread : %lu\r\n", crashTid);                   RawWrite(h, line);

        char lastCopy[kNameLen]; CopyName(lastCopy, const_cast<const char*>(hdr->lastHook));
        wsprintfA(line, "last hook (any thread) : %s (thread %lu)\r\n",
            lastCopy[0] ? lastCopy : "(none)", hdr->lastTid);                  RawWrite(h, line);

        if (crashTid != 0)
        {
            wsprintfA(line, ">>> SUSPECT (last hook entered on crash thread): %s\r\n",
                suspect ? suspect : "(none - краш не внутри хука?)");          RawWrite(h, line);
        }
        RawWrite(h, "----------------------------------------------------\r\n");
        RawWrite(h, "История вызовов (старые -> новые). E=вход, X=выход.\r\n");
        RawWrite(h, "'-N ms' = сколько мс назад до дампа был вызов.\r\n");
        RawWrite(h, "'*' помечает поток краша. E без последующего X - подозреваемый.\r\n\r\n");

        for (unsigned long long i = start; i < cur; ++i)
        {
            PersistEntry& e = ring[i % kRing];
            if (e.seq != i) continue; // перезаписано параллельно

            long age = (long)((nowTick >= e.tick) ? (nowTick - e.tick) : 0);
            char nm[kNameLen]; CopyName(nm, e.name);
            char mark = (crashTid != 0 && e.tid == crashTid) ? '*' : ' ';
            wsprintfA(line, "%c #%lu  -%ld ms  [t%lu]  %c  %s\r\n",
                mark, (unsigned long)e.seq, age, e.tid, e.phase, nm[0] ? nm : "?");
            RawWrite(h, line);
        }

        FlushFileBuffers(h);
        CloseHandle(h);
    }

    void DumpHookTrace(const std::string& filePath, const char* reason) noexcept
    {
        DumpTextFromCurrent(filePath.c_str(), reason, 0);
    }

    // ======================================================================
    //  Обработчики краша
    //  VEH срабатывает первым (до SEH/__except и top-level фильтра), поэтому
    //  надёжнее, чем SetUnhandledExceptionFilter, который игра часто затирает.
    // ======================================================================
    static char g_crashPath[520] = { 0 };
    static LPTOP_LEVEL_EXCEPTION_FILTER g_prevFilter = nullptr;
    static thread_local bool t_inDump = false;

    static bool IsFatalCode(DWORD code) noexcept
    {
        switch (code)
        {
        case EXCEPTION_ACCESS_VIOLATION:
        case EXCEPTION_STACK_OVERFLOW:
        case EXCEPTION_ILLEGAL_INSTRUCTION:
        case EXCEPTION_PRIV_INSTRUCTION:
        case EXCEPTION_INT_DIVIDE_BY_ZERO:
        case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
        case EXCEPTION_NONCONTINUABLE_EXCEPTION:
        case EXCEPTION_INVALID_DISPOSITION:
        case EXCEPTION_DATATYPE_MISALIGNMENT:
        case 0xC0000409: // STATUS_STACK_BUFFER_OVERRUN / __fastfail (/GS)
        case 0xC0000374: // STATUS_HEAP_CORRUPTION
            return true;
        default:
            return false; // breakpoint/single-step/C++ throw и пр. игнорим
        }
    }

    static void WriteCrashDump(EXCEPTION_POINTERS* ep, const char* origin) noexcept
    {
        if (t_inDump) return;            // фолт внутри самого дампа
        t_inDump = true;

        char reason[256];
        DWORD code = ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionCode : 0;
        void* addr = ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionAddress : nullptr;
        wsprintfA(reason, "CRASH code=0x%08lX at 0x%p (%s)", code, addr, origin);

        DumpTextFromCurrent(g_crashPath, reason, GetCurrentThreadId());

        // гарантируем, что мапнутый bin тоже сброшен на диск
        if (g_hdr)
            FlushViewOfFile(g_hdr, 0);

        t_inDump = false;
    }

    static LONG WINAPI CrashVeh(EXCEPTION_POINTERS* ep) noexcept
    {
        if (ep && ep->ExceptionRecord && IsFatalCode(ep->ExceptionRecord->ExceptionCode))
            WriteCrashDump(ep, "VEH");
        return EXCEPTION_CONTINUE_SEARCH;   // не мешаем нормальной обработке
    }

    static LONG WINAPI CrashFilter(EXCEPTION_POINTERS* ep) noexcept
    {
        WriteCrashDump(ep, "unhandled-filter");
        if (g_prevFilter) return g_prevFilter(ep);
        return EXCEPTION_CONTINUE_SEARCH;
    }

    void InstallCrashLogger() noexcept
    {
        std::string path = GetOutputDir() + "crash_hooklog.txt";
        lstrcpynA(g_crashPath, path.c_str(), sizeof(g_crashPath));

        AddVectoredExceptionHandler(1, &CrashVeh);                // основной путь
        g_prevFilter = SetUnhandledExceptionFilter(&CrashFilter); // запасной
    }
}
