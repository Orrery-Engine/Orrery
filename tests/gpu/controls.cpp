// The sample's number fields, slider, segments and switch, used by script, and the arithmetic behind
// them.
#include "editor.h"

#include "core/json.h"
#include "ui/controls/number.h"
#include "ui/controls/segments.h"
#include "ui/controls/slider.h"
#include "ui/controls/toggle.h"
#include "ui/due.h"
#include "ui/motion.h"

#include <string>

using namespace orrery;
using namespace orrery::ui;

namespace {

// Where the controls are in a sheet of 1920 by 1080, as a script's steps.
const std::string position = "point 1690 187\n";
const std::string spot = "point 1774 340\n";
const std::string shadows = "point 1670 472\n";
const std::string lumens = "point 1850 412\n";
const std::string track = "point 1734 412\n";
const std::string aside = "point 900 900\n";
const std::string showMovement = "point 963 984\n";

const std::string click = "press\nrelease\n";

const Measure metres;
const Measure lamplight{.step = 5, .least = 0, .most = 1600, .unit = "lm"};


struct Part {
    int left, top, right, bottom;
};

// The row of kinds, the lumens with the note under them, and the bar about movement.
constexpr Part kinds{1652, 326, 1896, 354};
constexpr Part lit{1640, 396, 1900, 450};
constexpr Part bar{700, 960, 1120, 1010};


// What the sheet holds of its lamp once a script has been played.
Json lamp(const std::string& script) {
    Temporary folder{L"orrery lamp"};
    auto ended = edit({"--sheet", "--state", "--movement", "on", "--script", scripted(folder, script)});
    INFO(ended.printed);
    REQUIRE(ended.code == 0);

    auto state = parse(ended.printed.substr(ended.printed.find('{')));
    REQUIRE(state.ok());
    return state.value()["panels"]["sheet"]["lamp"];
}


// How many pixels of a part aren't the same in both.
int changed(const Picture& one, const Picture& other, const Part& part) {
    int count = 0;

    for (int y = part.top; y < part.bottom; y++) {
        for (int x = part.left; x < part.right; x++) {
            if (colour(one, x, y) != colour(other, x, y)) {
                count++;
            }
        }
    }

    return count;
}

} // namespace


TEST_CASE("dragging a number 40 pixels adds 0.4" * doctest::skip(!gpu())) {
    auto dragged = lamp(position + "press\npoint 1730 187\nrelease\n");

    CHECK(dragged["position"].asList()[0].asNumber() == doctest::Approx(-0.02));
    CHECK(dragged["position"].asList()[1].asNumber() == 0.98);
}


TEST_CASE("a press that moves 2 pixels changes nothing" * doctest::skip(!gpu())) {
    auto pressed = lamp(position + "press\npoint 1692 187\nrelease\n");

    CHECK(pressed["position"].asList()[0].asNumber() == -0.42);
    CHECK(pressed["steps"].asNumber() == 0);
}


TEST_CASE("a drag past the end of its range stops at the end" * doctest::skip(!gpu())) {
    CHECK(lamp(lumens + "press\npoint 1200 412\nrelease\n")["lumens"].asNumber() == 0);
    CHECK(lamp(lumens + "press\npoint 1200 412\npoint 1900 412\nrelease\n")["lumens"].asNumber() == 700);
    CHECK(lamp(track + "press\npoint 1919 700\nrelease\n")["lumens"].asNumber() == 1600);
}


TEST_CASE("only the first change of a drag is something new to undo" * doctest::skip(!gpu())) {
    auto once = lamp(position + "press\npoint 1700 187\npoint 1710 187\npoint 1720 187\nrelease\n");
    CHECK(once["steps"].asNumber() == 1);

    auto twice = lamp(position + "press\npoint 1720 187\nrelease\npress\npoint 1740 187\npoint 1750 187\nrelease\n");
    CHECK(twice["steps"].asNumber() == 2);
}


TEST_CASE("the slider and its field show one value between them" * doctest::skip(!gpu())) {
    // 86 pixels at 5 lumens each are what the slider has between 450 and 880.
    std::string slid = track + click;
    std::string dragged = lumens + "press\npoint 1936 412\nrelease\n";
    CHECK(lamp(slid)["lumens"].asNumber() == 880);
    CHECK(lamp(dragged)["lumens"].asNumber() == 880);

    // Whichever was used, both have to be drawn at the new value once everything's still.
    Temporary folder{L"orrery controls"};
    std::string rest = aside + "wait 1000\n";
    auto one = played(folder, slid + rest);
    auto other = played(folder, dragged + rest);
    CHECK(changed(one, other, lit) == 0);
    CHECK(changed(one, played(folder, rest), lit) > 100);
}


TEST_CASE("pressing the switch turns it off, and pressing again turns it on" * doctest::skip(!gpu())) {
    CHECK_FALSE(lamp(shadows + click)["shadows"].asBool());
    CHECK(lamp(shadows + click + click)["shadows"].asBool());
}


TEST_CASE("with movement off a thumb is at its new place the next frame" * doctest::skip(!gpu())) {
    Temporary folder{L"orrery controls"};
    const std::string size = "1920x1080";

    auto next = played(folder, spot + click, size, "off");
    auto later = played(folder, spot + click + "wait 1000\n", size, "off");
    CHECK(changed(next, later, kinds) == 0);

    // With movement on it's still on its way, so the pictures can tell.
    auto moving = played(folder, spot + click, size, "on");
    CHECK(changed(moving, later, kinds) > 100);
}


TEST_CASE("frames stop once the last movement has ended" * doctest::skip(!gpu())) {
    // The thumb slides for 200 ms, which is 12 frames at 60 a second.
    CHECK(frames(spot + click + "wait 5000\n") == frames(spot + click) + 12);

    // And however else a movement ends: turned back or let go.
    const std::string half = "wait 100\n";
    for (const std::string& script : {
             spot + click + half + "point 1690 340\n" + click,
             track + "press\n" + half + "release\n",
             track + "press\n" + aside + "release\n",
             shadows + click + half + click,
             spot + half + aside,
         }) {
        INFO(script);
        CHECK(frames(script + "wait 1000\n") == frames(script + "wait 5000\n"));
    }

    // Covered by the command box, all that's left is the caret in it, at two frames a second.
    const std::string covered = spot + click + half + "key Ctrl+K\n";
    CHECK(frames(covered + "wait 5000\n") == frames(covered + "wait 1000\n") + 8);
}


TEST_CASE("a control that's held still draws no frames" * doctest::skip(!gpu())) {
    std::string held = position + "press\npoint 1720 187\n";

    CHECK(frames(held + "wait 1000\n") == frames(held + "wait 5000\n"));
}


TEST_CASE("Space still drifts the picture with movement off" * doctest::skip(!gpu())) {
    CHECK(frames("key Space\nwait 1000\n", "off") == frames("key Space\n", "off") + 60);
}


TEST_CASE("Show movement puts the bar away and lets a thumb slide" * doctest::skip(!gpu())) {
    Temporary folder{L"orrery controls"};
    const std::string size = "1920x1080";
    auto bare = played(folder, aside, size, "on");

    CHECK(changed(played(folder, aside, size, "off"), bare, bar) > 1000);

    std::string chosen = showMovement + click + aside;
    CHECK(changed(played(folder, chosen, size, "off"), bare, bar) == 0);
    CHECK(frames(chosen + spot + click + "wait 1000\n", "off") == frames(chosen + spot + click, "off") + 12);
}


TEST_CASE("a press on a control behind the open command box does nothing" * doctest::skip(!gpu())) {
    const std::string open = "key Ctrl+K\n";
    const std::string drag = position + "press\npoint 1730 187\nrelease\n";

    // Each press shuts the box, so it's opened again for the next.
    CHECK(lamp(open + spot + click + open + shadows + click + open + drag)["steps"].asNumber() == 0);
    // The same presses land once it's shut.
    CHECK(lamp(open + "key Escape\n" + spot + click + shadows + click + drag)["steps"].asNumber() == 3);
}


TEST_CASE("only the first change given back in a drag says first") {
    Grip grip{.from = 1, .last = 1};
    CHECK_FALSE(grip.give(1).has_value());

    auto first = grip.give(1.01);
    REQUIRE(first.has_value());
    CHECK(first->value == 1.01);
    CHECK(first->first);

    // Back at where it began is a change too, or the last one would stand.
    auto back = grip.give(1);
    REQUIRE(back.has_value());
    CHECK(back->value == 1);
    CHECK_FALSE(back->first);
}


TEST_CASE("a drag lands on two decimals inside the range") {
    CHECK(number::dragged(-0.42, 40, metres) == doctest::Approx(-0.02));
    CHECK(number::dragged(0.125, 3, metres) == 0.16);
    CHECK(number::dragged(450, 10, lamplight) == 500);
    CHECK(number::dragged(450, -300, lamplight) == 0);
    CHECK(number::dragged(450, 300, lamplight) == 1600);
}


TEST_CASE("a number is written with two decimals at the most") {
    CHECK(number::written(1) == "1");
    CHECK(number::written(450) == "450");
    CHECK(number::written(0.5) == "0.5");
    CHECK(number::written(1.234) == "1.23");
    CHECK(number::written(-0.42) == "\u22120.42");
    CHECK(number::written(-0.001) == "0");
}


TEST_CASE("a slider gives the nearest step to the pointer, and its ends past them") {
    CHECK(slider::value(0.55f, lamplight) == 880);
    CHECK(slider::value(0.5505f, lamplight) == 880);
    CHECK(slider::value(-0.2f, lamplight) == 0);
    CHECK(slider::value(1.2f, lamplight) == 1600);
    CHECK(slider::share(450, lamplight) == doctest::Approx(0.28125));

    // 16 across, with its middle on a quarter of 100.
    ui::Box knob = slider::knob({10, 20, 100, 28}, 0.25f, 16);
    CHECK(knob.x == 27);
    CHECK(knob.y == 26);
}


TEST_CASE("a thumb sits inside its row, and halfway between two choices on its way") {
    // Three choices of 80, with 2 round each.
    ui::Box row{100, 50, 248, 28};

    ui::Box first = segments::place(row, 3, 0);
    CHECK(first.x == 102);
    CHECK(first.y == 52);
    CHECK(first.w == 80);
    CHECK(first.h == 24);

    CHECK(segments::place(row, 3, 0.5f).x == 143);
    CHECK(segments::place(row, 3, 2).right() == 346);
}


TEST_CASE("a switch's knob is 2 pixels from the end it's at") {
    ui::Box box{10, 10, toggle::width, toggle::height};

    CHECK(toggle::knob(box, 0).x == 12);
    CHECK(toggle::knob(box, 1).right() == 44);
    CHECK(toggle::knob(box, 1).h == 16);
}


// The numbers are the curves solved apart from this code, to a millionth.
TEST_CASE("the curves are CSS's own") {
    CHECK(motion::along(motion::plain, 0.25f) == doctest::Approx(0.408511).epsilon(0.001));
    CHECK(motion::along(motion::plain, 0.5f) == doctest::Approx(0.802403).epsilon(0.001));
    CHECK(motion::along(motion::quick, 0.25f) == doctest::Approx(0.767284).epsilon(0.001));
    CHECK(motion::along(motion::quick, 0.5f) == doctest::Approx(0.946079).epsilon(0.001));
}


TEST_CASE("a movement turned back halfway takes less time to return") {
    constexpr ImGuiID id = 1;
    const motion::Curve even{0, 0, 1, 1};
    auto ask = [&](double seconds, float goal) {
        motion::begin(seconds, false);
        return motion::ease(id, goal, 200, even);
    };

    ask(0, 0);
    ask(0, 1);
    CHECK(ask(0.05, 1) == doctest::Approx(0.25).epsilon(0.001));

    // A quarter of the way there, so a quarter of the 200 ms back.
    ask(0, 0);
    CHECK(ask(0.04, 0) == doctest::Approx(0.05).epsilon(0.01));
    CHECK(motion::moving());
    CHECK(ask(0.011, 0) == 0);
    CHECK_FALSE(motion::moving());
}


TEST_CASE("a control that wasn't drawn last frame comes back where it's going") {
    constexpr ImGuiID id = 2;
    motion::begin(0, false);
    motion::ease(id, 0, 200);
    motion::begin(0, false);
    motion::begin(0, false);

    CHECK(motion::ease(id, 1, 200) == 1);
    CHECK_FALSE(motion::moving());
}


TEST_CASE("movement turned off part of the way ends there and then") {
    constexpr ImGuiID id = 3;
    motion::begin(0, false);
    motion::ease(id, 0, 200);
    motion::begin(0, false);
    motion::ease(id, 1, 200);

    motion::begin(0.05, true);
    CHECK(motion::ease(id, 1, 200) == 1);
    CHECK_FALSE(motion::moving());

    // And it doesn't start again when it's turned back on.
    motion::begin(0.01, false);
    CHECK(motion::ease(id, 1, 200) == 1);
    CHECK_FALSE(motion::moving());
}


// Needs a context, as it asks Dear ImGui whether any input is waiting.
TEST_CASE("a frame is due when the last one asked for it") {
    ImGui::CreateContext();
    ui::Due due;
    CHECK(due.rest(0) == 0);

    // The frames that whatever was heard has coming to it.
    for (int frame = 0; frame < ui::Due::settling; frame++) {
        due.drew(std::nullopt);
    }
    CHECK_FALSE(due.rest(10).has_value());

    due.drew(0);
    CHECK(due.rest(0) == 0);

    due.drew(0.5);
    CHECK(due.rest(0.2) == doctest::Approx(0.3));
    CHECK(due.rest(0.7) == 0);
    ImGui::DestroyContext();
}
