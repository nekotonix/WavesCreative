#pragma once
// Plays an mp4 that is embedded into this DLL (RCDATA resource IDR_TRIGGER_VIDEO)
// as a top-most overlay positioned over a host-process window whose client width
// is greater than kMinWidth. Fires exactly once per process lifetime.
//
// Playback uses the Media Foundation MFPlay API (IMFPMediaPlayer). The single
// entry point MFPCreateMediaPlayer is resolved dynamically from mf.dll so we do
// not need an import library for it; only mfplat.lib / ole32.lib are linked.

#include <Windows.h>
#include <mfplay.h>
#include <mfapi.h>
#include <thread>
#include <atomic>
#include <string>

#if defined(_MSC_VER)
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "ole32.lib")
#endif

// Must stay in sync with the id used in video.rc
#define IDR_TRIGGER_VIDEO 200

namespace VideoOverlay {

    inline std::atomic<bool> g_triggered{ false };
    inline constexpr long kMinWidth = 1600; // client width must be strictly greater

    // GUIDs defined locally so the code builds identically under MSVC and
    // MinGW/GCC (which has no __uuidof) without needing mfuuid as an import lib.
    static const GUID kIID_IUnknown =
        { 0x00000000, 0x0000, 0x0000, { 0xc0,0x00,0x00,0x00,0x00,0x00,0x00,0x46 } };
    static const GUID kIID_IMFPMediaPlayerCallback =
        { 0x766c8ffb, 0x5fdb, 0x4fea, { 0xa2,0x8d,0xb9,0x12,0x99,0x6f,0x51,0xbd } };

    // ------------------------------------------------------------------
    // MFPlay event callback: closes the overlay window when playback ends.
    // ------------------------------------------------------------------
    class PlayerCallback : public IMFPMediaPlayerCallback {
        long m_ref = 1;
        HWND m_hwnd = nullptr;
    public:
        explicit PlayerCallback(HWND hwnd) : m_hwnd(hwnd) {}

        STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
            if (!ppv) return E_POINTER;
            if (IsEqualGUID(riid, kIID_IUnknown) || IsEqualGUID(riid, kIID_IMFPMediaPlayerCallback)) {
                *ppv = static_cast<IMFPMediaPlayerCallback*>(this);
                AddRef();
                return S_OK;
            }
            *ppv = nullptr;
            return E_NOINTERFACE;
        }
        STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_ref); }
        STDMETHODIMP_(ULONG) Release() override {
            long r = InterlockedDecrement(&m_ref);
            if (r == 0) delete this;
            return r;
        }
        STDMETHODIMP_(void) OnMediaPlayerEvent(MFP_EVENT_HEADER* pEventHeader) override {
            if (!pEventHeader) return;
            switch (pEventHeader->eEventType) {
            case MFP_EVENT_TYPE_PLAYBACK_ENDED:
            case MFP_EVENT_TYPE_ERROR:
                if (m_hwnd) PostMessageW(m_hwnd, WM_CLOSE, 0, 0);
                break;
            default:
                break;
            }
        }
    };

    inline LRESULT CALLBACK OverlayWndProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
        switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(h, &ps);
            RECT rc; GetClientRect(h, &rc);
            FillRect(hdc, &rc, reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
            EndPaint(h, &ps);
            return 0;
        }
        case WM_CLOSE:
            DestroyWindow(h);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(h, msg, w, l);
    }

    // Writes the embedded mp4 to %TEMP%\ntk_trigger.mp4 and returns its path.
    inline std::wstring ExtractVideoToTemp(HMODULE mod) {
        HRSRC hRes = FindResourceW(mod, MAKEINTRESOURCEW(IDR_TRIGGER_VIDEO), RT_RCDATA);
        if (!hRes) return L"";
        DWORD size = SizeofResource(mod, hRes);
        HGLOBAL hData = LoadResource(mod, hRes);
        if (!hData || size == 0) return L"";
        void* p = LockResource(hData);
        if (!p) return L"";

        wchar_t tmp[MAX_PATH];
        if (!GetTempPathW(MAX_PATH, tmp)) return L"";
        std::wstring path = std::wstring(tmp) + L"ntk_trigger.mp4";

        HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
            CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, nullptr);
        if (f == INVALID_HANDLE_VALUE) return L"";
        DWORD written = 0;
        BOOL ok = WriteFile(f, p, size, &written, nullptr);
        CloseHandle(f);
        if (!ok || written != size) return L"";
        return path;
    }

    inline void PlayOverlay(HMODULE mod, HWND target) {
        std::wstring videoPath = ExtractVideoToTemp(mod);
        if (videoPath.empty()) return;

        RECT rc{ 0, 0, 1280, 720 };
        GetWindowRect(target, &rc);
        int x = rc.left, y = rc.top;
        int wdt = rc.right - rc.left, hgt = rc.bottom - rc.top;
        if (wdt <= 0 || hgt <= 0) { x = CW_USEDEFAULT; y = CW_USEDEFAULT; wdt = 1280; hgt = 720; }

        if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return;
        if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_LITE))) { CoUninitialize(); return; }

        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = OverlayWndProc;
        wc.hInstance = mod;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
        wc.lpszClassName = L"NtkVideoOverlay";
        RegisterClassExW(&wc);

        HWND overlay = CreateWindowExW(
            WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            wc.lpszClassName, L"", WS_POPUP,
            x, y, wdt, hgt, nullptr, nullptr, mod, nullptr);
        if (!overlay) {
            UnregisterClassW(wc.lpszClassName, mod);
            MFShutdown();
            CoUninitialize();
            return;
        }

        SetWindowPos(overlay, HWND_TOPMOST, x, y, wdt, hgt, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        ShowWindow(overlay, SW_SHOWNOACTIVATE);
        UpdateWindow(overlay);

        // Resolve MFPCreateMediaPlayer from mf.dll (avoids an import-lib dependency).
        using PFN_MFPCreate = HRESULT(STDAPICALLTYPE*)(LPCWSTR, BOOL, MFP_CREATION_OPTIONS,
            IMFPMediaPlayerCallback*, HWND, IMFPMediaPlayer**);
        HMODULE mfDll = LoadLibraryW(L"mf.dll");
        PFN_MFPCreate pCreate = mfDll
            ? reinterpret_cast<PFN_MFPCreate>(GetProcAddress(mfDll, "MFPCreateMediaPlayer"))
            : nullptr;

        IMFPMediaPlayer* player = nullptr;
        PlayerCallback* cb = new PlayerCallback(overlay);
        bool playing = false;
        if (pCreate) {
            // fStartPlayback = TRUE -> begins playing as soon as the media is ready.
            HRESULT hr = pCreate(videoPath.c_str(), TRUE, MFP_OPTION_NONE, cb, overlay, &player);
            playing = SUCCEEDED(hr) && player != nullptr;
        }

        if (playing) {
            MSG msg;
            while (GetMessageW(&msg, nullptr, 0, 0)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }

        if (player) { player->Shutdown(); player->Release(); }
        cb->Release();
        if (IsWindow(overlay)) DestroyWindow(overlay);
        UnregisterClassW(wc.lpszClassName, mod);
        if (mfDll) FreeLibrary(mfDll);
        MFShutdown();
        CoUninitialize();
        DeleteFileW(videoPath.c_str());
    }

    // ------------------------------------------------------------------
    // Window discovery: a visible top-level window owned by THIS process
    // whose client width is greater than kMinWidth.
    // ------------------------------------------------------------------
    struct EnumData { DWORD pid; HWND hwnd; };

    inline BOOL CALLBACK EnumProc(HWND h, LPARAM lp) {
        auto* d = reinterpret_cast<EnumData*>(lp);
        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        if (pid != d->pid) return TRUE;          // host process only
        if (!IsWindowVisible(h)) return TRUE;
        if (GetWindow(h, GW_OWNER) != nullptr) return TRUE; // top-level only
        RECT rc;
        if (!GetClientRect(h, &rc)) return TRUE;
        if ((rc.right - rc.left) > kMinWidth) { d->hwnd = h; return FALSE; }
        return TRUE;
    }

    inline HWND FindWideWindow() {
        EnumData d{ GetCurrentProcessId(), nullptr };
        EnumWindows(EnumProc, reinterpret_cast<LPARAM>(&d));
        return d.hwnd;
    }

    inline void WatchThread(HMODULE mod) {
        for (;;) {
            HWND w = FindWideWindow();
            if (w) {
                bool expected = false;
                if (g_triggered.compare_exchange_strong(expected, true)) {
                    PlayOverlay(mod, w);
                }
                return; // only once per process lifetime
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
        }
    }

    inline void StartWatch(HMODULE mod) {
        std::thread(WatchThread, mod).detach();
    }
}
