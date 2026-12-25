// The loader that Dear ImGui calls for each letter it hasn't got in its texture yet.
#include "ui/font.h"

#include <imgui_internal.h>

#include <cmath>
#include <utility>
#include <vector>

namespace orrery::ui {

// How strongly Chrome colours letters on the laptop where the look was approved. They're fixed,
// though Windows has settings for both. It keeps those for each screen and gives out the main
// one's, and with another screen as the main one our dark letters came out up to 8% heavier while
// Chrome's stayed as they were. This contrast is the one for grey edges. Windows has a lower one
// for coloured edges, and with that dark letters on a pale panel are too thin.
constexpr float gamma = 2.2f;
constexpr float contrast = 1;

// Brightnesses closer than this to their opposite are left uncorrected, as the correction divides
// by the distance between the two.
constexpr float middle = 1 / 256.0f;


// What a font of ours keeps in Dear ImGui's hands.
struct Loaded {
    std::shared_ptr<directwrite::Face> face;
    float shift = 0;
    font::Weights weights;
};


// Chrome's own correction, from Skia's SkMaskGamma. It guesses that what's behind a letter is as
// dark as the letter is bright, mixes the two as light adds up, and works out how much colour gives
// the same answer where colours are mixed as they're written.
font::Weights font::weigh(float light) {
    float behind = 1 - light;
    float letter = std::pow(light, gamma);
    float ground = std::pow(behind, gamma);

    Weights weights;

    for (size_t index = 0; index < weights.size(); index++) {
        float cover = index / 255.0f;
        cover += (1 - cover) * contrast * ground * cover;

        if (std::abs(light - behind) > middle) {
            float mixed = letter * cover + ground * (1 - cover);
            cover = (std::pow(mixed, 1 / gamma) - behind) / (light - behind);
        }

        weights[index] = uint8_t(cover * 255 + 0.5f);
    }

    return weights;
}


static Loaded& loaded(const ImFontConfig* source) {
    return *static_cast<Loaded*>(source->FontLoaderData);
}


// AddFont calls this before it returns, with what add passed it.
static bool begin(ImFontAtlas*, ImFontConfig* source) {
    source->FontLoaderData = new Loaded(*static_cast<const Loaded*>(source->FontData));

    return true;
}


static void end(ImFontAtlas*, ImFontConfig* source) {
    delete static_cast<Loaded*>(source->FontLoaderData);
    source->FontLoaderData = nullptr;
}


static bool contains(ImFontAtlas*, ImFontConfig* source, ImWchar letter) {
    return directwrite::has(*loaded(source).face, letter);
}


static bool measure(ImFontAtlas*, ImFontConfig* source, ImFontBaked* baked, void*) {
    auto height = directwrite::height(*loaded(source).face);
    baked->Ascent = height.up;
    baked->Descent = -height.down;

    return true;
}


// Draws a letter and puts it in the atlas. With advance set, only how far it moves the next one
// along is wanted.
static bool render(
    ImFontAtlas* atlas,
    ImFontConfig* source,
    ImFontBaked* baked,
    void*,
    ImWchar letter,
    ImFontGlyph* glyph,
    float* advance
) {
    const Loaded& font = loaded(source);
    auto drawn = directwrite::draw(*font.face, letter, font.shift);
    if (!drawn) {
        return false;
    }

    if (advance) {
        *advance = drawn->advance;
        return true;
    }

    glyph->Codepoint = letter;
    glyph->AdvanceX = drawn->advance;
    if (drawn->cover.empty()) {
        return true;
    }

    for (auto& pixel : drawn->cover) {
        pixel = font.weights[pixel];
    }

    auto place = ImFontAtlasPackAddRect(atlas, drawn->width, drawn->height);
    if (place == ImFontAtlasRectId_Invalid) {
        return false;
    }

    glyph->X0 = float(drawn->left);
    glyph->Y0 = float(drawn->top) + baked->Ascent;
    glyph->X1 = glyph->X0 + float(drawn->width);
    glyph->Y1 = glyph->Y0 + float(drawn->height);
    glyph->Visible = true;
    glyph->PackId = place;
    ImFontAtlasBakedSetFontGlyphBitmap(atlas, baked, source, glyph,
                                       ImFontAtlasPackGetRect(atlas, place), drawn->cover.data(),
                                       ImTextureFormat_Alpha8, drawn->width);

    return true;
}


ImFont* font::add(
    ImFontAtlas& atlas,
    std::shared_ptr<directwrite::Face> face,
    float size,
    float light,
    float shift
) {
    static const ImFontLoader loader = [] {
        ImFontLoader made;
        made.Name = "DirectWrite";
        made.FontSrcInit = begin;
        made.FontSrcDestroy = end;
        made.FontSrcContainsGlyph = contains;
        made.FontBakedInit = measure;
        made.FontBakedLoadGlyph = render;
        return made;
    }();

    Loaded wanted{std::move(face), shift, weigh(light)};

    // begin copies wanted during AddFont and nothing reads it afterwards.
    ImFontConfig config;
    config.FontLoader = &loader;
    config.FontData = &wanted;
    config.FontDataSize = int(sizeof(wanted));
    config.FontDataOwnedByAtlas = false;
    config.SizePixels = size;

    return atlas.AddFont(&config);
}

} // namespace orrery::ui
