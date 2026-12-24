#include "icon.h"
#include <d2d1_3.h>
#include <map>
#include <shlwapi.h>
#include <stdexcept>
#include <string>
#include <vector>
#include <wincodec.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

// Copied unchanged from `regular` in prototypes/editor/icons.js. Their licence is phosphor-licence.txt beside this file.
static const std::map<std::string, const char*> phosphor = {
    {"caret-down", R"(<path d="M213.66,101.66l-80,80a8,8,0,0,1-11.32,0l-80-80A8,8,0,0,1,53.66,90.34L128,164.69l74.34-74.35a8,8,0,0,1,11.32,11.32Z"/>)"},
    {"copy", R"(<path d="M216,32H88a8,8,0,0,0-8,8V80H40a8,8,0,0,0-8,8V216a8,8,0,0,0,8,8H168a8,8,0,0,0,8-8V176h40a8,8,0,0,0,8-8V40A8,8,0,0,0,216,32ZM160,208H48V96H160Zm48-48H176V88a8,8,0,0,0-8-8H96V48H208Z"/>)"},
    {"folder-simple", R"(<path d="M216,72H130.67L102.93,51.2a16.12,16.12,0,0,0-9.6-3.2H40A16,16,0,0,0,24,64V200a16,16,0,0,0,16,16H216.89A15.13,15.13,0,0,0,232,200.89V88A16,16,0,0,0,216,72Zm0,128H40V64H93.33l27.74,20.8a16.12,16.12,0,0,0,9.6,3.2H216Z"/>)"},
    {"link-simple-horizontal", R"(<path d="M80,120h96a8,8,0,0,1,0,16H80a8,8,0,0,1,0-16Zm24,48H64a40,40,0,0,1,0-80h40a8,8,0,0,0,0-16H64a56,56,0,0,0,0,112h40a8,8,0,0,0,0-16Zm88-96H152a8,8,0,0,0,0,16h40a40,40,0,0,1,0,80H152a8,8,0,0,0,0,16h40a56,56,0,0,0,0-112Z"/>)"},
    {"magnifying-glass", R"(<path d="M229.66,218.34l-50.07-50.06a88.11,88.11,0,1,0-11.31,11.31l50.06,50.07a8,8,0,0,0,11.32-11.32ZM40,112a72,72,0,1,1,72,72A72.08,72.08,0,0,1,40,112Z"/>)"},
    {"play", R"(<path d="M232.4,114.49,88.32,26.35a16,16,0,0,0-16.2-.3A15.86,15.86,0,0,0,64,39.87V216.13A15.94,15.94,0,0,0,80,232a16.07,16.07,0,0,0,8.36-2.35L232.4,141.51a15.81,15.81,0,0,0,0-27ZM80,215.94V40l143.83,88Z"/>)"},
    {"plus", R"(<path d="M224,128a8,8,0,0,1-8,8H136v80a8,8,0,0,1-16,0V136H40a8,8,0,0,1,0-16h80V40a8,8,0,0,1,16,0v80h80A8,8,0,0,1,224,128Z"/>)"},
};

static void check(HRESULT code) {
    if (FAILED(code)) throw std::runtime_error("Direct2D couldn't draw an icon.");
}

// Draws the icon in white and puts it in Dear ImGui's own texture, so icons and text go to the card together.
static ImFontAtlasRectId bake(const std::string& name, UINT pixels) {
    ComPtr<IWICImagingFactory> imaging;
    ComPtr<IWICBitmap> bitmap;
    ComPtr<ID2D1Factory> factory;
    ComPtr<ID2D1RenderTarget> target;
    ComPtr<ID2D1DeviceContext5> context;
    check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&imaging)));
    check(imaging->CreateBitmap(pixels, pixels, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap));
    check(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.GetAddressOf()));
    check(factory->CreateWicBitmapRenderTarget(bitmap.Get(), D2D1::RenderTargetProperties(), &target));
    check(target.As(&context));

    auto markup = R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 256 256" fill="#fff">)" + std::string(phosphor.at(name)) + "</svg>";
    ComPtr<IStream> stream;
    stream.Attach(SHCreateMemStream(reinterpret_cast<const BYTE*>(markup.data()), UINT(markup.size())));
    ComPtr<ID2D1SvgDocument> drawing;
    check(context->CreateSvgDocument(stream.Get(), D2D1::SizeF(float(pixels), float(pixels)), &drawing));
    context->BeginDraw();
    context->Clear(D2D1::ColorF(0, 0));
    context->DrawSvgDocument(drawing.Get());
    check(context->EndDraw());

    std::vector<ImU32> drawn(size_t(pixels) * pixels);
    check(bitmap->CopyPixels(nullptr, pixels * 4, UINT(drawn.size() * 4), reinterpret_cast<BYTE*>(drawn.data())));
    auto atlas = ImGui::GetIO().Fonts;
    ImFontAtlasRect place;
    auto id = atlas->AddCustomRect(int(pixels), int(pixels), &place);
    for (UINT y = 0; y < pixels; y++) {
        auto row = static_cast<ImU32*>(atlas->TexData->GetPixelsAt(place.x, place.y + int(y)));
        for (UINT x = 0; x < pixels; x++) row[x] = drawn[y * pixels + x] | 0xffffff;
    }
    return id;
}

void icon::draw(const Pen& pen, const char* name, float x, float y, float size, ImU32 colour) {
    static std::map<std::pair<std::string, UINT>, ImFontAtlasRectId> baked;
    auto pixels = UINT(size * pen.scale + 0.5f);
    auto found = baked.find({name, pixels});
    if (found == baked.end()) found = baked.emplace(std::pair{std::string(name), pixels}, bake(name, pixels)).first;

    // Asked for every time, because the texture is packed again when it grows.
    ImFontAtlasRect place;
    auto atlas = ImGui::GetIO().Fonts;
    if (!atlas->GetCustomRect(found->second, &place)) return;
    ImVec2 low{pen.snap(x), pen.snap(y)};
    pen.list->AddImage(atlas->TexRef, low, {low.x + pixels, low.y + pixels}, place.uv0, place.uv1, colour);
}
