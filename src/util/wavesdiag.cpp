#include "wavesdiag.h"

#include <atomic>
#include <mutex>
#include <vector>
#include <string>
#include <cstdio>
#include <cstring>
#include <thread>

namespace wdiag
{
    // ======================================================================
    //  Расположение файлов
    // ======================================================================
    static std::mutex  g_dirMtx;
    static std::string g_outDir;

    static std::string DefaultOutputDir() noexcept
    {
        char buf[MAX_PATH] = { 0 };
        DWORD n = GetModuleFileNameA(nullptr, buf, MAX_PATH);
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
            if (b != '\\' && b != '/') g_outDir += '\\';
        }
    }

    std::string GetOutputDir() noexcept
    {
        std::lock_guard<std::mutex> lk(g_dirMtx);
        if (g_outDir.empty()) g_outDir = DefaultOutputDir();
        CreateDirectoryA(g_outDir.c_str(), nullptr);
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
            fprintf(f, "These signatures were not found in game memory (broken).\n");
            fprintf(f, "Update the pattern on the sign server for each of them.\n\n");
            for (size_t i = 0; i < failures.size(); ++i)
            {
                fprintf(f, "[%zu] %s\n", i + 1, failures[i].name.c_str());
                fprintf(f, "     %s\n\n", failures[i].pattern.c_str());
            }
            fclose(f);
        }

        char msg[512];
        wsprintfA(msg, "Broken signatures: %d\n\nList saved to file:\n%s",
            static_cast<int>(failures.size()), path.c_str());
        MessageBoxA(nullptr, msg, "Waves::BadSignatures", MB_OK | MB_ICONWARNING);
    }

    // ======================================================================
    //  (3) Персистентная трасса хуков (memory-mapped hooktrace.bin)
    //      Два кольца: main (редкие важные хуки) и noisy (частые file/dealloc).
    // ======================================================================
    static constexpr unsigned kRingMain  = 256;
    static constexpr unsigned kRingNoisy = 64;
    static constexpr unsigned kNameLen   = 96;
    static constexpr unsigned kMagic     = 0x47445657; // 'WVDG'
    static constexpr unsigned kVersion   = 4;

    struct PersistEntry
    {
        volatile unsigned long long seq;    // индекс в своём кольце
        volatile unsigned long long order;  // ГЛОБАЛЬНЫЙ порядок (оба кольца) - для recency
        volatile DWORD              tid;
        volatile unsigned long long tick;   // GetTickCount64, мс
        volatile char               phase;  // 'E' / 'X'
        char                        name[kNameLen];
    };

    struct PersistHeader
    {
        volatile unsigned magic;
        volatile unsigned version;
        volatile unsigned entrySize;
        volatile unsigned ringMainCap;
        volatile unsigned ringNoisyCap;
        volatile unsigned running;
        volatile unsigned long long seqMain;
        volatile unsigned long long seqNoisy;
        volatile unsigned long long seqOrder;   // общий счётчик порядка
        volatile unsigned long long startTick;
        volatile DWORD    lastTid;
        volatile unsigned _pad;
        char              lastHook[kNameLen];
        // дальше: PersistEntry mainRing[kRingMain], затем noisyRing[kRingNoisy]
    };

    static PersistHeader* g_hdr       = nullptr;
    static PersistEntry*  g_ringMain  = nullptr;
    static PersistEntry*  g_ringNoisy = nullptr;
    static HANDLE         g_mapFile   = INVALID_HANDLE_VALUE;
    static HANDLE         g_mapObj    = nullptr;

    // фолбэк без персистентности
    static PersistHeader  g_fbHdr{};
    static PersistEntry   g_fbMain[kRingMain]{};
    static PersistEntry   g_fbNoisy[kRingNoisy]{};

    static void CopyName(char* dst, const char* src) noexcept
    {
        unsigned i = 0;
        if (src) for (; i < kNameLen - 1 && src[i]; ++i) dst[i] = src[i];
        dst[i] = '\0';
    }

    static void InitHeaderFields(PersistHeader* h) noexcept
    {
        h->magic = kMagic; h->version = kVersion;
        h->entrySize = sizeof(PersistEntry);
        h->ringMainCap = kRingMain; h->ringNoisyCap = kRingNoisy;
        h->running = 1;
        h->seqMain = 0; h->seqNoisy = 0; h->seqOrder = 0;
        h->startTick = GetTickCount64();
        h->lastTid = 0; h->lastHook[0] = '\0';
    }

    static void UseFallback() noexcept
    {
        g_hdr = &g_fbHdr; g_ringMain = g_fbMain; g_ringNoisy = g_fbNoisy;
        InitHeaderFields(g_hdr);
    }

    static void DumpTextFrom(PersistHeader* hdr, PersistEntry* mainR, PersistEntry* noisyR,
        const char* path, const char* reason, DWORD crashTid, EXCEPTION_POINTERS* ep = nullptr) noexcept;

    void InitPersistentTrace() noexcept
    {
        std::string binPath = GetOutputDir() + "hooktrace.bin";
        const DWORD fileSize = sizeof(PersistHeader)
            + kRingMain * sizeof(PersistEntry)
            + kRingNoisy * sizeof(PersistEntry);

        // Разбор прошлого файла: если running==1 - прошлый сеанс упал.
        {
            HANDLE hPrev = CreateFileA(binPath.c_str(), GENERIC_READ, FILE_SHARE_READ,
                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (hPrev != INVALID_HANDLE_VALUE)
            {
                static std::vector<char> prev; prev.resize(fileSize);
                DWORD got = 0;
                if (ReadFile(hPrev, prev.data(), fileSize, &got, nullptr) && got == fileSize)
                {
                    PersistHeader* ph = reinterpret_cast<PersistHeader*>(prev.data());
                    if (ph->magic == kMagic && ph->version == kVersion &&
                        ph->running == 1 && (ph->seqMain > 0 || ph->seqNoisy > 0))
                    {
                        PersistEntry* pm = reinterpret_cast<PersistEntry*>(prev.data() + sizeof(PersistHeader));
                        PersistEntry* pn = pm + kRingMain;
                        std::string txt = GetOutputDir() + "last_crash_hooklog.txt";
                        DumpTextFrom(ph, pm, pn, txt.c_str(), "recovered from previous session (bin)", 0);
                    }
                }
                CloseHandle(hPrev);
            }
        }

        g_mapFile = CreateFileA(binPath.c_str(), GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (g_mapFile == INVALID_HANDLE_VALUE) { UseFallback(); return; }

        g_mapObj = CreateFileMappingA(g_mapFile, nullptr, PAGE_READWRITE, 0, fileSize, nullptr);
        if (!g_mapObj) { CloseHandle(g_mapFile); g_mapFile = INVALID_HANDLE_VALUE; UseFallback(); return; }

        void* base = MapViewOfFile(g_mapObj, FILE_MAP_ALL_ACCESS, 0, 0, fileSize);
        if (!base) { CloseHandle(g_mapObj); g_mapObj = nullptr; CloseHandle(g_mapFile); g_mapFile = INVALID_HANDLE_VALUE; UseFallback(); return; }

        memset(base, 0, fileSize);
        g_hdr = reinterpret_cast<PersistHeader*>(base);
        g_ringMain = reinterpret_cast<PersistEntry*>(reinterpret_cast<char*>(base) + sizeof(PersistHeader));
        g_ringNoisy = g_ringMain + kRingMain;
        InitHeaderFields(g_hdr);
    }

    static inline PersistHeader* Hdr() noexcept
    {
        if (!g_hdr) UseFallback();
        return g_hdr;
    }

    static void RecordInto(PersistHeader* hdr, PersistEntry* ring, unsigned cap,
        volatile unsigned long long* seqCtr, const char* name, char phase) noexcept
    {
        unsigned long long s = static_cast<unsigned long long>(
            InterlockedIncrement64(reinterpret_cast<volatile LONG64*>(seqCtr))) - 1;
        unsigned long long ord = static_cast<unsigned long long>(
            InterlockedIncrement64(reinterpret_cast<volatile LONG64*>(&hdr->seqOrder)));
        PersistEntry& e = ring[s % cap];
        e.seq  = s;
        e.order = ord;
        e.tid  = GetCurrentThreadId();
        e.tick = GetTickCount64();
        e.phase = phase;
        CopyName(e.name, name);
    }

    void HookEnter(const char* name, bool noisy) noexcept
    {
        PersistHeader* hdr = Hdr();
        if (noisy) RecordInto(hdr, g_ringNoisy, kRingNoisy, &hdr->seqNoisy, name, 'E');
        else       RecordInto(hdr, g_ringMain,  kRingMain,  &hdr->seqMain,  name, 'E');
        hdr->lastTid = GetCurrentThreadId();
        CopyName(const_cast<char*>(hdr->lastHook), name);
    }

    void HookExit(const char* name, bool noisy) noexcept
    {
        PersistHeader* hdr = Hdr();
        if (noisy) RecordInto(hdr, g_ringNoisy, kRingNoisy, &hdr->seqNoisy, name, 'X');
        else       RecordInto(hdr, g_ringMain,  kRingMain,  &hdr->seqMain,  name, 'X');
    }

    void MarkCleanShutdown() noexcept
    {
        if (g_hdr) g_hdr->running = 0;
    }

    // ---- рендер трассы в текст -------------------------------------------
    static void RawWrite(HANDLE h, const char* s) noexcept
    {
        DWORD written = 0; WriteFile(h, s, lstrlenA(s), &written, nullptr);
    }

    // ищет в кольце последний E для crashTid, обновляет best по глобальному order
    static void ScanSuspect(PersistEntry* ring, unsigned cap, unsigned long long cur,
        DWORD crashTid, unsigned long long& bestOrder, char* bestName) noexcept
    {
        unsigned long long start = (cur > cap) ? cur - cap : 0;
        for (unsigned long long i = cur; i > start; --i)
        {
            PersistEntry& e = ring[(i - 1) % cap];
            if (e.seq != (i - 1)) continue;
            if (e.tid == crashTid && e.phase == 'E')
            {
                if (e.order > bestOrder) { bestOrder = e.order; CopyName(bestName, e.name); }
                break; // самый свежий E в этом кольце найден
            }
        }
    }

    static void WriteRing(HANDLE h, const char* title, PersistEntry* ring, unsigned cap,
        unsigned long long cur, unsigned long long nowTick, DWORD crashTid) noexcept
    {
        char line[600];
        wsprintfA(line, "--- %s ---\r\n", title); RawWrite(h, line);
        unsigned long long start = (cur > cap) ? cur - cap : 0;
        for (unsigned long long i = start; i < cur; ++i)
        {
            PersistEntry& e = ring[i % cap];
            if (e.seq != i) continue;
            long age = (long)((nowTick >= e.tick) ? (nowTick - e.tick) : 0);
            char nm[kNameLen]; CopyName(nm, e.name);
            char mark = (crashTid != 0 && e.tid == crashTid) ? '*' : ' ';
            wsprintfA(line, "%c #%lu  -%ld ms  [t%lu]  %c  %s\r\n",
                mark, (unsigned long)e.seq, age, e.tid, e.phase, nm[0] ? nm : "?");
            RawWrite(h, line);
        }
        RawWrite(h, "\r\n");
    }

    static void WriteExceptionDetails(HANDLE h, EXCEPTION_POINTERS* ep) noexcept
    {
        if (!ep || !ep->ExceptionRecord) return;
        char buf[512];
        EXCEPTION_RECORD* er = ep->ExceptionRecord;
        CONTEXT* ctx = ep->ContextRecord;

        HMODULE hMod = nullptr;
        char modName[MAX_PATH] = "unknown";
        uintptr_t modBase = 0;
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            (LPCSTR)er->ExceptionAddress, &hMod) && hMod)
        {
            modBase = (uintptr_t)hMod;
            GetModuleFileNameA(hMod, modName, MAX_PATH);
            const char* slash = strrchr(modName, '\\');
            if (!slash) slash = strrchr(modName, '/');
            if (slash) memmove(modName, slash + 1, strlen(slash + 1) + 1);
        }

        uintptr_t rva = (uintptr_t)er->ExceptionAddress - modBase;
        wsprintfA(buf, "\r\n=== Crash Location ===\r\nModule : %s + 0x%IX (Base: 0x%p, Addr: 0x%p)\r\n",
            modName, (size_t)rva, (void*)modBase, er->ExceptionAddress);
        RawWrite(h, buf);

        if (er->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && er->NumberParameters >= 2)
        {
            const char* op = (er->ExceptionInformation[0] == 0) ? "READ" :
                             (er->ExceptionInformation[0] == 1) ? "WRITE" :
                             (er->ExceptionInformation[0] == 8) ? "EXECUTE" : "ACCESS";
            wsprintfA(buf, "Access Violation: %s at invalid memory address 0x%p\r\n",
                op, (void*)er->ExceptionInformation[1]);
            RawWrite(h, buf);
        }

        if (ctx)
        {
            RawWrite(h, "\r\n=== CPU Registers ===\r\n");
#if defined(_WIN64) || defined(_M_X64) || defined(__x86_64__)
            wsprintfA(buf, "RIP: 0x%016I64X   RSP: 0x%016I64X   RBP: 0x%016I64X\r\n", ctx->Rip, ctx->Rsp, ctx->Rbp); RawWrite(h, buf);
            wsprintfA(buf, "RAX: 0x%016I64X   RBX: 0x%016I64X   RCX: 0x%016I64X\r\n", ctx->Rax, ctx->Rbx, ctx->Rcx); RawWrite(h, buf);
            wsprintfA(buf, "RDX: 0x%016I64X   RSI: 0x%016I64X   RDI: 0x%016I64X\r\n", ctx->Rdx, ctx->Rsi, ctx->Rdi); RawWrite(h, buf);
            wsprintfA(buf, "R8 : 0x%016I64X   R9 : 0x%016I64X   R10: 0x%016I64X\r\n", ctx->R8, ctx->R9, ctx->R10); RawWrite(h, buf);
            wsprintfA(buf, "R11: 0x%016I64X   R12: 0x%016I64X   R13: 0x%016I64X\r\n", ctx->R11, ctx->R12, ctx->R13); RawWrite(h, buf);
            wsprintfA(buf, "R14: 0x%016I64X   R15: 0x%016I64X\r\n", ctx->R14, ctx->R15); RawWrite(h, buf);

            RawWrite(h, "\r\n=== Stack Return Addresses (RSP) ===\r\n");
            uintptr_t* stackPtr = (uintptr_t*)ctx->Rsp;
            for (int i = 0; i < 20; ++i)
            {
#ifndef _MSC_VER
                // GCC/MinGW не поддерживает SEH-ключевые слова __try/__except.
                // Приближаем защиту чтения стека проверкой доступности памяти.
                if (IsBadReadPtr((const void*)&stackPtr[i], sizeof(uintptr_t))) break;
#endif
#ifdef _MSC_VER
                __try {
#endif
                    uintptr_t val = stackPtr[i];
                    HMODULE retMod = nullptr;
                    char retModName[MAX_PATH] = "";
                    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                        (LPCSTR)val, &retMod) && retMod)
                    {
                        GetModuleFileNameA(retMod, retModName, MAX_PATH);
                        const char* s = strrchr(retModName, '\\');
                        if (!s) s = strrchr(retModName, '/');
                        if (s) memmove(retModName, s + 1, strlen(s + 1) + 1);
                        wsprintfA(buf, "  [RSP+%02d*8] 0x%016I64X  (%s + 0x%IX)\r\n", i, (unsigned long long)val, retModName, (size_t)(val - (uintptr_t)retMod));
                    }
                    else {
                        wsprintfA(buf, "  [RSP+%02d*8] 0x%016I64X\r\n", i, (unsigned long long)val);
                    }
                    RawWrite(h, buf);
#ifdef _MSC_VER
                }
                __except (EXCEPTION_EXECUTE_HANDLER) {
                    break;
                }
#endif
            }
#endif
        }
        RawWrite(h, "\r\n");
    }

    static void DumpTextFrom(PersistHeader* hdr, PersistEntry* mainR, PersistEntry* noisyR,
        const char* path, const char* reason, DWORD crashTid, EXCEPTION_POINTERS* ep) noexcept
    {
        if (!hdr || !mainR || !noisyR) return;

        HANDLE h = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ,
            nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) return;

        char line[600];
        char stamp[32]; NowStamp(stamp);
        unsigned long long nowTick = GetTickCount64();
        unsigned long long curMain = hdr->seqMain;
        unsigned long long curNoisy = hdr->seqNoisy;

        // подозреваемый: самый свежий E в потоке краша из ОБОИХ колец
        char suspect[kNameLen] = { 0 };
        if (crashTid != 0)
        {
            unsigned long long best = 0;
            ScanSuspect(mainR,  kRingMain,  curMain,  crashTid, best, suspect);
            ScanSuspect(noisyR, kRingNoisy, curNoisy, crashTid, best, suspect);
        }

        RawWrite(h, "=== WavesDiag :: hook trace ===\r\n");
        wsprintfA(line, "time   : %s\r\n", stamp);                        RawWrite(h, line);
        wsprintfA(line, "reason : %s\r\n", reason ? reason : "(manual)"); RawWrite(h, line);
        wsprintfA(line, "crash thread : %lu\r\n", crashTid);             RawWrite(h, line);

        char lastCopy[kNameLen]; CopyName(lastCopy, const_cast<const char*>(hdr->lastHook));
        wsprintfA(line, "last hook (any thread) : %s (thread %lu)\r\n",
            lastCopy[0] ? lastCopy : "(none)", hdr->lastTid);            RawWrite(h, line);

        if (crashTid != 0)
        {
            wsprintfA(line, ">>> SUSPECT (last hook entered on crash thread): %s\r\n",
                suspect[0] ? suspect : "(none - crash not inside a hook?)");  RawWrite(h, line);
        }

        WriteExceptionDetails(h, ep);

        RawWrite(h, "----------------------------------------------------\r\n");
        RawWrite(h, "E=enter, X=exit. '-N ms' = how many ms before this dump.\r\n");
        RawWrite(h, "'*' = crash thread. E without a following X is the suspect.\r\n\r\n");

        WriteRing(h, "MAIN (important hooks: gameloop, lua, spawn, editor...)",
            mainR, kRingMain, curMain, nowTick, crashTid);
        WriteRing(h, "NOISY (frequent: file reads, deallocators)",
            noisyR, kRingNoisy, curNoisy, nowTick, crashTid);

        FlushFileBuffers(h);
        CloseHandle(h);
    }

    void DumpHookTrace(const std::string& filePath, const char* reason) noexcept
    {
        DumpTextFrom(g_hdr, g_ringMain, g_ringNoisy, filePath.c_str(), reason, 0, nullptr);
    }

    // ======================================================================
    //  Обработчики краша (VEH основной + unhandled запасной)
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
        case 0xC0000409: // STATUS_STACK_BUFFER_OVERRUN / __fastfail
        case 0xC0000374: // STATUS_HEAP_CORRUPTION
            return true;
        default:
            return false;
        }
    }

    static void WriteCrashDump(EXCEPTION_POINTERS* ep, const char* origin) noexcept
    {
        if (t_inDump) return;
        t_inDump = true;

        char reason[256];
        DWORD code = ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionCode : 0;
        void* addr = ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionAddress : nullptr;
        wsprintfA(reason, "CRASH code=0x%08lX at 0x%p (%s)", code, addr, origin);

        DumpTextFrom(g_hdr, g_ringMain, g_ringNoisy, g_crashPath, reason, GetCurrentThreadId(), ep);
        if (g_hdr) FlushViewOfFile(g_hdr, 0);
        t_inDump = false;
    }

    static LONG WINAPI CrashVeh(EXCEPTION_POINTERS* ep) noexcept
    {
        if (ep && ep->ExceptionRecord && IsFatalCode(ep->ExceptionRecord->ExceptionCode))
            WriteCrashDump(ep, "VEH");
        return EXCEPTION_CONTINUE_SEARCH;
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
        AddVectoredExceptionHandler(1, &CrashVeh);
        g_prevFilter = SetUnhandledExceptionFilter(&CrashFilter);
    }

    // ======================================================================
    //  (4) Внутриигровой тост (layered GDI окно, свой поток и msg-loop)
    // ======================================================================
    static const char* kToastClass = "WavesDiagToast";
    static std::atomic<int>  g_toastCount{ 0 };
    static std::atomic<bool> g_toastClassReg{ false };

    struct ToastData { std::string text; unsigned rgb; int seconds; };

    static LRESULT CALLBACK ToastWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) noexcept
    {
        if (msg == WM_CREATE)
        {
            auto* cs = reinterpret_cast<CREATESTRUCTA*>(lp);
            SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
            SetTimer(hwnd, 1, static_cast<UINT>(reinterpret_cast<ToastData*>(cs->lpCreateParams)->seconds) * 1000, nullptr);
            return 0;
        }
        if (msg == WM_TIMER) { DestroyWindow(hwnd); return 0; }
        if (msg == WM_PAINT)
        {
            auto* td = reinterpret_cast<ToastData*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
            PAINTSTRUCT ps; HDC dc = BeginPaint(hwnd, &ps);
            RECT rc; GetClientRect(hwnd, &rc);

            HBRUSH bg = CreateSolidBrush(RGB(24, 24, 28));
            FillRect(dc, &rc, bg); DeleteObject(bg);

            // цветная полоса слева
            RECT bar = rc; bar.right = bar.left + 5;
            unsigned rgb = td ? td->rgb : 0xE0A020;
            HBRUSH barBr = CreateSolidBrush(RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF));
            FillRect(dc, &bar, barBr); DeleteObject(barBr);

            HFONT font = CreateFontA(-16, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");
            HGDIOBJ oldF = SelectObject(dc, font);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, RGB(240, 240, 240));
            RECT txt = rc; txt.left += 16; txt.right -= 12; txt.top += 10; txt.bottom -= 10;
            if (td) DrawTextA(dc, td->text.c_str(), -1, &txt, DT_WORDBREAK | DT_NOPREFIX);
            SelectObject(dc, oldF); DeleteObject(font);

            EndPaint(hwnd, &ps);
            return 0;
        }
        if (msg == WM_NCDESTROY)
        {
            auto* td = reinterpret_cast<ToastData*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
            delete td;
            g_toastCount.fetch_sub(1);
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcA(hwnd, msg, wp, lp);
    }

    static void ToastThread(ToastData* td) noexcept
    {
        if (!g_toastClassReg.exchange(true))
        {
            WNDCLASSA wc = {};
            wc.lpfnWndProc = ToastWndProc;
            wc.hInstance = GetModuleHandleA(nullptr);
            wc.lpszClassName = kToastClass;
            wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
            RegisterClassA(&wc);
        }

        const int W = 460, H = 96, margin = 16, gap = 10;
        int slot = g_toastCount.fetch_add(1);

        RECT wa = {}; SystemParametersInfoA(SPI_GETWORKAREA, 0, &wa, 0);
        int x = wa.right - W - margin;
        int y = wa.top + margin + slot * (H + gap);

        HWND hwnd = CreateWindowExA(
            WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
            kToastClass, "", WS_POPUP,
            x, y, W, H, nullptr, nullptr, GetModuleHandleA(nullptr), td);
        if (!hwnd) { delete td; g_toastCount.fetch_sub(1); return; }

        SetLayeredWindowAttributes(hwnd, 0, 235, LWA_ALPHA);
        ShowWindow(hwnd, SW_SHOWNOACTIVATE);
        UpdateWindow(hwnd);

        MSG m;
        while (GetMessageA(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageA(&m); }
    }

    void ShowToast(const std::string& text, int seconds, unsigned rgb) noexcept
    {
        auto* td = new ToastData{ text, rgb, seconds > 0 ? seconds : 10 };
        std::thread(ToastThread, td).detach();
    }
}
