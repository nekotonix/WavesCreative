#include <d3d11.h>

//это типа депрекатед

namespace DXWnd {
    // Global handles
    inline static HWND g_hGameWnd = NULL;
    inline static HWND g_hOverlayWnd = NULL;
    inline static ID3D11Device* g_pd3dDevice = nullptr;
    inline static ID3D11DeviceContext* g_pd3dContext = nullptr;
    inline static IDXGISwapChain* g_pSwapChain = nullptr;
    inline static ID3D11RenderTargetView* g_mainRenderTargetView = nullptr;
    
    // Data structure for search parameters
    struct WindowSearchData {
        DWORD targetPid;
        HWND foundHwnd;
    };
    
    inline BOOL CALLBACK EnumWindowsCallback(HWND hWnd, LPARAM lParam) {
        WindowSearchData* searchData = (WindowSearchData*)lParam;
        DWORD windowPid = 0;
    
        // Get PID for this window
        GetWindowThreadProcessId(hWnd, &windowPid);
    
        // Check if matches target PID and is main window
        if (windowPid == searchData->targetPid &&
            GetWindow(hWnd, GW_OWNER) == NULL &&
            IsWindowVisible(hWnd)) {
            searchData->foundHwnd = hWnd;  // Store found window
            return FALSE;  // Stop enumeration
        }
        return TRUE;  // Continue searching
    }
    
    inline HWND FindMainWindow(DWORD pid) {
        WindowSearchData searchData;
        searchData.targetPid = pid;
        searchData.foundHwnd = NULL;  // Initialize to NULL
    
        EnumWindows(EnumWindowsCallback, (LPARAM)&searchData);
    
        return searchData.foundHwnd;  // Return found window (or NULL)
    }
    
    // Create transparent overlay window
    inline void CreateOverlayWindow() {
        WNDCLASSEX wc = {
            sizeof(WNDCLASSEX), CS_HREDRAW | CS_VREDRAW,
            DefWindowProc, 0, 0, GetModuleHandle(NULL), NULL,
            LoadCursor(NULL, IDC_ARROW), NULL, NULL,
            L"OverlayClass", NULL
        };
        RegisterClassEx(&wc);
    
        g_hOverlayWnd = CreateWindowEx(
            WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT,
            L"OverlayClass", L"GameOverlay",
            WS_POPUP,
            0, 0, 100, 100, // Temporary size
            NULL, NULL, wc.hInstance, NULL
        );
    
        // Make window transparent
        SetLayeredWindowAttributes(g_hOverlayWnd, RGB(0, 0, 0), 0, LWA_ALPHA);
        ShowWindow(g_hOverlayWnd, SW_SHOW);
    }
    
    // Initialize DirectX 11
    inline void InitD3D11() {
        DXGI_SWAP_CHAIN_DESC sd = { 0 };
        sd.BufferCount = 2;
        sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.OutputWindow = g_hOverlayWnd;
        sd.SampleDesc.Count = 1;
        sd.Windowed = TRUE;
        sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    
        D3D11CreateDeviceAndSwapChain(
            NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0,
            NULL, 0, D3D11_SDK_VERSION,
            &sd, &g_pSwapChain, &g_pd3dDevice,
            NULL, &g_pd3dContext
        );
    
        // Create render target
        ID3D11Texture2D* pBackBuffer;
        g_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
        g_pd3dDevice->CreateRenderTargetView(pBackBuffer, NULL, &g_mainRenderTargetView);
        pBackBuffer->Release();
    }
    
    // Render overlay content
    inline void RenderOverlay() {
        float clearColor[4] = { 0.0f, 0.0f, 0.0f, 0.0f }; // Transparent
        g_pd3dContext->ClearRenderTargetView(g_mainRenderTargetView, clearColor);
    
        // --- Add your rendering here (e.g., boxes, text) ---
        // Example: Draw a red rectangle
        // (Implement your drawing functions using D3D11)
    
        g_pSwapChain->Present(1, 0); // VSync on
    }
    
    // Cleanup resources
    inline void CleanupD3D11() {
        if (g_mainRenderTargetView) g_mainRenderTargetView->Release();
        if (g_pSwapChain) g_pSwapChain->Release();
        if (g_pd3dContext) g_pd3dContext->Release();
        if (g_pd3dDevice) g_pd3dDevice->Release();
    }
}