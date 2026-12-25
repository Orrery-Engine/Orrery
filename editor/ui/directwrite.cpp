// What the editor asks of Windows' own drawing: letters from DirectWrite and icons from Direct2D.
#include "ui/directwrite.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <d2d1_3.h>
#include <dwrite_3.h>
#include <shlwapi.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <cmath>
#include <stdexcept>
#include <string>

namespace orrery::ui {

using Microsoft::WRL::ComPtr;

// The language that text is shaped as.
constexpr const wchar_t* language = L"en";

// The most glyphs one figure is shaped into. DirectWrite asks for room for more than one.
constexpr UINT32 room = 4;

// Bytes in a pixel of what Direct2D draws in, and which of them says how much is covered.
constexpr UINT channels = 4;
constexpr size_t alpha = 3;


struct directwrite::Face {
    std::wstring family;
    int weight = 400;
    float pixels = 0;

    ComPtr<IDWriteFontFace> font;
    DWRITE_FONT_METRICS metrics{};
};


// For the calls that only fail when there's no memory left, once a font has been opened.
static void must(HRESULT code) {
    if (FAILED(code)) {
        throw std::runtime_error("Windows couldn't draw text or an icon.");
    }
}


// DirectWrite itself, or null where Windows has none this new. Made at the first call and kept.
static IDWriteFactory6* writer() {
    static const ComPtr<IDWriteFactory6> factory = [] {
        ComPtr<IDWriteFactory6> made;
        DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory6),
                            reinterpret_cast<IUnknown**>(made.GetAddressOf()));
        return made;
    }();

    return factory.Get();
}


// UTF-8 as Windows takes it. Bytes that aren't UTF-8 come out as U+FFFD.
static std::wstring widen(std::string_view text) {
    // It never takes more units than there are bytes.
    std::wstring wide(text.size(), L'\0');
    int bytes = int(text.size());
    int units = MultiByteToWideChar(CP_UTF8, 0, text.data(), bytes, wide.data(), bytes);
    wide.resize(size_t(units));

    return wide;
}


// What's said when a font can't be opened.
static Error missing(const std::string& family) {
    auto detail = "Windows couldn't open the font " + family +
                  ". It's part of Windows 11, and the editor writes everything in it.";
    return {"notFound", "font", detail, family, ""};
}


Result<std::shared_ptr<directwrite::Face>> directwrite::open(const Cut& cut) {
    auto face = std::make_shared<Face>();
    face->family = widen(cut.family);
    face->weight = cut.weight;
    face->pixels = cut.pixels;

    // Asked as the first version of the interface, whose families are the ones CSS names. The later
    // ones list Segoe UI Variable Text as a part of Segoe UI Variable.
    IDWriteFactory* factory = writer();
    ComPtr<IDWriteFontCollection> installed;
    if (!factory || FAILED(factory->GetSystemFontCollection(&installed))) {
        return missing(cut.family);
    }

    UINT32 index = 0;
    BOOL exists = FALSE;
    if (FAILED(installed->FindFamilyName(face->family.c_str(), &index, &exists)) || !exists) {
        return missing(cut.family);
    }

    ComPtr<IDWriteFontFamily> family;
    ComPtr<IDWriteFont> font;
    if (FAILED(installed->GetFontFamily(index, &family)) ||
        FAILED(family->GetFirstMatchingFont(DWRITE_FONT_WEIGHT(cut.weight),
                                            DWRITE_FONT_STRETCH_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                            &font)) ||
        FAILED(font->CreateFontFace(&face->font))) {
        return missing(cut.family);
    }
    face->font->GetMetrics(&face->metrics);

    return face;
}


directwrite::Height directwrite::height(const Face& face) {
    float each = face.pixels / face.metrics.designUnitsPerEm;

    return {std::round(face.metrics.ascent * each), std::round(face.metrics.descent * each)};
}


// The font's drawing of a letter, or 0 when it has none.
static UINT16 find(const directwrite::Face& face, uint32_t letter) {
    UINT16 glyph = 0;
    must(face.font->GetGlyphIndices(&letter, 1, &glyph));
    if (letter < '0' || letter > '9') {
        return glyph;
    }

    // Segoe's own 1 is narrower than its other figures. The one that lines up in a column has to be
    // asked for.
    ComPtr<IDWriteTextAnalyzer> analyzer;
    must(writer()->CreateTextAnalyzer(&analyzer));

    auto text = wchar_t(letter);
    UINT32 length = 1;
    DWRITE_SCRIPT_ANALYSIS script{};
    DWRITE_FONT_FEATURE tabular{DWRITE_FONT_FEATURE_TAG_TABULAR_FIGURES, 1};
    DWRITE_TYPOGRAPHIC_FEATURES features{&tabular, 1};
    const DWRITE_TYPOGRAPHIC_FEATURES* list = &features;

    UINT32 count = 0;
    UINT16 cluster = 0;
    UINT16 glyphs[room]{};
    DWRITE_SHAPING_TEXT_PROPERTIES textAbout[1];
    DWRITE_SHAPING_GLYPH_PROPERTIES glyphAbout[room];
    must(analyzer->GetGlyphs(&text, length, face.font.Get(), FALSE, FALSE, &script, language,
                             nullptr, &list, &length, 1, room, &cluster, textAbout, glyphs,
                             glyphAbout, &count));

    return glyphs[0];
}


bool directwrite::has(const Face& face, uint32_t letter) { return find(face, letter) != 0; }


std::optional<directwrite::Letter> directwrite::draw(const Face& face, uint32_t letter,
                                                     float shift) {
    UINT16 glyph = find(face, letter);
    if (!glyph) {
        return std::nullopt;
    }

    DWRITE_GLYPH_METRICS about{};
    must(face.font->GetDesignGlyphMetrics(&glyph, 1, &about));

    Letter drawn;
    drawn.advance = about.advanceWidth * face.pixels / face.metrics.designUnitsPerEm;

    // Grey edges and not coloured ones, as the letters of the approved page have.
    DWRITE_GLYPH_RUN run{face.font.Get(), face.pixels, 1, &glyph};
    ComPtr<IDWriteGlyphRunAnalysis> analysis;
    must(writer()->CreateGlyphRunAnalysis(
        &run, nullptr, DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC, DWRITE_MEASURING_MODE_NATURAL,
        DWRITE_GRID_FIT_MODE_ENABLED, DWRITE_TEXT_ANTIALIAS_MODE_GRAYSCALE, shift, 0, &analysis));

    RECT box{};
    must(analysis->GetAlphaTextureBounds(DWRITE_TEXTURE_ALIASED_1x1, &box));
    if (box.right <= box.left || box.bottom <= box.top) {
        return drawn;
    }

    drawn.left = box.left;
    drawn.top = box.top;
    drawn.width = box.right - box.left;
    drawn.height = box.bottom - box.top;
    drawn.cover.resize(size_t(drawn.width) * size_t(drawn.height));
    must(analysis->CreateAlphaTexture(DWRITE_TEXTURE_ALIASED_1x1, &box, drawn.cover.data(),
                                      UINT32(drawn.cover.size())));

    return drawn;
}


std::vector<float> directwrite::advances(const Face& face, std::string_view words) {
    if (words.empty()) {
        return {};
    }

    std::wstring wide = widen(words);
    auto length = UINT32(wide.size());

    ComPtr<IDWriteTextFormat> format;
    must(writer()->CreateTextFormat(face.family.c_str(), nullptr, DWRITE_FONT_WEIGHT(face.weight),
                                    DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                    face.pixels, language, &format));
    must(format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP));

    ComPtr<IDWriteTextLayout> layout;
    must(writer()->CreateTextLayout(wide.data(), length, format.Get(), 0, 0, &layout));

    // Setting any feature turns the usual ones off, so kerning is asked for again.
    ComPtr<IDWriteTypography> typography;
    must(writer()->CreateTypography(&typography));
    must(typography->AddFontFeature({DWRITE_FONT_FEATURE_TAG_KERNING, 1}));
    must(typography->AddFontFeature({DWRITE_FONT_FEATURE_TAG_TABULAR_FIGURES, 1}));
    must(layout->SetTypography(typography.Get(), {0, length}));

    std::vector<DWRITE_CLUSTER_METRICS> clusters(length);
    UINT32 count = 0;
    must(layout->GetClusterMetrics(clusters.data(), length, &count));

    // A cluster is what's drawn as one, such as an e and the accent typed after it.
    std::vector<float> advances;
    size_t unit = 0;

    for (UINT32 index = 0; index < count; index++) {
        size_t end = unit + clusters[index].length;
        float width = clusters[index].width;

        for (; unit < end; unit++) {
            // The second half of a code point that takes two units.
            if (IS_LOW_SURROGATE(wide[unit])) {
                continue;
            }
            advances.push_back(width);
            width = 0;
        }
    }

    return advances;
}


// COM started on this thread for as long as this lives. It's declared before any COM pointer, so
// that they're all let go before it's undone.
struct Com {
    // A thread already set up the other way says RPC_E_CHANGED_MODE, which is fine to work under.
    HRESULT started = CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    ~Com() {
        if (SUCCEEDED(started)) {
            CoUninitialize();
        }
    }
};


std::vector<uint8_t> directwrite::icon(std::string_view markup, int pixels) {
    Com com;
    auto side = UINT(pixels);

    // Direct2D draws into a bitmap of Windows' imaging, which it can do with no card.
    ComPtr<IWICImagingFactory> imaging;
    ComPtr<IWICBitmap> bitmap;
    must(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                          IID_PPV_ARGS(&imaging)));
    must(imaging->CreateBitmap(side, side, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad,
                               &bitmap));

    ComPtr<ID2D1Factory> factory;
    ComPtr<ID2D1RenderTarget> target;
    ComPtr<ID2D1DeviceContext5> context;
    must(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.GetAddressOf()));
    must(factory->CreateWicBitmapRenderTarget(bitmap.Get(), D2D1::RenderTargetProperties(),
                                              &target));
    must(target.As(&context));

    auto whole = "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 256 256\" "
                 "fill=\"#fff\">" +
                 std::string(markup) + "</svg>";
    ComPtr<IStream> stream;
    stream.Attach(SHCreateMemStream(reinterpret_cast<const BYTE*>(whole.data()),
                                    UINT(whole.size())));
    ComPtr<ID2D1SvgDocument> drawing;
    auto size = D2D1::SizeF(float(pixels), float(pixels));
    must(context->CreateSvgDocument(stream.Get(), size, &drawing));

    context->BeginDraw();
    context->Clear(D2D1::ColorF(0, 0));
    context->DrawSvgDocument(drawing.Get());
    must(context->EndDraw());

    std::vector<uint8_t> drawn(size_t(side) * side * channels);
    must(bitmap->CopyPixels(nullptr, side * channels, UINT(drawn.size()), drawn.data()));

    std::vector<uint8_t> cover(size_t(side) * side);
    for (size_t index = 0; index < cover.size(); index++) {
        cover[index] = drawn[index * channels + alpha];
    }

    return cover;
}

} // namespace orrery::ui
