#include "text.h"
#include "loader.h"
#include <imgui_internal.h>
#include <map>
#include <tuple>
#include <windows.h>

// No weight means the look's own strong one.
struct Type {
    float size;
    int weight;
    const wchar_t* family = L"Segoe UI Variable Text";
};
// In the order of Style. The return key's arrow isn't in the family that has the rest, and Chrome takes it from this one.
static const Type types[] = {{12, 400}, {12, 0}, {12, 700}, {12, 400, L"Cambria Math"}, {13, 400}, {13, 0}, {17, 400}, {17, 0}};
// Above and below the baseline as shares of the size, the same in every Segoe UI file.
static constexpr float ascent = 2210 / 2048.0f, descent = 514 / 2048.0f;
// How many places between two pixels a letter can stand, and how many steps of brightness it's weighed for. Chrome uses the same.
static constexpr int places = 4, lights = 8;

static Way way;
static float scale;
static int heavy;
// Each is made the first time it's asked for. A letter is rasterised once for every font it's drawn in.
static std::map<std::tuple<Style, int, int>, ImFont*> fonts;
// The widths of what has been drawn. Text that keeps changing, such as a clock, would fill this for ever, so when `measured` is full
// it becomes `older`, and whatever nobody has asked for since the last time goes. The limit is a guess at more than a screen holds.
static std::map<std::pair<Style, std::string>, std::vector<float>> measured, older;
static constexpr size_t limit = 1000;

static int weight(Style style) { return types[style].weight ? types[style].weight : heavy; }
static Cut cut(Style style) { return {types[style].family, weight(style), types[style].size * scale}; }

static ImFont* font(Style style, int light = lights - 1, int place = 0) {
    auto& font = fonts[{style, light, place}];
    if (font) return font;
    auto atlas = ImGui::GetIO().Fonts;
    if (way != Way::plain) {
        auto wanted = cut(style);
        wanted.shift = float(place) / places;
        wanted.light = float(light) / (lights - 1);
        return font = loader::add(atlas, wanted);
    }
    // These files are for the plain way, which can't pick a weight out of SegUIVar.ttf.
    // stb_truetype's size is the height of a line where CSS means the height of the em, and Dear ImGui rounds it.
    ImFontConfig about;
    float pixels = types[style].size * scale;
    about.ExtraSizeScale = (ascent + descent) * pixels / std::round(pixels);
    const char* file = weight(style) == 400 ? "segoeui.ttf" : weight(style) == 600 ? "seguisb.ttf" : "segoeuib.ttf";
    return font = atlas->AddFontFromFileTTF((std::string("C:/Windows/Fonts/") + file).c_str(), std::round(pixels), &about);
}

void text::load(Way chosen, float larger, int heavier) {
    for (const auto& [about, font] : fonts) ImGui::GetIO().Fonts->RemoveFont(font);
    fonts.clear();
    measured.clear();
    older.clear();
    way = chosen;
    scale = larger;
    heavy = heavier;
}

static const std::vector<float>& advances(Style style, const std::string& words) {
    auto found = measured.find({style, words});
    if (found != measured.end()) return found->second;
    if (measured.size() == limit) {
        older = std::move(measured);
        measured.clear();
    }
    if (auto kept = older.extract({style, words})) return measured.insert(std::move(kept)).position->second;
    std::wstring wide(words.size(), 0);
    wide.resize(size_t(MultiByteToWideChar(CP_UTF8, 0, words.data(), int(words.size()), wide.data(), int(wide.size()))));
    return measured[{style, words}] = loader::advances(cut(style), wide);
}

float text::width(Style style, const std::string& words) {
    if (way != Way::shaped) return font(style)->CalcTextSizeA(std::round(types[style].size * scale), FLT_MAX, 0, words.c_str()).x / scale;
    float sum = 0;
    for (float each : advances(style, words)) sum += each;
    return sum / scale;
}

float text::until(Style style, const std::string& words, int index) {
    float sum = 0;
    const char *next = words.c_str(), *end = next + index;
    for (float advance : advances(style, words)) {
        if (next >= end) break;
        unsigned letter;
        next += ImTextCharFromUtf8(&letter, next, nullptr);
        sum += advance;
    }
    return sum / scale;
}

int text::at(Style style, const std::string& words, float x) {
    float left = 0;
    const char* next = words.c_str();
    for (float advance : advances(style, words)) {
        if (x * scale < left + advance / 2) break;
        unsigned letter;
        next += ImTextCharFromUtf8(&letter, next, nullptr);
        left += advance;
    }
    return int(next - words.c_str());
}

float text::tall(Style style) {
    float pixels = types[style].size * scale;
    return (std::round(pixels * ascent) + std::round(pixels * descent)) / scale;
}

void text::draw(const Pen& pen, Style style, float x, float y, float line, ImU32 colour, const std::string& words) {
    float pixels = types[style].size * pen.scale, size = std::round(pixels);
    // Chrome rounds the two halves of the font's height by themselves and drops the odd half pixel.
    float up = std::round(pixels * ascent), down = std::round(pixels * descent);
    float baseline = pen.snap(y + std::floor((line * pen.scale - up - down) / 2) / pen.scale) + up;
    auto shade = ImGui::ColorConvertU32ToFloat4(colour);
    int light = int((0.2126f * shade.x + 0.7152f * shade.y + 0.0722f * shade.z) * (lights - 0.01f));
    if (way != Way::shaped) {
        auto whole = font(style, light);
        pen.list->AddText(whole, size, {x * pen.scale, baseline - std::round(whole->GetFontBaked(size)->Ascent)}, colour, words.c_str());
        return;
    }

    float at = x * pen.scale;
    const char* next = words.c_str();
    for (float advance : advances(style, words)) {
        unsigned letter;
        next += ImTextCharFromUtf8(&letter, next, nullptr);
        float quarter = std::floor(at * places + 0.5f), whole = std::floor(quarter / places);
        auto baked = font(style, light, int(quarter - whole * places))->GetFontBaked(size);
        auto glyph = baked->FindGlyph(ImWchar(letter));
        at += advance;
        if (!glyph->Visible) continue;
        ImVec2 from{whole, baseline - baked->Ascent};
        pen.list->AddImage(ImGui::GetIO().Fonts->TexRef, {from.x + glyph->X0, from.y + glyph->Y0}, {from.x + glyph->X1, from.y + glyph->Y1}, {glyph->U0, glyph->V0}, {glyph->U1, glyph->V1}, colour);
    }
}
