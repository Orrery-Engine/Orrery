// Which rows show, what the keys, the pointer and the wheel do to a list, and drawing it.
#include "ui/lists.h"

#include "ui/controls/control.h"
#include "ui/look.h"
#include "ui/motion.h"

#include <imgui_internal.h>

#include <algorithm>
#include <utility>

namespace orrery::ui {

using lists::Rows;
using lists::Seen;

// How many rows Page Up and Page Down go.
constexpr int page = 8;

// How much of the next row is kept in sight, so that the list doesn't look as if it ended there.
constexpr double peek = 28;

// How long the light takes to slide to another row, in milliseconds.
constexpr float sliding = 170;

// How far one notch of the wheel goes, as on the sheet.
constexpr double notch = 100;

// The scrollbar's width, its least height, and the space between the rows and it.
constexpr float thin = 4;
constexpr float least = 32;
constexpr float beside = 2;


// The lists of this frame so far, and where on the screen the ones that scroll are, now and in the
// last frame.
static std::vector<Seen> frame;
static std::vector<Box> areas, before;

// Where on the screen the list is that Tab has come to in this frame.
static std::optional<Box> landed;


// How tall the heading over a row is, or 0 when it has none.
static float above(const Rows& rows, int row) {
    for (const auto& heading : rows.headings) {
        if (heading.row == row) {
            return heading.tall;
        }
    }

    return 0;
}


double lists::top(const Rows& rows, int row) {
    double down = double(row) * rows.tall;

    for (const Heading& heading : rows.headings) {
        if (heading.row <= row) {
            down += heading.tall;
        }
    }

    return down;
}


double lists::whole(const Rows& rows) { return rows.count > 0 ? top(rows, rows.count - 1) + rows.tall : 0; }


int lists::at(const Rows& rows, double down) {
    int low = 0;
    int high = rows.count;

    // Halved each time, down to the first row that ends further down than this.
    while (low < high) {
        int middle = (low + high) / 2;
        if (top(rows, middle) + rows.tall <= down) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }

    return low;
}


lists::Shown lists::shown(const Rows& rows, double down, float height) {
    int first = at(rows, down);
    int last = first;

    while (last < rows.count && top(rows, last) - above(rows, last) < down + height) {
        last++;
    }

    return {first, last};
}


int lists::stepped(int lit, int by, int count) { return count > 0 ? (lit + by + count) % count : 0; }


int lists::paged(int lit, int by, int count) { return std::clamp(lit + by, 0, std::max(count - 1, 0)); }


// A scroll brought back inside the list.
static double inside(const Rows& rows, double down, float height) {
    return std::clamp(down, 0.0, std::max(lists::whole(rows) - height, 0.0));
}


double lists::sight(const Rows& rows, int row, double down, float height) {
    // The first row brings its heading along, and there's nothing over that.
    double over = row > 0 ? top(rows, row) - peek : 0;
    double under = top(rows, row) + rows.tall + peek;

    down = std::max(down, under - height);
    down = std::min(down, over);
    return inside(rows, down, height);
}


// The row the keys take the light to. Home and End are for the caret when there's one.
static int walked(int lit, int count, bool ends) {
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
        return lists::stepped(lit, 1, count);
    }
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) {
        return lists::stepped(lit, -1, count);
    }
    if (ImGui::IsKeyPressed(ImGuiKey_PageDown)) {
        return lists::paged(lit, page, count);
    }
    if (ImGui::IsKeyPressed(ImGuiKey_PageUp)) {
        return lists::paged(lit, -page, count);
    }
    if (ends && ImGui::IsKeyPressed(ImGuiKey_Home, false)) {
        return 0;
    }
    if (ends && ImGui::IsKeyPressed(ImGuiKey_End, false)) {
        return std::max(count - 1, 0);
    }

    return lit;
}


// Makes the list a place that Tab stops at, and gives back whether it has the keys from that. Leans
// on Tab stopping at whatever says that it can be typed in, on NavActivateId being set for it, and
// on the next Tab going on from the item that's active.
static bool stopped(const Pen& pen, const Box& box) {
    ImGuiContext& imgui = *ImGui::GetCurrentContext();
    ImGuiID id = ImGui::GetID("stop");
    ImGui::ItemAdd({pen.low(box), pen.high(box)}, id, nullptr, ImGuiItemFlags_Inputable);

    if (imgui.NavActivateId == id) {
        ImGui::SetActiveID(id, imgui.CurrentWindow);
        ImGui::SetFocusID(id, imgui.CurrentWindow);

        ImVec2 low = pen.low(box);
        ImVec2 high = pen.high(box);
        landed = Box{low.x, low.y, high.x - low.x, high.y - low.y};
    }
    if (imgui.ActiveId != id) {
        return false;
    }

    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        ImGui::ClearActiveID();
        return false;
    }

    // Or nothing else could be pointed at.
    imgui.ActiveIdAllowOverlap = true;
    return true;
}


// Shows how far down the list is, beside its rows, when there are more than it has room for.
static void scrollbar(const Pen& pen, const Box& box, const Rows& rows, double down) {
    double whole = lists::whole(rows);
    if (whole <= box.h || box.h < least) {
        return;
    }

    float tall = std::max(least, float(box.h * (box.h / whole)));
    float along = float((box.h - tall) * (down / (whole - box.h)));
    pen.fill({box.right() + beside, box.y + along, thin, tall}, thin / 2, rows.bar);
}


std::optional<int> lists::draw(const Pen& pen, const char* name, const Box& box, const Rows& rows, Held& held, bool keys,
                               const std::function<void(const Row&)>& paint) {
    const ImGuiIO& io = ImGui::GetIO();
    ImGui::PushID(name);

    // In a popup on its way out nothing answers, and the light stays where it was.
    bool off = (ImGui::GetCurrentContext()->CurrentItemFlags & ImGuiItemFlags_Disabled) != 0;
    bool over = control::pointed(pen, box);
    bool alone = stopped(pen, box);
    bool heard = (keys || alone) && !off;
    std::optional<int> chosen;

    held.lit = std::clamp(held.lit, 0, std::max(rows.count - 1, 0));
    if (heard) {
        int row = walked(held.lit, rows.count, alone);
        if (row != held.lit) {
            held.lit = row;
            held.down = sight(rows, row, held.down, box.h);
        }

        bool entered = ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false);
        if (entered && rows.count > 0) {
            chosen = held.lit;
        }
    }

    if (over) {
        held.down -= io.MouseWheel * notch;
    }
    held.down = inside(rows, held.down, box.h);

    // Only when it's the pointer that moved. Rows that move under a still one leave the light where
    // the keys put it.
    if (over && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) {
        double down = held.down + double(io.MousePos.y / pen.scale - box.y);
        int row = at(rows, down);
        if (row < rows.count && down >= top(rows, row)) {
            held.lit = row;
        }
    }

    // Where something this far down the list is on the page.
    auto place = [&](double down) { return box.y + float(down - held.down); };
    // Dear ImGui's own, so that no press lands on the part of a row that's cut off.
    ImGui::PushClipRect(pen.low(box), pen.high(box), true);

    bool lights = rows.count > 0 && (keys || alone || over);
    if (lights) {
        float slid = motion::ease(ImGui::GetID("light"), float(top(rows, held.lit)), sliding, motion::quick);
        pen.fill({box.x, place(slid), box.w, rows.tall}, rows.corner, rows.light);
    }

    Shown span = shown(rows, held.down, box.h);
    for (int number = span.first; number < span.last; number++) {
        Box here{box.x, place(top(rows, number)), box.w, rows.tall};

        ImGui::PushID(number);
        if (control::press(pen, "row", here)) {
            held.lit = number;
            chosen = number;
        }
        ImGui::PopID();

        paint({number, here, lights && number == held.lit});
    }

    ImGui::PopClipRect();
    scrollbar(pen, box, rows, held.down);
    ImGui::PopID();

    frame.push_back({name, rows.count, span.last - span.first, held.lit, held.down});
    if (whole(rows) > box.h) {
        ImVec2 low = pen.low(box);
        ImVec2 high = pen.high(box);
        areas.push_back({low.x, low.y, high.x - low.x, high.y - low.y});
    }

    return chosen;
}


void lists::begin() {
    before = std::exchange(areas, {});
    frame.clear();
    landed.reset();
}


std::optional<Box> lists::arrived() { return landed; }


bool lists::pointed() {
    ImVec2 pointer = ImGui::GetIO().MousePos;

    return std::ranges::any_of(before, [&](const Box& area) {
        return pointer.x >= area.x && pointer.x < area.right() && pointer.y >= area.y && pointer.y < area.bottom();
    });
}


const std::vector<Seen>& lists::seen() { return frame; }

} // namespace orrery::ui
