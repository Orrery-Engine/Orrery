#pragma once
// One window with a Direct3D 11 swap chain in it.
#include <d3d11.h>
#include <dxgi1_2.h>
#include <functional>
#include <wrl/client.h>

class Window {
public:
    // `size` is in the page's pixels. With no `forced` scale, the window follows the screen it's on. Pictures are taken with it hidden.
    Window(SIZE size, float forced, bool shown);
    ~Window();

    // Draws when something has happened and sleeps until something does, until the window is closed. `frame` says in how many seconds it
    // wants to be called again if nothing happens: nought while something moves, and infinity when nothing will.
    void run(const std::function<double()>& frame);
    // A dark or a light title bar.
    void dress(bool light);
    void clear(const float colour[4]);
    void present();
    Microsoft::WRL::ComPtr<ID3D11Texture2D> pixels() const;

    HWND handle = nullptr;
    float scale = 1;
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;

private:
    static LRESULT CALLBACK answer(HWND handle, UINT message, WPARAM first, LPARAM second);
    void resize();

    bool forced;
    std::function<double()> frame;
    Microsoft::WRL::ComPtr<IDXGISwapChain1> chain;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target;
};
