#pragma once
#pragma once
#include "pch.h" // Тут должны быть <windows.h>, <d3d11.h>, imgui.h, ImGuizmo.h и т.д.
#include <string>
//лок 30 фпс
#include <chrono>
#include <thread>
#include <functional>

//imgui fonts
#include "font/Logotypes.cpp"
#include "font/SCPro.cpp"

class OverlayManager
{
public:
    OverlayManager();
    ~OverlayManager();

    // Инициализация оверлея. Передаем HWND окна игры (target).
    bool Initialize(HWND hTargetWindow);

    // Главный цикл оверлея. Возвращает false, если нужно завершить работу.
    void RenderLoop(std::function<void()> callback);

    // Очистка ресурсов
    void Shutdown();

    void LoadFonts();

private:
    bool CreateOverlayWindow();
    bool InitD3D11();
    void CleanupD3D11();
    void UpdateOverlayPosition();
    void HandleClickThrough();

private:
    HWND m_hTargetWindow = nullptr;
    HWND m_hOverlayWindow = nullptr;

    // D3D11
    ID3D11Device* m_pd3dDevice = nullptr;
    ID3D11DeviceContext* m_pd3dDeviceContext = nullptr;
    IDXGISwapChain* m_pSwapChain = nullptr;
    ID3D11RenderTargetView* m_mainRenderTargetView = nullptr;

    bool m_bIsInitialized = false;
    int m_Width = 800;
    int m_Height = 600;
};