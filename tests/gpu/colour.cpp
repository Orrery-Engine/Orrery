// The colour picker, its patch and its field, used by script on the sample's lamp, and the
// arithmetic behind them.
#include "editor.h"

#include "core/json.h"
#include "ui/colour.h"
#include "ui/controls/picker.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

// Not ui, as its colour is a namespace and gpu.h has a function of that name. The engine has a
// Colour of its own too, so ours is written in full.
using namespace orrery;
using ui::Tint;

namespace {

// The sheet's size. A machine with no graphics card takes about half a second over a frame of 1920 by
// 1080, and the inspector is as wide in a narrower one.
constexpr const char* size = "1280x1080";

// Where the picker opens in it: the square, and the strip under it.
const ui::Box square{1024, 408, 208, 136};
const ui::Box strip{1024, 556, 208, 12};

// The script's steps that go with them.
const std::string click = "press\nrelease\n";
const std::string aside = "point 640 900\n";
const std::string pick = "point 1026 376\n" + click;
const std::string figures = "point 1140 376\n" + click;

// Three quarters of the way across the square and up it, and halfway along the strip.
const std::string inside = "point 1180 442\n";
const std::string halfway = "point 1128 562\n";

// The lamp's own colour, which it starts with.
const ui::Colour flame{1, 184 / 255.0, 102 / 255.0};
const double flameHue = 32.156863;

// How far a pixel may be from the colour worked out for it, out of 255. The card rounds at each of
// the two fills, and the corners' own colours are rounded before that.
constexpr int rounding = 2;


struct Seen {
    std::vector<int> colour; // the lamp's, as --state has it
    double steps = 0;
    bool shadows = false;
    Picture picture;
};


// What there is to see once a script has been played. Nothing moves, so that no frames go on that.
Seen seen(const std::string& script) {
    Temporary folder{L"orrery colour"};
    auto steps = scripted(folder, script);
    auto shot = folder.path / "test.png";

    auto ended = edit({"--sheet", "--size", size, "--state", "--movement", "off", "--script", steps, "--shot", platform::spell(shot)});
    INFO(ended.printed);
    REQUIRE(ended.code == 0);

    auto state = parse(ended.printed.substr(ended.printed.find('{')));
    REQUIRE(state.ok());
    Json lamp = state.value()["panels"]["sheet"]["lamp"];

    Seen seen{.steps = lamp["steps"].asNumber(), .shadows = lamp["shadows"].asBool(), .picture = saved(shot)};
    for (const Json& part : lamp["colour"].asList()) {
        seen.colour.push_back(int(part.asNumber()));
    }

    return seen;
}


// The steps that make the lamp blue, and what there is to see after them. Two tests ask, and it's
// played once.
const std::string bluer = figures + "type 3366CC\nkey Enter\n";

const Seen& blue() {
    static const Seen once = seen(bluer + aside);

    return once;
}


// The patch, in its middle.
std::vector<int> patch(const Picture& picture) { return colour(picture, 1026, 376); }


// Checks that a pixel has this colour.
void shows(const Picture& picture, int x, int y, const ui::Colour& wanted) {
    auto found = colour(picture, x, y);

    for (size_t part = 0; part < wanted.size(); part++) {
        INFO(x, ", ", y, " part ", part, ": ", found[part], " for ", wanted[part] * 255);
        CHECK(std::abs(found[part] - wanted[part] * 255) <= rounding);
    }
}


// How far apart two colours are, in the part where they differ most.
double apart(const ui::Colour& one, const ui::Colour& other) {
    double most = 0;
    for (size_t part = 0; part < one.size(); part++) {
        most = std::max(most, std::abs(one[part] - other[part]));
    }

    return most;
}

} // namespace


// It starts from another colour, or it would pass with nothing done.
TEST_CASE("a hex of FFB866 sets the swatch to 255, 184, 102" * doctest::skip(!gpu())) {
    CHECK(blue().colour == std::vector{51, 102, 204});
    CHECK(patch(blue().picture) == std::vector{51, 102, 204});

    auto back = seen(bluer + figures + "type #ffb866\nkey Enter\n" + aside);
    CHECK(back.colour == std::vector{255, 184, 102});
    CHECK(patch(back.picture) == std::vector{255, 184, 102});
    CHECK(back.steps == 2);
}


TEST_CASE("a hex that isn't a colour puts the old one back" * doctest::skip(!gpu())) {
    auto after = seen(bluer + figures + "type zebra\nkey Enter\n" + figures + "type FFB866\nkey Escape\n" + aside);

    CHECK(after.colour == std::vector{51, 102, 204});
    CHECK(after.steps == 1);

    // The patch and the figures in the field are as they were.
    int changed = 0;
    for (int y = 362; y < 390; y++) {
        for (int x = 1012; x < 1256; x++) {
            changed += colour(blue().picture, x, y) != colour(after.picture, x, y);
        }
    }
    CHECK(changed == 0);
}


// A picked colour is rarely a whole step out of 255, and the figures are.
TEST_CASE("typing the figures a field already shows changes nothing" * doctest::skip(!gpu())) {
    auto same = seen(pick + inside + click + "key Escape\n" + figures + "type BF7D30\nkey Enter\n" + aside);

    CHECK(same.colour == std::vector{191, 125, 48});
    CHECK(same.steps == 1);

    // The picker is shut, so nothing's shadow is on the patch.
    CHECK(patch(same.picture) == std::vector{191, 125, 48});
}


TEST_CASE("a drag past the square's corner stops at the full colour" * doctest::skip(!gpu())) {
    auto dragged = seen(pick + inside + "press\npoint 1279 300\nrelease\n");

    CHECK(dragged.colour == std::vector{255, 137, 0});
    CHECK(dragged.steps == 1);

    // The patch is a shade darker than that, as the open picker's shadow falls on it.
    shows(dragged.picture, 1026, 376, {1, 137 / 255.0, 0});

    // What's drawn at a place is the colour a press there gives. The first three lie along the
    // diagonal, where a fill of two triangles would show its seam. The marker is in the corner.
    struct Place {
        int x, y;
    };
    const Place places[] = {{1076, 442}, {1128, 476}, {1180, 510}, {1076, 510}, {1180, 442}, {1050, 420}, {1210, 530}};
    for (Place at : places) {
        Tint tint = ui::picker::aimed(square, {float(at.x) + 0.5f, float(at.y) + 0.5f}, flameHue);
        shows(dragged.picture, at.x, at.y, ui::colour::mixed(tint));
    }

    // Either side of where two of the strip's runs meet, in the middle of one, and in its round end.
    for (int x : {1093, 1094, 1128, 1145, 1162, 1163, 1228}) {
        double hue = ui::picker::hue(strip, float(x) + 0.5f);
        shows(dragged.picture, x, 562, ui::colour::mixed({hue, 1, 1}));
    }
}


TEST_CASE("everything picked before the picker shuts is one thing to undo" * doctest::skip(!gpu())) {
    const std::string picked = pick + inside + click + halfway + click;
    auto once = seen(picked);
    CHECK(once.colour == std::vector{48, 191, 191});
    CHECK(once.steps == 1);

    // A quarter of the way across, where the lumens slider is behind the picker.
    auto twice = seen(picked + "key Escape\n" + pick + "point 1076 416\n" + click);
    CHECK(twice.colour == std::vector{180, 240, 240});
    CHECK(twice.steps == 2);
}


TEST_CASE("a drag to black and back keeps its hue" * doctest::skip(!gpu())) {
    auto black = seen(pick + inside + "press\npoint 1180 700\nrelease\n");
    CHECK(black.colour == std::vector{0, 0, 0});

    // The field for the lumens is behind the picker here.
    auto back = seen(pick + inside + "press\npoint 1180 700\nrelease\npoint 1180 416\n" + click);
    CHECK(back.colour == std::vector{240, 156, 60});
}


TEST_CASE("Escape in a drag puts the colour back, and the next one shuts the picker" * doctest::skip(!gpu())) {
    const std::string dropped = pick + inside + "press\npoint 1060 500\nkey Escape\npoint 1080 520\nrelease\n";

    // The strip still answers, so the first one left the picker open. With the lamp's own strength
    // and brightness, halfway along is this.
    auto still = seen(dropped + halfway + click);
    CHECK(still.colour == std::vector{102, 255, 255});

    // The switch is behind the picker, and only answers once that's shut.
    auto shut = seen(dropped + "key Escape\npoint 1030 472\n" + click);
    CHECK(shut.colour == std::vector{255, 184, 102});
    CHECK_FALSE(shut.shadows);
}


TEST_CASE("a colour's tint makes the same colour again") {
    Tint tint = ui::colour::tint(flame);
    CHECK(tint.hue == doctest::Approx(flameHue));
    CHECK(tint.strength == doctest::Approx(0.6));
    CHECK(tint.bright == 1);

    for (const ui::Colour& each :
         {flame, ui::Colour{0.2, 0.4, 0.8}, ui::Colour{0.8, 0.1, 0.3}, ui::Colour{0.1, 0.9, 0.5}, ui::Colour{0.62, 0.74, 1},
          ui::Colour{1, 1, 0}, ui::Colour{0.5, 0.5, 0.5}, ui::Colour{0, 0, 0}, ui::Colour{1, 1, 1}}) {
        INFO(ui::colour::hex(each));
        CHECK(apart(ui::colour::mixed(ui::colour::tint(each)), each) < 1e-12);
    }
}


TEST_CASE("each corner of the circle of hues is its own colour") {
    CHECK(ui::colour::mixed({0, 1, 1}) == ui::Colour{1, 0, 0});
    CHECK(ui::colour::mixed({60, 1, 1}) == ui::Colour{1, 1, 0});
    CHECK(ui::colour::mixed({120, 1, 1}) == ui::Colour{0, 1, 0});
    CHECK(ui::colour::mixed({180, 1, 1}) == ui::Colour{0, 1, 1});
    CHECK(ui::colour::mixed({240, 1, 1}) == ui::Colour{0, 0, 1});
    CHECK(ui::colour::mixed({300, 1, 1}) == ui::Colour{1, 0, 1});
    CHECK(ui::colour::mixed({360, 1, 1}) == ui::Colour{1, 0, 0});
}


TEST_CASE("a grey keeps the last hue, and black the last strength too") {
    const Tint last{200, 0.7, 0.9};

    Tint grey = ui::colour::tint({0.5, 0.5, 0.5}, last);
    CHECK(grey.hue == 200);
    CHECK(grey.strength == 0);
    CHECK(grey.bright == 0.5);

    Tint black = ui::colour::tint({0, 0, 0}, last);
    CHECK(black.hue == 200);
    CHECK(black.strength == 0.7);
    CHECK(black.bright == 0);

    // The strip's far end is red as well, and its marker stays there.
    CHECK(ui::colour::tint({1, 0, 0}, {360, 1, 1}).hue == 360);

    // A colour from somebody else has a hue of its own.
    CHECK(ui::colour::tint({0, 0, 1}, last).hue == 240);
}


TEST_CASE("a colour is written as six capital figures") {
    CHECK(ui::colour::hex(flame) == "FFB866");
    CHECK(ui::colour::hex({0, 0, 0}) == "000000");
    CHECK(ui::colour::hex({0, 10 / 255.0, 1}) == "000AFF");
}


TEST_CASE("only six figures are read as a colour") {
    for (const char* words : {"FFB866", "ffb866", "#FFB866", "  #fFb866 "}) {
        INFO(words);
        CHECK(ui::colour::read(words) == flame);
    }

    for (const char* words : {"", " ", "#", "FB6", "FFB86", "FFB8666", "FFB86G", "##FFB866", "-1B866", "FF -66", "0xFFB8", "zebra"}) {
        INFO(words);
        CHECK_FALSE(ui::colour::read(words).has_value());
    }
}


TEST_CASE("a pointer outside the square or the strip counts at the nearest edge") {
    Tint middle = ui::picker::aimed(square, {1128, 476}, 90);
    CHECK(middle.hue == 90);
    CHECK(middle.strength == 0.5);
    CHECK(middle.bright == 0.5);

    Tint past = ui::picker::aimed(square, {1279, 1000}, 90);
    CHECK(past.strength == 1);
    CHECK(past.bright == 0);

    CHECK(ui::picker::hue(strip, 1128) == 180);
    CHECK(ui::picker::hue(strip, 0) == 0);
    CHECK(ui::picker::hue(strip, 1279) == 360);
}
