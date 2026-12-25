// The editor's icons as Phosphor drew them, under Phosphor's own names.
#pragma once

#include <span>

namespace orrery::ui::phosphor {

// The inside of an SVG drawing that is 256 across and 256 down.
struct Icon {
    const char* name;
    const char* markup;
};


// The outlines, which are what an icon usually is.
extern const std::span<const Icon> regular;


// The solid ones, for what's selected or switched on. Not every icon has one.
extern const std::span<const Icon> filled;

} // namespace orrery::ui::phosphor
