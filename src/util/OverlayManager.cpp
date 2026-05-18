#include "OverlayManager.h"
#include <dwmapi.h>
#include <iostream>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dwmapi.lib")

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

LRESULT CALLBACK OverlayWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
        return true;

    switch (msg)
    {
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hWnd, msg, wParam, lParam);
}

OverlayManager::OverlayManager() {}
OverlayManager::~OverlayManager() { Shutdown(); }


void OverlayManager::LoadFonts() {
    ImGuiIO& io = ImGui::GetIO();
    float fontSize = 16.0f;
    ImFont* mainFont = io.Fonts->AddFontFromMemoryCompressedTTF(
        SourceCodePro_compressed_data,
        SourceCodePro_compressed_size,
        fontSize
    );

    static const ImWchar icons_ranges[] = { 0xf000, 0xf8ff, 0 };
    ImFontConfig icons_config;
    icons_config.MergeMode = true;
    icons_config.PixelSnapH = true;
    icons_config.GlyphMinAdvanceX = fontSize;

    io.Fonts->AddFontFromMemoryCompressedTTF( //иконки (icons8💖 + fontAwesome)
        Logotypes1_compressed_data,
        Logotypes1_compressed_size,
        fontSize,
        &icons_config,
        icons_ranges
    );

    io.Fonts->Build();

    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

    io.FontDefault = mainFont;
}

bool OverlayManager::Initialize(HWND hTargetWindow)
{
    m_hTargetWindow = hTargetWindow;

    if (!CreateOverlayWindow()) return false;
    if (!InitD3D11()) return false;

    // Инициализация ImGui
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;

    // Включаем Viewports для выноса окон за пределы игры + поддержку клавиатуры
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;
    io.ConfigViewportsNoTaskBarIcon = true;
    io.ConfigViewportsNoDecoration = true;
    //io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;


    ImGui::StyleColorsDark();

    ImGui_ImplWin32_Init(m_hOverlayWindow);
    ImGui_ImplDX11_Init(m_pd3dDevice, m_pd3dDeviceContext);

    LoadFonts();

    m_bIsInitialized = true;
    return true;
}

bool OverlayManager::CreateOverlayWindow()
{
    WNDCLASSEX wc = { sizeof(WNDCLASSEX), CS_CLASSDC, OverlayWndProc, 0L, 0L, GetModuleHandle(NULL), NULL, NULL, NULL, NULL, _T("OverlayClass"), NULL };
    RegisterClassEx(&wc);

    // Создаем окно с Layered флагом. ToolWindow убирает его из панели задач.
    m_hOverlayWindow = CreateWindowEx(
        WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_LAYERED | WS_EX_TOOLWINDOW,
        wc.lpszClassName, _T("D3D11 Overlay"),
        WS_POPUP,
        100, 100, m_Width, m_Height,
        NULL, NULL, wc.hInstance, NULL
    );

    if (!m_hOverlayWindow) return false;

    // Используем DWM для создания прозрачного фона через альфа-канал D3D11
    MARGINS margins = { -1, -1, -1, -1 };
    DwmExtendFrameIntoClientArea(m_hOverlayWindow, &margins);

    SetLayeredWindowAttributes(m_hOverlayWindow, 0, 255, LWA_ALPHA);
    ShowWindow(m_hOverlayWindow, SW_SHOWDEFAULT);
    UpdateWindow(m_hOverlayWindow);

    return true;
}

bool OverlayManager::InitD3D11()
{
    DXGI_SWAP_CHAIN_DESC sd;
    ZeroMemory(&sd, sizeof(sd));
    sd.BufferCount = 2;
    sd.BufferDesc.Width = 0;
    sd.BufferDesc.Height = 0;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = m_hOverlayWindow;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    UINT createDeviceFlags = 0;
    D3D_FEATURE_LEVEL featureLevel;
    const D3D_FEATURE_LEVEL featureLevelArray[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0, };

    if (D3D11CreateDeviceAndSwapChain(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, createDeviceFlags, featureLevelArray, 2, D3D11_SDK_VERSION, &sd, &m_pSwapChain, &m_pd3dDevice, &featureLevel, &m_pd3dDeviceContext) != S_OK)
        return false;

    ID3D11Texture2D* pBackBuffer;
    m_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
    m_pd3dDevice->CreateRenderTargetView(pBackBuffer, NULL, &m_mainRenderTargetView);
    pBackBuffer->Release();

    return true;
}

void OverlayManager::UpdateOverlayPosition()
{
    if (!m_hTargetWindow) return;

    // Если окно свернуто - прячем оверлей
    if (IsIconic(m_hTargetWindow)) {
        ShowWindow(m_hOverlayWindow, SW_HIDE);
        return;
    }
    ShowWindow(m_hOverlayWindow, SW_SHOW);

    // Используем GetClientRect + ClientToScreen для ИДЕАЛЬНОГО совпадения (без рамок Windows)
    RECT clientRect;
    GetClientRect(m_hTargetWindow, &clientRect);
    POINT ptClientTarget = { 0, 0 };
    ClientToScreen(m_hTargetWindow, &ptClientTarget);

    int newWidth = clientRect.right - clientRect.left;
    int newHeight = clientRect.bottom - clientRect.top;

    if (newWidth < 800) newWidth = 800; // По требованиям: минимум 800x600
    if (newHeight < 600) newHeight = 600;

    // Z-Order логика: Оверлей не прибит к верху экрана, он находится СРАЗУ НАД окном игры.
    HWND hwndInsertAfter = GetWindow(m_hTargetWindow, GW_HWNDPREV);
    if (hwndInsertAfter == m_hOverlayWindow) {
        hwndInsertAfter = GetWindow(m_hOverlayWindow, GW_HWNDPREV);
    }

    SetWindowPos(m_hOverlayWindow,
        hwndInsertAfter ? hwndInsertAfter : HWND_TOPMOST,
        ptClientTarget.x, ptClientTarget.y,
        newWidth, newHeight,
        SWP_NOACTIVATE);

    // Если размер изменился, обновляем RenderTarget
    if (newWidth != m_Width || newHeight != m_Height) {
        if (m_mainRenderTargetView) {
            m_mainRenderTargetView->Release();
            m_mainRenderTargetView = nullptr;
        }
        m_pSwapChain->ResizeBuffers(0, newWidth, newHeight, DXGI_FORMAT_UNKNOWN, 0);
        ID3D11Texture2D* pBackBuffer;
        m_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
        m_pd3dDevice->CreateRenderTargetView(pBackBuffer, NULL, &m_mainRenderTargetView);
        pBackBuffer->Release();
        m_Width = newWidth;
        m_Height = newHeight;
    }
}

void OverlayManager::HandleClickThrough()
{
    // 1. Проверяем, находится ли игра или наш оверлей на переднем плане
    HWND hForeground = GetForegroundWindow();
    bool isOurAppActive = (hForeground == m_hTargetWindow || hForeground == m_hOverlayWindow);

    static bool isTransparent = true;

    // Если поверх открыто чужое окно (браузер, диспетчер задач и т.д.)
    if (!isOurAppActive) {
        if (!isTransparent) {
            // Принудительно возвращаем прозрачность для кликов
            SetWindowLong(m_hOverlayWindow, GWL_EXSTYLE, GetWindowLong(m_hOverlayWindow, GWL_EXSTYLE) | WS_EX_TRANSPARENT);
            SetWindowPos(m_hOverlayWindow, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED);
            isTransparent = true;
        }
        return; // Прерываем функцию, не проверяем наведения на UI
    }

    // 2. Дальше идет твой стандартный код (выполняется только если мы в игре)
    ImGuiContext& g = *GImGui;
    POINT mousePos;
    GetCursorPos(&mousePos);

    bool mouseOverUI = false;

    for (int i = 0; i < g.Windows.Size; i++) {
        ImGuiWindow* window = g.Windows[i];
        if (!window->WasActive || window->Hidden) continue;

        if (strstr(window->Name, "##GizmoLayer") || strstr(window->Name, "##gizmo_overlay")) continue;
        if (window->Flags & ImGuiWindowFlags_NoInputs) continue;

        ImRect rect = window->Rect();
        if (mousePos.x >= rect.Min.x && mousePos.x <= rect.Max.x &&
            mousePos.y >= rect.Min.y && mousePos.y <= rect.Max.y) {
            mouseOverUI = true;
            break;
        }
    }

    if (!mouseOverUI) {
        if (ImGuizmo::IsOver()) {
            mouseOverUI = true;
        }
    }

    if (mouseOverUI) {
        if (isTransparent) {
            SetWindowLong(m_hOverlayWindow, GWL_EXSTYLE, GetWindowLong(m_hOverlayWindow, GWL_EXSTYLE) & ~WS_EX_TRANSPARENT);
            SetWindowPos(m_hOverlayWindow, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            isTransparent = false;
        }

        if (GetAsyncKeyState(VK_LBUTTON) & 0x8000) {
            if (GetForegroundWindow() != m_hOverlayWindow) {
                SetForegroundWindow(m_hOverlayWindow);
            }
        }
    }
    else {
        if (!isTransparent && !(GetAsyncKeyState(VK_LBUTTON) & 0x8000)) {
            SetWindowLong(m_hOverlayWindow, GWL_EXSTYLE, GetWindowLong(m_hOverlayWindow, GWL_EXSTYLE) | WS_EX_TRANSPARENT);
            SetWindowPos(m_hOverlayWindow, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED);
            isTransparent = true;
        }
    }
}

void OverlayManager::RenderLoop(std::function<void()> callback)
{
    MSG msg;
    ZeroMemory(&msg, sizeof(msg));

    // Целевое время кадра в миллисекундах (1000мс / 30 кадров ≈ 33.33мс)
    const double targetFrameTime = 1000.0 / 60.0;

    while (msg.message != WM_QUIT)
    {
        // Засекаем время начала кадра
        auto frameStart = std::chrono::high_resolution_clock::now();

        if (PeekMessage(&msg, NULL, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
            continue;
        }

        if (!m_hTargetWindow) break;

        UpdateOverlayPosition();

        // Стандартный цикл отрисовки ImGui
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        ImGuizmo::BeginFrame();

        if (callback) callback();

        HandleClickThrough();

        ImGui::Render();

        const float clear_color_with_alpha[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        m_pd3dDeviceContext->OMSetRenderTargets(1, &m_mainRenderTargetView, NULL);
        m_pd3dDeviceContext->ClearRenderTargetView(m_mainRenderTargetView, clear_color_with_alpha);

        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

        if (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable) {
            ImGui::UpdatePlatformWindows();
            ImGui::RenderPlatformWindowsDefault();
        }

        // ВАЖНО: Present(0, 0) выключает вертикальную синхронизацию, 
        // чтобы наш таймер был главным ограничителем.
        m_pSwapChain->Present(0, 0); 

        // Вычисляем, сколько времени заняла отрисовка
        auto frameEnd = std::chrono::high_resolution_clock::now();
        std::chrono::duration<double, std::milli> elapsed = frameEnd - frameStart;

        // Если отрисовали быстрее, чем за 33.3мс — спим остаток времени
        if (elapsed.count() < targetFrameTime) {
            std::chrono::duration<double, std::milli> sleepDuration(targetFrameTime - elapsed.count());
            std::this_thread::sleep_for(sleepDuration);
        }
    }
}

void OverlayManager::Shutdown()
{
    if (!m_bIsInitialized) return;

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    CleanupD3D11();
    if (m_hOverlayWindow) {
        DestroyWindow(m_hOverlayWindow);
        UnregisterClass(_T("OverlayClass"), GetModuleHandle(NULL));
    }
    m_bIsInitialized = false;
}

void OverlayManager::CleanupD3D11()
{
    if (m_mainRenderTargetView) { m_mainRenderTargetView->Release(); m_mainRenderTargetView = nullptr; }
    if (m_pSwapChain) { m_pSwapChain->Release(); m_pSwapChain = nullptr; }
    if (m_pd3dDeviceContext) { m_pd3dDeviceContext->Release(); m_pd3dDeviceContext = nullptr; }
    if (m_pd3dDevice) { m_pd3dDevice->Release(); m_pd3dDevice = nullptr; }
}