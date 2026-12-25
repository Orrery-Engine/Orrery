// Icons lie in Dear ImGui's own texture beside the letters, so both go to the card together.
#include "ui/icon.h"

#include "ui/directwrite.h"
#include "ui/phosphor.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace orrery::ui {

// A drawing at a size in the screen's pixels.
struct Print {
    const phosphor::Icon* icon;
    int pixels;

    auto operator<=>(const Print&) const = default;
};

// Where each lies in the texture, by Dear ImGui's number for the place. Each is drawn when it's
// first asked for.
static std::map<Print, ImFontAtlasRectId> places;


static const phosphor::Icon& find(std::string_view name, icon::Weight weight) {
    bool filled = weight == icon::Weight::filled;
    auto icons = filled ? phosphor::filled : phosphor::regular;

    auto found = std::ranges::find(icons, name, [](const auto& icon) {
        return std::string_view(icon.name);
    });
    if (found == icons.end()) {
        auto kind = filled ? "filled icon" : "icon";
        throw std::invalid_argument("There's no " + std::string(kind) + " called " +
                                    std::string(name) + " in phosphor.cpp.");
    }

    return *found;
}


// Draws an icon in white and puts it in the texture. Gives back Dear ImGui's number for the place.
static ImFontAtlasRectId add(const Print& print) {
    std::vector<uint8_t> cover = directwrite::icon(print.icon->markup, print.pixels);

    ImFontAtlas& atlas = *ImGui::GetIO().Fonts;
    ImFontAtlasRect place;
    ImFontAtlasRectId id = atlas.AddCustomRect(print.pixels, print.pixels, &place);
    if (id == ImFontAtlasRectId_Invalid) {
        throw std::runtime_error("There's no room left for icons in Dear ImGui's texture.");
    }

    auto next = cover.begin();

    for (int line = 0; line < print.pixels; line++) {
        auto row = static_cast<ImU32*>(atlas.TexData->GetPixelsAt(place.x, place.y + line));
        for (int column = 0; column < print.pixels; column++) {
            row[column] = IM_COL32(255, 255, 255, *next++);
        }
    }

    return id;
}


void icon::draw(
    const Pen& pen,
    std::string_view name,
    float x,
    float y,
    float size,
    ImU32 colour,
    Weight weight
) {
    Print print{&find(name, weight), int(std::round(size * pen.scale))};
    auto found = places.find(print);
    if (found == places.end()) {
        found = places.emplace(print, add(print)).first;
    }

    // Asked for every time, as everything moves when the texture grows.
    ImFontAtlas& atlas = *ImGui::GetIO().Fonts;
    ImFontAtlasRect place;
    atlas.GetCustomRect(found->second, &place);

    ImVec2 low{pen.snap(x), pen.snap(y)};
    ImVec2 high{low.x + float(print.pixels), low.y + float(print.pixels)};
    pen.list->AddImage(atlas.TexRef, low, high, place.uv0, place.uv1, colour);
}

} // namespace orrery::ui
