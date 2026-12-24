#include "window.h"
#include <chrono>
#include <dwmapi.h>
#include <imgui.h>
#include <imgui_impl_win32.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND handle, UINT message, WPARAM first, LPARAM second);

using Microsoft::WRL::ComPtr;

// Dear ImGui answers the pointer a frame late, so one frame after a touch isn't enough.
static constexpr int framesAfterTouch = 3;

static void check(HRESULT code, const char* what) {
    if (FAILED(code)) throw std::runtime_error(what);
}

Window::Window(SIZE size, float wanted, bool shown) : forced(wanted > 0) {
    ImGui_ImplWin32_EnableDpiAwareness();
    WNDCLASSEXW about{sizeof about, CS_CLASSDC, answer, 0, 0, GetModuleHandleW(nullptr), nullptr, LoadCursorW(nullptr, IDC_ARROW), nullptr, nullptr, L"imguiCheck", nullptr};
    RegisterClassExW(&about);
    handle = CreateWindowExW(0, about.lpszClassName, L"Orrery, front-room", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 800, 600, nullptr, nullptr, about.hInstance, nullptr);
    if (!handle) throw std::runtime_error("Windows didn't give us a window.");
    scale = forced ? wanted : ImGui_ImplWin32_GetDpiScaleForHwnd(handle);

    check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context), "Direct3D 11 didn't start.");
    ComPtr<IDXGIDevice> card;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory2> factory;
    check(device.As(&card), "Direct3D 11 has no DXGI device.");
    check(card->GetAdapter(&adapter), "Direct3D 11 has no adapter.");
    check(adapter->GetParent(IID_PPV_ARGS(&factory)), "Direct3D 11 has no factory.");
    // Not an sRGB format, so colours are mixed as they are written, which is how Chrome mixes them.
    DXGI_SWAP_CHAIN_DESC1 swap{0, 0, DXGI_FORMAT_R8G8B8A8_UNORM, FALSE, {1, 0}, DXGI_USAGE_RENDER_TARGET_OUTPUT, 2, DXGI_SCALING_NONE, DXGI_SWAP_EFFECT_FLIP_DISCARD};
    check(factory->CreateSwapChainForHwnd(device.Get(), handle, &swap, nullptr, nullptr, &chain), "The window has no swap chain.");
    SetWindowLongPtrW(handle, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));

    RECT box{0, 0, LONG(size.cx * scale + 0.5f), LONG(size.cy * scale + 0.5f)};
    AdjustWindowRectExForDpi(&box, WS_OVERLAPPEDWINDOW, FALSE, 0, GetDpiForWindow(handle));
    SetWindowPos(handle, nullptr, 0, 0, box.right - box.left, box.bottom - box.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    resize();
    if (shown) ShowWindow(handle, SW_SHOWDEFAULT);
}

Window::~Window() { DestroyWindow(handle); }

void Window::resize() {
    RECT box;
    GetClientRect(handle, &box);
    if (!box.right || !box.bottom) return;
    target.Reset();
    check(chain->ResizeBuffers(0, UINT(box.right), UINT(box.bottom), DXGI_FORMAT_UNKNOWN, 0), "The window couldn't change size.");
    check(device->CreateRenderTargetView(pixels().Get(), nullptr, &target), "The window can't be drawn in.");
}

void Window::run(const std::function<double()>& wanted) {
    using Clock = std::chrono::steady_clock;
    frame = wanted;
    int due = framesAfterTouch;
    double rest = 0;
    auto drawn = Clock::now();
    for (;;) {
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) return;
            TranslateMessage(&message);
            DispatchMessageW(&message);
            due = framesAfterTouch;
        }
        if (IsIconic(handle)) {
            WaitMessage();
            continue;
        }
        double left = rest - std::chrono::duration<double>(Clock::now() - drawn).count();
        if (due == 0 && left > 0) {
            // Rounded up, or it would wake a little early and wait again.
            DWORD wait = std::isinf(left) ? INFINITE : DWORD(std::ceil(left * 1000));
            MsgWaitForMultipleObjectsEx(0, nullptr, wait, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            continue;
        }
        drawn = Clock::now();
        rest = frame();
        due = std::max(0, due - 1);
    }
}

void Window::dress(bool light) {
    BOOL dark = !light;
    DwmSetWindowAttribute(handle, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof dark);
}

void Window::clear(const float colour[4]) {
    context->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
    context->ClearRenderTargetView(target.Get(), colour);
}

void Window::present() {
    chain->Present(1, 0);
    // Present is meant to wait for the screen. On a laptop with two graphics cards it let 791 frames through in a second, and DXGI's
    // frame latency object did no better, so this waits for Windows to put the desktop together.
    DwmFlush();
}

ComPtr<ID3D11Texture2D> Window::pixels() const {
    ComPtr<ID3D11Texture2D> buffer;
    check(chain->GetBuffer(0, IID_PPV_ARGS(&buffer)), "The window has no buffer.");
    return buffer;
}

LRESULT CALLBACK Window::answer(HWND handle, UINT message, WPARAM first, LPARAM second) {
    if (ImGui::GetCurrentContext() && ImGui_ImplWin32_WndProcHandler(handle, message, first, second)) return 1;
    auto self = reinterpret_cast<Window*>(GetWindowLongPtrW(handle, GWLP_USERDATA));
    if (message == WM_DESTROY) PostQuitMessage(0);
    // Windows stops a window at the size of the screen, and a picture at 150% is larger than this one.
    if (message == WM_GETMINMAXINFO) reinterpret_cast<MINMAXINFO*>(second)->ptMaxTrackSize = {16384, 16384};
    if (self && message == WM_DPICHANGED) {
        if (!self->forced) self->scale = HIWORD(first) / 96.0f;
        auto& box = *reinterpret_cast<const RECT*>(second);
        SetWindowPos(handle, nullptr, box.left, box.top, box.right - box.left, box.bottom - box.top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    if (self && message == WM_SIZE && first != SIZE_MINIMIZED) {
        self->resize();
        // Windows keeps the loop above waiting for as long as an edge is being dragged.
        if (self->frame) self->frame();
        return 0;
    }
    return DefWindowProcW(handle, message, first, second);
}
