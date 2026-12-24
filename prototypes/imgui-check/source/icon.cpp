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

// Copied unchanged from prototypes/editor/icons.js. Their licence is lucide-licence.txt beside it.
static const std::map<std::string, const char*> lucide = {
    {"chevron-down", R"(<path d="m6 9 6 6 6-6" />)"},
    {"copy", R"(<rect width="14" height="14" x="8" y="8" rx="2" ry="2" /> <path d="M4 16c-1.1 0-2-.9-2-2V4c0-1.1.9-2 2-2h10c1.1 0 2 .9 2 2" />)"},
    {"link-2", R"(<path d="M9 17H7A5 5 0 0 1 7 7h2" /> <path d="M15 7h2a5 5 0 1 1 0 10h-2" /> <line x1="8" x2="16" y1="12" y2="12" />)"},
    {"plus", R"(<path d="M5 12h14" /> <path d="M12 5v14" />)"},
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

    // look.css thins Lucide's stroke of 2, so a 16 pixel icon keeps a line of about one pixel.
    auto markup = R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="#fff" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round">)" + std::string(lucide.at(name)) + "</svg>";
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
