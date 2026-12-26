// The popup that adds a component: .adder in prototypes/editor/frame.css, and offer in
// inspector.js.
#include "ui/look.h"
#include "ui/match.h"
#include "ui/popup.h"
#include "ui/sample/parts.h"
#include "ui/text.h"

#include <algorithm>
#include <cstddef>

namespace orrery::ui {

// The popup's name, which the inspector's button opens it by, and its search line's.
constexpr const char* name = "components";
constexpr const char* field = "component";

// Its width and the space round what's in it.
constexpr float wide = 328;
constexpr float padding = 8;

// The search field's height and the space under it.
constexpr float searchTall = 28;
constexpr float under = 8;

// The space round what's written in a row, the height of its name and of its values, and of it all.
constexpr float inside = 8;
constexpr float nameTall = 18;
constexpr float valuesTall = 16;
constexpr float rowTall = inside + nameTall + valuesTall + inside;


// A component by its name in a scene's files, and as a person reads it, with what it has.
struct Component {
    const char* name;
    const char* words;
    const char* values;
};

// From the prototype's scene.js.
constexpr Component all[] = {
    {"transform", "Transform", "position, rotation, scale"},
    {"light", "Light", "kind, colour, lumens"},
    {"mesh", "Mesh", "asset, shadows"},
    {"script", "Script", "file, open angle, sound"},
    {"camera", "Camera", "view"},
    {"sound", "Sound", "event, volume"},
    {"trigger", "Trigger", "size"},
};


// The components that a lamp doesn't have. The one that was chosen just now counts as one, or the
// popup would change its size on its way out.
static std::vector<const Component*> spares(const sample::Lamp& lamp, const std::string& chosen) {
    std::vector<const Component*> spare;

    for (const Component& each : all) {
        std::string called = each.name;
        bool owned = called == "transform" || called == "light" || std::ranges::count(lamp.added, called) > 0;
        if (!owned || called == chosen) {
            spare.push_back(&each);
        }
    }

    return spare;
}


// The ones that fit what's typed. One whose own name does comes before one that only has a value by
// that name.
static std::vector<const Component*> fitting(const std::vector<const Component*>& spare, const std::string& words) {
    std::string wanted = match::trimmed(words);
    std::vector<const Component*> named;
    std::vector<const Component*> valued;

    for (const Component* each : spare) {
        if (std::string(each->name).find(wanted) != std::string::npos) {
            named.push_back(each);
        } else if (std::string(each->values).find(wanted) != std::string::npos) {
            valued.push_back(each);
        }
    }

    named.insert(named.end(), valued.begin(), valued.end());
    return named;
}


static void draw(const Pen& pen, const Component& component, const Box& box) {
    float left = box.x + inside;
    float top = box.y + inside;

    text::draw(pen, body, left, top, nameTall, pen.look.ink, component.words);
    text::draw(pen, fine, left, top + nameTall, valuesTall, pen.look.faint, component.values);
}


std::optional<std::string> sample::components(const Pen& pen, const Box& window, Lamp& lamp, Search& search) {
    search::refresh(search, name);

    // The height goes by what was typed up to the last frame, as the field that hears this frame's
    // keys is inside the panel.
    auto spare = spares(lamp, search.chosen);
    auto found = fitting(spare, search.words);
    float over = searchTall + under;
    float needed = found.empty() ? inside + valuesTall + inside : float(found.size()) * rowTall;
    float tall = std::max(std::min(over + needed, popup::room(padding, window)), over);

    auto pane = popup::begin(pen, name, wide - 2 * padding, tall, padding, window);
    if (!pane) {
        return std::nullopt;
    }

    const Box& box = pane->box;
    search::take(search, search::field(pane->pen, field, {box.x, box.y, box.w, searchTall}, "Find a component", search.words));
    popup::keep(field);
    found = fitting(spare, search.words);

    if (found.empty()) {
        std::string none = spare.empty() ? lamp.name + " has every component." : "No component has that name.";
        std::string fits = text::fit(fine, none, box.w - 2 * inside);
        text::draw(pane->pen, fine, box.x + inside, box.y + over + inside, valuesTall, pane->pen.look.faint, fits);
    }

    lists::Rows rows{
        .count = int(found.size()),
        .tall = rowTall,
        .corner = look::tight,
        .light = pen.look.fill,
        .bar = pen.look.thumb,
    };
    auto row = [&](const lists::Row& each) { draw(pane->pen, *found[size_t(each.number)], each.box); };
    auto chosen = lists::draw(pane->pen, name, {box.x, box.y + over, box.w, box.h - over}, rows, search.rows, true, row);

    std::optional<std::string> added;
    if (chosen) {
        const Component& component = *found[size_t(*chosen)];
        search.chosen = component.name;
        lamp.added.push_back(component.name);
        lamp.steps++;
        added = component.words;
        popup::shut();
    }

    popup::end();
    return added;
}

} // namespace orrery::ui
