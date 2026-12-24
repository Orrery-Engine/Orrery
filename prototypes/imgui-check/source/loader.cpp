#include "loader.h"
#include <array>
#include <cmath>
#include <dwrite_3.h>
#include <imgui_internal.h>
#include <memory>
#include <stdexcept>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

struct Face {
    ComPtr<IDWriteFontFace> face;
    float pixels, shift;
    // How much of a pixel to colour, for how much of it the letter covers.
    std::array<unsigned char, 256> weight;
};

static void check(HRESULT code) {
    if (FAILED(code)) throw std::runtime_error("DirectWrite couldn't load or draw a font.");
}

static IDWriteFactory6* writer() {
    static ComPtr<IDWriteFactory6> factory;
    if (!factory) check(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory6), reinterpret_cast<IUnknown**>(factory.GetAddressOf())));
    return factory.Get();
}

// Chrome's correction, from Skia's SkMaskGamma. It mixes the letter's brightness with that of a guessed background, its opposite, as
// light adds up, then works out how much colour gives the same answer where colours are mixed as they're written.
static std::array<unsigned char, 256> weigh(float light) {
    // What Windows is set to for text, which Chrome follows as well.
    ComPtr<IDWriteRenderingParams> all;
    ComPtr<IDWriteRenderingParams1> settings;
    check(writer()->CreateRenderingParams(&all));
    check(all.As(&settings));
    // Windows keeps a contrast of its own for grey edges, which is what these letters have. It hardly touches pale letters, and with
    // the one for coloured edges dark letters come out too thin.
    float gamma = settings->GetGamma(), contrast = settings->GetGrayscaleEnhancedContrast();
    float behind = 1 - light, lightSum = std::pow(light, gamma), behindSum = std::pow(behind, gamma);
    std::array<unsigned char, 256> weight;
    for (int index = 0; index < 256; index++) {
        float cover = index / 255.0f;
        cover += (1 - cover) * contrast * behindSum * cover;
        // Halfway grey is its own opposite, and there's nothing to correct.
        if (std::abs(light - behind) > 1 / 256.0f) cover = (std::pow(lightSum * cover + behindSum * (1 - cover), 1 / gamma) - behind) / (light - behind);
        weight[index] = static_cast<unsigned char>(cover * 255 + 0.5f);
    }
    return weight;
}

static bool begin(ImFontAtlas*, ImFontConfig* source) {
    auto& cut = *static_cast<const Cut*>(source->FontData);
    ComPtr<IDWriteFontCollection> installed;
    check(static_cast<IDWriteFactory*>(writer())->GetSystemFontCollection(&installed));
    UINT32 index;
    BOOL exists;
    check(installed->FindFamilyName(cut.family, &index, &exists));
    if (!exists) return false;

    ComPtr<IDWriteFontFamily> family;
    ComPtr<IDWriteFont> font;
    auto face = std::make_unique<Face>();
    check(installed->GetFontFamily(index, &family));
    check(family->GetFirstMatchingFont(DWRITE_FONT_WEIGHT(cut.weight), DWRITE_FONT_STRETCH_NORMAL, DWRITE_FONT_STYLE_NORMAL, &font));
    check(font->CreateFontFace(&face->face));
    face->pixels = cut.pixels;
    face->shift = cut.shift;
    face->weight = weigh(cut.light);
    source->FontLoaderData = face.release();
    return true;
}

static void end(ImFontAtlas*, ImFontConfig* source) {
    delete static_cast<Face*>(source->FontLoaderData);
    source->FontLoaderData = nullptr;
}

static UINT16 find(const Face& face, ImWchar letter) {
    UINT32 point = letter;
    UINT16 glyph = 0;
    check(face.face->GetGlyphIndices(&point, 1, &glyph));
    if (letter < '0' || letter > '9') return glyph;

    // Segoe's own 1 is narrower than its other figures. The one that lines up in a column has to be asked for.
    ComPtr<IDWriteTextAnalyzer> analyzer;
    check(writer()->CreateTextAnalyzer(&analyzer));
    auto text = wchar_t(letter);
    DWRITE_SCRIPT_ANALYSIS script{};
    DWRITE_FONT_FEATURE tabular{DWRITE_FONT_FEATURE_TAG_TABULAR_FIGURES, 1};
    DWRITE_TYPOGRAPHIC_FEATURES features{&tabular, 1};
    const DWRITE_TYPOGRAPHIC_FEATURES* list = &features;
    UINT32 length = 1, count;
    UINT16 cluster, glyphs[4];
    DWRITE_SHAPING_TEXT_PROPERTIES textAbout;
    DWRITE_SHAPING_GLYPH_PROPERTIES glyphAbout[4];
    check(analyzer->GetGlyphs(&text, 1, face.face.Get(), FALSE, FALSE, &script, L"en", nullptr, &list, &length, 1, 4, &cluster, &textAbout, glyphs, glyphAbout, &count));
    return glyphs[0];
}

static bool contains(ImFontAtlas*, ImFontConfig* source, ImWchar letter) { return find(*static_cast<Face*>(source->FontLoaderData), letter) != 0; }

static bool measure(ImFontAtlas*, ImFontConfig* source, ImFontBaked* baked, void*) {
    auto& face = *static_cast<Face*>(source->FontLoaderData);
    DWRITE_FONT_METRICS metrics;
    face.face->GetMetrics(&metrics);
    baked->Ascent = std::round(metrics.ascent * face.pixels / metrics.designUnitsPerEm);
    baked->Descent = -std::round(metrics.descent * face.pixels / metrics.designUnitsPerEm);
    return true;
}

static bool render(ImFontAtlas* atlas, ImFontConfig* source, ImFontBaked* baked, void*, ImWchar letter, ImFontGlyph* out, float* advance) {
    auto& face = *static_cast<Face*>(source->FontLoaderData);
    UINT16 glyph = find(face, letter);
    if (!glyph) return false;

    DWRITE_FONT_METRICS metrics;
    DWRITE_GLYPH_METRICS about;
    face.face->GetMetrics(&metrics);
    check(face.face->GetDesignGlyphMetrics(&glyph, 1, &about));
    float along = about.advanceWidth * face.pixels / metrics.designUnitsPerEm;
    if (advance) {
        *advance = along;
        return true;
    }
    out->Codepoint = letter;
    out->AdvanceX = along;

    DWRITE_GLYPH_RUN run{face.face.Get(), face.pixels, 1, &glyph};
    ComPtr<IDWriteGlyphRunAnalysis> analysis;
    check(writer()->CreateGlyphRunAnalysis(&run, nullptr, DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC, DWRITE_MEASURING_MODE_NATURAL, DWRITE_GRID_FIT_MODE_ENABLED, DWRITE_TEXT_ANTIALIAS_MODE_GRAYSCALE, face.shift, 0, &analysis));
    RECT box;
    check(analysis->GetAlphaTextureBounds(DWRITE_TEXTURE_ALIASED_1x1, &box));
    int wide = box.right - box.left, tall = box.bottom - box.top;
    if (wide <= 0 || tall <= 0) return true;

    std::vector<unsigned char> pixels(size_t(wide) * tall);
    check(analysis->CreateAlphaTexture(DWRITE_TEXTURE_ALIASED_1x1, &box, pixels.data(), UINT32(pixels.size())));
    for (auto& each : pixels) each = face.weight[each];
    auto id = ImFontAtlasPackAddRect(atlas, wide, tall);
    if (id == ImFontAtlasRectId_Invalid) return false;
    out->X0 = float(box.left);
    out->Y0 = box.top + baked->Ascent;
    out->X1 = float(box.right);
    out->Y1 = box.bottom + baked->Ascent;
    out->Visible = true;
    out->PackId = id;
    ImFontAtlasBakedSetFontGlyphBitmap(atlas, baked, source, out, ImFontAtlasPackGetRect(atlas, id), pixels.data(), ImTextureFormat_Alpha8, wide);
    return true;
}

ImFont* loader::add(ImFontAtlas* atlas, const Cut& cut) {
    static ImFontLoader loader;
    loader.Name = "DirectWrite";
    loader.FontSrcInit = begin;
    loader.FontSrcDestroy = end;
    loader.FontSrcContainsGlyph = contains;
    loader.FontBakedInit = measure;
    loader.FontBakedLoadGlyph = render;

    // `begin` reads the cut during AddFont and nothing does afterwards, so it can go out of scope.
    ImFontConfig about;
    about.FontLoader = &loader;
    about.FontData = const_cast<Cut*>(&cut);
    about.FontDataSize = sizeof cut;
    about.FontDataOwnedByAtlas = false;
    about.SizePixels = std::round(cut.pixels);
    return atlas->AddFont(&about);
}

std::vector<float> loader::advances(const Cut& cut, const std::wstring& words) {
    ComPtr<IDWriteTextFormat> format;
    ComPtr<IDWriteTextLayout> layout;
    ComPtr<IDWriteTypography> typography;
    auto length = UINT32(words.size());
    check(writer()->CreateTextFormat(cut.family, nullptr, DWRITE_FONT_WEIGHT(cut.weight), DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, cut.pixels, L"en", &format));
    check(format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP));
    check(writer()->CreateTextLayout(words.data(), length, format.Get(), 0, 0, &layout));
    check(writer()->CreateTypography(&typography));
    // Setting any feature turns the usual ones off, so kerning is asked for again.
    check(typography->AddFontFeature({DWRITE_FONT_FEATURE_TAG_KERNING, 1}));
    check(typography->AddFontFeature({DWRITE_FONT_FEATURE_TAG_TABULAR_FIGURES, 1}));
    check(layout->SetTypography(typography.Get(), {0, length}));

    std::vector<DWRITE_CLUSTER_METRICS> clusters(length);
    UINT32 count = 0;
    check(layout->GetClusterMetrics(clusters.data(), length, &count));
    std::vector<float> advances;
    for (UINT32 index = 0; index < count; index++) advances.push_back(clusters[index].width);
    return advances;
}
