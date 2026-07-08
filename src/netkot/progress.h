// progress.h
// Небольшое окно-плашка "Загружаем обновление" с процентами. Показывается,
// пока updater качает/применяет игровые файлы (см. updater.h). Полностью
// самодостаточно: своя оконная нить с циклом сообщений, отрисовка на GDI
// (без comctl32), поэтому не тянет лишних зависимостей и линкуется тем же
// user32/gdi32, что уже используются.
//
// Потокобезопасно: значения процента/статуса кладём под atomic/critical section,
// само окно перерисовывается по таймеру на своей нити.
#pragma once

#include <Windows.h>
#include <atomic>
#include <string>
#include <mutex>

namespace progress {

    inline std::atomic<int>   g_percent{ 0 };
    inline std::atomic<bool>  g_running{ false };
    inline std::atomic<HWND>  g_hwnd{ nullptr };
    inline HANDLE             g_thread = nullptr;
    inline std::mutex         g_textMutex;
    inline std::wstring       g_title  = L"Updating game";
    inline std::wstring       g_status = L"Preparing...";

    inline void SetPercent(int p) {
        if (p < 0) p = 0; else if (p > 100) p = 100;
        g_percent.store(p, std::memory_order_relaxed);
    }

    inline void SetStatus(const std::wstring& s) {
        std::lock_guard<std::mutex> lk(g_textMutex);
        g_status = s;
    }

    inline void SetTitle(const std::wstring& s) {
        std::lock_guard<std::mutex> lk(g_textMutex);
        g_title = s;
    }

    namespace detail {

        constexpr int kWinW = 460;
        constexpr int kWinH = 150;

        inline void PaintWindow(HWND hwnd) {
            RECT rc; GetClientRect(hwnd, &rc);
            const int W = rc.right, H = rc.bottom;

            PAINTSTRUCT ps;
            HDC hdcWin = BeginPaint(hwnd, &ps);

            // Двойная буферизация — без мерцания.
            HDC hdc = CreateCompatibleDC(hdcWin);
            HBITMAP bmp = CreateCompatibleBitmap(hdcWin, W, H);
            HBITMAP oldBmp = (HBITMAP)SelectObject(hdc, bmp);

            // Фон + тонкая рамка.
            HBRUSH bg = CreateSolidBrush(RGB(24, 25, 28));
            FillRect(hdc, &rc, bg);
            DeleteObject(bg);
            HPEN border = CreatePen(PS_SOLID, 1, RGB(60, 63, 70));
            HGDIOBJ oldPen = SelectObject(hdc, border);
            HGDIOBJ oldBr = SelectObject(hdc, GetStockObject(NULL_BRUSH));
            Rectangle(hdc, 0, 0, W, H);
            SelectObject(hdc, oldPen); SelectObject(hdc, oldBr);
            DeleteObject(border);

            SetBkMode(hdc, TRANSPARENT);

            int pct = g_percent.load(std::memory_order_relaxed);
            std::wstring title, status;
            {
                std::lock_guard<std::mutex> lk(g_textMutex);
                title = g_title; status = g_status;
            }

            HFONT fTitle = CreateFontW(22, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
            HFONT fSmall = CreateFontW(16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");

            // Заголовок.
            HGDIOBJ oldFont = SelectObject(hdc, fTitle);
            SetTextColor(hdc, RGB(240, 242, 245));
            RECT rTitle = { 24, 22, W - 24, 52 };
            DrawTextW(hdc, title.c_str(), -1, &rTitle, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);

            // Статус (текущий файл / фаза).
            SelectObject(hdc, fSmall);
            SetTextColor(hdc, RGB(150, 154, 162));
            RECT rStatus = { 24, 54, W - 24, 78 };
            DrawTextW(hdc, status.c_str(), -1, &rStatus, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);

            // Прогресс-бар.
            const int barX = 24, barY = 96, barW = W - 48, barH = 14;
            HBRUSH track = CreateSolidBrush(RGB(45, 47, 52));
            RECT rTrack = { barX, barY, barX + barW, barY + barH };
            FillRect(hdc, &rTrack, track);
            DeleteObject(track);

            int fillW = (int)((barW) * (pct / 100.0));
            if (fillW > 0) {
                HBRUSH fill = CreateSolidBrush(RGB(88, 151, 251));
                RECT rFill = { barX, barY, barX + fillW, barY + barH };
                FillRect(hdc, &rFill, fill);
                DeleteObject(fill);
            }

            // Проценты справа над баром.
            SelectObject(hdc, fSmall);
            SetTextColor(hdc, RGB(200, 204, 210));
            wchar_t pctBuf[16];
            wsprintfW(pctBuf, L"%d%%", pct);
            RECT rPct = { barX, barY - 26, barX + barW, barY - 6 };
            DrawTextW(hdc, pctBuf, -1, &rPct, DT_RIGHT | DT_SINGLELINE);

            SelectObject(hdc, oldFont);
            DeleteObject(fTitle);
            DeleteObject(fSmall);

            BitBlt(hdcWin, 0, 0, W, H, hdc, 0, 0, SRCCOPY);

            SelectObject(hdc, oldBmp);
            DeleteObject(bmp);
            DeleteDC(hdc);
            EndPaint(hwnd, &ps);
        }

        inline LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
            switch (msg) {
            case WM_TIMER:
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            case WM_ERASEBKGND:
                return 1; // всё рисуем в WM_PAINT
            case WM_PAINT:
                PaintWindow(hwnd);
                return 0;
            case WM_DESTROY:
                return 0;
            }
            return DefWindowProcW(hwnd, msg, wp, lp);
        }

        inline DWORD WINAPI ThreadProc(LPVOID) {
            HINSTANCE hInst = GetModuleHandleW(nullptr);
            const wchar_t* kClass = L"WavesUpdateProgressWnd";

            WNDCLASSW wc = { 0 };
            wc.lpfnWndProc = WndProc;
            wc.hInstance = hInst;
            wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
            wc.lpszClassName = kClass;
            wc.hbrBackground = nullptr;
            RegisterClassW(&wc); // повторная регистрация вернёт 0 — не критично

            int sx = GetSystemMetrics(SM_CXSCREEN);
            int sy = GetSystemMetrics(SM_CYSCREEN);
            int x = (sx - kWinW) / 2;
            int y = (sy - kWinH) / 2;

            HWND hwnd = CreateWindowExW(
                WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
                kClass, L"Waves",
                WS_POPUP,
                x, y, kWinW, kWinH,
                nullptr, nullptr, hInst, nullptr);

            if (!hwnd) {
                g_running.store(false);
                return 0;
            }

            g_hwnd.store(hwnd);
            ShowWindow(hwnd, SW_SHOWNOACTIVATE);
            UpdateWindow(hwnd);
            SetTimer(hwnd, 1, 33, nullptr); // ~30 fps

            MSG m;
            while (g_running.load(std::memory_order_relaxed)) {
                while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
                    TranslateMessage(&m);
                    DispatchMessageW(&m);
                }
                Sleep(15);
            }

            KillTimer(hwnd, 1);
            DestroyWindow(hwnd);
            g_hwnd.store(nullptr);
            return 0;
        }

    } // namespace detail

    // Показать окно (идемпотентно). Если по какой-то причине окно не создастся —
    // просто ничего не рисуем, обновление продолжается как обычно.
    inline void Show() {
        if (g_running.exchange(true))
            return; // уже показано
        SetPercent(0);
        g_thread = CreateThread(nullptr, 0, detail::ThreadProc, nullptr, 0, nullptr);
    }

    // Закрыть окно и дождаться завершения его нити.
    inline void Close() {
        if (!g_running.exchange(false))
            return;
        if (g_thread) {
            WaitForSingleObject(g_thread, 2000);
            CloseHandle(g_thread);
            g_thread = nullptr;
        }
    }

} // namespace progress
