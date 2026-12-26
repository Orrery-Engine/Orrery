// Dear ImGui holds the letters in its texture, and we place each one ourselves. Its own way kerns
// nothing and starts every letter on a whole pixel.
#include "ui/text.h"

#include "ui/directwrite.h"
#include "ui/font.h"
#include "ui/look.h"

#include <imgui_internal.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <map>
#include <memory>
#include <tuple>
#include <utility>
#include <vector>

namespace orrery::ui {

// How many places between two pixels a letter can start at, and how many steps of brightness it's
// weighed for. Chrome uses the same.
constexpr int places = 4;
constexpr int lights = 8;

// The widths kept of what has been drawn. It's a guess at more than a screen ever holds.
constexpr size_t limit = 1000;

// The weights that don't change between dark and light.
constexpr int regular = 400;
constexpr int bold = 700;


// A style's size, and its weight, which is 0 for the look's own strong one.
struct Type {
    float size;
    int weight;
};

// In the order of Style.
constexpr Type types[] = {
    {look::little, regular}, {look::little, 0},      {look::little, bold}, {look::normal, regular},
    {look::normal, 0},       {look::large, regular}, {look::large, 0},
};


using Widths = std::map<std::pair<Style, std::string>, std::vector<float>>;

static float scale = 1;
static std::array<std::shared_ptr<directwrite::Face>, std::size(types)> faces;

// By style, step of brightness and place between two pixels. Each is made when it's first drawn in.
static std::map<std::tuple<Style, int, int>, ImFont*> fonts;

// How far each letter moves the next along, for what has been drawn. Text that keeps changing, such
// as a clock, would fill this for ever. When recent is full it becomes older, and whatever nobody
// has asked for since the last time goes.
static Widths recent, older;


Result<Ok> text::load(float larger, int heavy) {
    ImFontAtlas& atlas = *ImGui::GetIO().Fonts;
    for (const auto& [about, font] : fonts) {
        atlas.RemoveFont(font);
    }

    fonts.clear();
    recent.clear();
    older.clear();
    scale = larger;

    for (size_t index = 0; index < faces.size(); index++) {
        int weight = types[index].weight ? types[index].weight : heavy;
        auto face = directwrite::open({look::family, weight, types[index].size * scale});
        if (!face.ok()) {
            return face.error();
        }
        faces[index] = face.value();
    }

    return Ok{};
}


// The font for a style, a step of brightness and a place between two pixels.
static ImFont* find(Style style, int light, int place) {
    ImFont*& found = fonts[{style, light, place}];

    if (!found) {
        float brightness = float(light) / (lights - 1);
        float shift = float(place) / places;
        float size = std::round(types[style].size * scale);
        found = font::add(*ImGui::GetIO().Fonts, faces[style], size, brightness, shift);
    }

    return found;
}


// How far each letter moves the next along, in the screen's pixels.
static const std::vector<float>& advances(Style style, const std::string& words) {
    std::pair key{style, words};
    if (auto found = recent.find(key); found != recent.end()) {
        return found->second;
    }

    if (recent.size() == limit) {
        older = std::exchange(recent, {});
    }
    if (auto kept = older.extract(key)) {
        return recent.insert(std::move(kept)).position->second;
    }

    return recent[key] = directwrite::advances(*faces[style], words);
}


float text::width(Style style, const std::string& words) {
    float sum = 0;
    for (float advance : advances(style, words)) {
        sum += advance;
    }

    return sum / scale;
}


float text::until(Style style, const std::string& words, int byte) {
    float sum = 0;
    const char* next = words.c_str();
    const char* end = next + byte;

    for (float advance : advances(style, words)) {
        if (next >= end) {
            break;
        }

        unsigned letter = 0;
        next += ImTextCharFromUtf8(&letter, next, nullptr);
        sum += advance;
    }

    return sum / scale;
}


int text::at(Style style, const std::string& words, float x) {
    float left = 0;
    const char* next = words.c_str();

    for (float advance : advances(style, words)) {
        if (x * scale < left + advance / 2) {
            break;
        }

        unsigned letter = 0;
        next += ImTextCharFromUtf8(&letter, next, nullptr);
        left += advance;
    }

    return int(next - words.c_str());
}


std::string text::fit(Style style, const std::string& words, float room) {
    if (width(style, words) <= room) {
        return words;
    }

    const std::string dots = "\u2026";
    float left = room - width(style, dots);
    float sum = 0;
    const char* next = words.c_str();

    for (float advance : advances(style, words)) {
        sum += advance / scale;
        if (sum > left) {
            break;
        }

        unsigned letter = 0;
        next += ImTextCharFromUtf8(&letter, next, nullptr);
    }

    std::string kept = words.substr(0, size_t(next - words.c_str()));
    kept.erase(kept.find_last_not_of(' ') + 1);
    return kept + dots;
}


float text::tall(Style style) {
    auto height = directwrite::height(*faces[style]);

    return (height.up + height.down) / scale;
}


// Which step of brightness a colour is weighed as.
static int step(ImU32 colour) {
    auto part = ImGui::ColorConvertU32ToFloat4(colour);
    float light = 0.2126f * part.x + 0.7152f * part.y + 0.0722f * part.z;

    // A little short of the whole, so that white is the last step and not one past it.
    return int(light * (lights - 0.01f));
}


void text::draw(const Pen& pen, Style style, float x, float y, float line, ImU32 colour, const std::string& words) {
    // Chrome drops the odd half pixel when it centres the font's height in the line.
    auto height = directwrite::height(*faces[style]);
    float spare = std::floor((line * pen.scale - height.up - height.down) / 2);
    float top = pen.snap(y + spare / pen.scale);

    int light = step(colour);
    float size = std::round(types[style].size * pen.scale);
    float at = x * pen.scale;
    const char* next = words.c_str();

    for (float advance : advances(style, words)) {
        unsigned letter = 0;
        next += ImTextCharFromUtf8(&letter, next, nullptr);

        // The nearest place a letter can start, as a whole pixel and a place after it.
        float nearest = std::floor(at * places + 0.5f);
        float left = std::floor(nearest / places);
        int place = int(nearest - left * places);
        at += advance;

        const ImFontGlyph& glyph = *find(style, light, place)->GetFontBaked(size)->FindGlyph(ImWchar(letter));
        if (!glyph.Visible) {
            continue;
        }

        // Asked for after the letter, which may have made the atlas move to a larger texture.
        ImTextureRef atlas = ImGui::GetIO().Fonts->TexRef;
        ImVec2 from{left + glyph.X0, top + glyph.Y0};
        ImVec2 to{left + glyph.X1, top + glyph.Y1};
        pen.list->AddImage(atlas, from, to, {glyph.U0, glyph.V0}, {glyph.U1, glyph.V1}, colour);
    }
}

} // namespace orrery::ui
