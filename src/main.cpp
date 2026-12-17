#include "ide.h"
#include "theme.h"
#include <ImFileDialog.h>
#include <imgui_impl_win32.h>
#include <imgui_impl_dx11.h>
#include <windows.h>
#include <d3d11.h>
#include <dwmapi.h>
#include <filesystem>
#include <cstdint>

namespace {
ID3D11Device* device = nullptr;
ID3D11DeviceContext* context = nullptr;
IDXGISwapChain* swapChain = nullptr;
ID3D11RenderTargetView* target = nullptr;
UINT resizeWidth = 0, resizeHeight = 0;
bool closeRequested = false;

void makeTarget() {
    ID3D11Texture2D* buffer = nullptr;
    if (SUCCEEDED(swapChain->GetBuffer(0, IID_PPV_ARGS(&buffer)))) {
        device->CreateRenderTargetView(buffer, nullptr, &target);
        buffer->Release();
    }
}
void releaseTarget() {
    if (target) { target->Release(); target = nullptr; }
}
void cleanup() {
    releaseTarget();
    if (swapChain) swapChain->Release();
    if (context) context->Release();
    if (device) device->Release();
}
bool initD3D(HWND hwnd) {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    D3D_FEATURE_LEVEL feature{};
    D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        levels, 2, D3D11_SDK_VERSION, &sd, &swapChain, &device, &feature, &context);
    if (FAILED(hr)) hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
        levels, 2, D3D11_SDK_VERSION, &sd, &swapChain, &device, &feature, &context);
    if (FAILED(hr)) return false;
    makeTarget();
    return target != nullptr;
}

// ImFileDialog provides pixels; the DX11 backend draws the resulting SRV.
void* createTexture(uint8_t* pixels, int width, int height, char format) {
    if (!pixels || width <= 0 || height <= 0) return nullptr;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = static_cast<UINT>(width); desc.Height = static_cast<UINT>(height);
    desc.MipLevels = desc.ArraySize = 1;
    desc.Format = format == 0 ? DXGI_FORMAT_B8G8R8A8_UNORM : DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA data{};
    data.pSysMem = pixels; data.SysMemPitch = static_cast<UINT>(width * 4);
    ID3D11Texture2D* texture = nullptr;
    if (FAILED(device->CreateTexture2D(&desc, &data, &texture))) return nullptr;
    ID3D11ShaderResourceView* view = nullptr;
    device->CreateShaderResourceView(texture, nullptr, &view);
    texture->Release();
    return view;
}
void deleteTexture(void* texture) {
    if (texture) static_cast<ID3D11ShaderResourceView*>(texture)->Release();
}
}

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
LRESULT CALLBACK windowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (ImGui::GetCurrentContext() && ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp)) return 1;
    switch (msg) {
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) { resizeWidth = LOWORD(lp); resizeHeight = HIWORD(lp); }
        return 0;
    case WM_GETMINMAXINFO: {
        auto* info = reinterpret_cast<MINMAXINFO*>(lp);
        info->ptMinTrackSize = {850, 580};
        return 0;
    }
    case WM_SYSCOMMAND:
        if ((wp & 0xfff0) == SC_KEYMENU) return 0;
        break;
    case WM_CLOSE: closeRequested = true; return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    ImGui_ImplWin32_EnableDpiAwareness();
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc); wc.style = CS_CLASSDC; wc.lpfnWndProc = windowProc;
    wc.hInstance = instance; wc.lpszClassName = L"MiniIDEWindow";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(101));
    wc.hIconSm = wc.hIcon;
    if (!RegisterClassExW(&wc)) return 1;
    HWND hwnd = CreateWindowW(wc.lpszClassName, L"MiniIDE", WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 1320, 850, nullptr, nullptr, instance, nullptr);
    if (!hwnd || !initD3D(hwnd)) {
        MessageBoxW(nullptr, L"Could not initialize Direct3D 11.", L"MiniIDE", MB_ICONERROR);
        cleanup(); if (hwnd) DestroyWindow(hwnd); UnregisterClassW(wc.lpszClassName, instance); return 1;
    }
    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
    ShowWindow(hwnd, show); UpdateWindow(hwnd);
    IMGUI_CHECKVERSION(); ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;
    theme::apply();
    wchar_t windows[MAX_PATH]{};
    GetWindowsDirectoryW(windows, MAX_PATH);
    auto fonts = std::filesystem::path(windows) / "Fonts";
    auto uiPath = (fonts / "segoeui.ttf").u8string();
    auto monoPath = (fonts / "consola.ttf").u8string();
    ImFont* ui = nullptr; ImFont* mono = nullptr;
    if (std::filesystem::exists(fonts / "segoeui.ttf")) ui = io.Fonts->AddFontFromFileTTF(uiPath.c_str(), 16);
    if (!ui) ui = io.Fonts->AddFontDefault();
    if (std::filesystem::exists(fonts / "consola.ttf")) mono = io.Fonts->AddFontFromFileTTF(monoPath.c_str(), 17);
    if (!mono) mono = io.Fonts->AddFontDefault();
    io.FontDefault = ui;
    ImGui_ImplWin32_Init(hwnd); ImGui_ImplDX11_Init(device, context);
    auto& fd = ifd::FileDialog::Instance();
    fd.CreateTexture = createTexture; fd.DeleteTexture = deleteTexture;
    {
        IDE app(mono);
        bool done = false;
        while (!done && !app.quitting()) {
            MSG msg;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&msg); DispatchMessageW(&msg);
                if (msg.message == WM_QUIT) done = true;
            }
            if (done) break;
            if (closeRequested) { app.requestExit(); closeRequested = false; }
            if (IsIconic(hwnd)) { Sleep(30); continue; }
            if (resizeWidth && resizeHeight) {
                context->OMSetRenderTargets(0, nullptr, nullptr);
                releaseTarget();
                swapChain->ResizeBuffers(0, resizeWidth, resizeHeight, DXGI_FORMAT_UNKNOWN, 0);
                resizeWidth = resizeHeight = 0;
                makeTarget();
                if (!target) break;
            }
            ImGui_ImplDX11_NewFrame(); ImGui_ImplWin32_NewFrame(); ImGui::NewFrame();
            app.draw();
            ImGui::Render();
            const float clear[] = {theme::bg.x, theme::bg.y, theme::bg.z, 1};
            context->OMSetRenderTargets(1, &target, nullptr);
            context->ClearRenderTargetView(target, clear);
            ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
            swapChain->Present(1, 0);
        }
    }
    ImGui_ImplDX11_Shutdown(); ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext();
    cleanup(); DestroyWindow(hwnd); UnregisterClassW(wc.lpszClassName, instance);
    return 0;
}
