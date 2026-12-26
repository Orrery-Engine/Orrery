// The list, the popup and the search field on the sheet by script, the keys typed as a popup opens
// with no program, and the arithmetic behind them all.
#include "bench.h"
#include "editor.h"

#include "core/json.h"
#include "ui/controls/control.h"
#include "ui/lists.h"
#include "ui/match.h"
#include "ui/motion.h"
#include "ui/popup.h"
#include "ui/queue.h"
#include "ui/search.h"
#include "ui/typing.h"

#include <algorithm>
#include <string>
#include <vector>

using namespace orrery;
using namespace orrery::ui;

namespace {

// The sheet's size. A machine with no graphics card takes about half a second over a frame of 1920 by
// 1080, and the panels are as wide in a narrower one.
constexpr const char* size = "1280x1080";

// Where things are in it, as a script's steps.
const std::string add = "point 1092 524\n";
const std::string shadows = "point 1030 472\n";
const std::string lumens = "point 1210 412\n";
const std::string x = "point 1050 187\n";
const std::string seeker = "point 140 752\n";
const std::string crates = "point 140 900\n";
const std::string aside = "point 640 900\n";

const std::string click = "press\nrelease\n";

// The list of objects is 290 pixels tall there, which is ten rows of 28 and a bit.
constexpr int tenRows = 10;


// What the sheet holds once a script has been played. Nothing moves unless it's asked to, so that no
// frames go on that.
Json sheet(const std::string& script, const std::string& movement = "off") {
    Temporary folder{L"orrery lists"};
    auto ended = edit({"--sheet", "--size", size, "--state", "--movement", movement, "--script", scripted(folder, script)});
    INFO(ended.printed);
    REQUIRE(ended.code == 0);

    auto state = parse(ended.printed.substr(ended.printed.find('{')));
    REQUIRE(state.ok());
    return state.value()["panels"]["sheet"];
}


// What's said of the list of this name, or null when it wasn't drawn.
Json list(const Json& sheet, const std::string& name) {
    for (const Json& each : sheet["lists"].asList()) {
        if (each["name"].asText() == name) {
            return each;
        }
    }

    return nullptr;
}


int number(const Json& json) { return int(json.asNumber()); }


// The components the lamp was given, with a space after each.
std::string added(const Json& sheet) {
    std::string names;
    for (const Json& each : sheet["lamp"]["added"].asList()) {
        names += each.asText() + " ";
    }

    return names;
}


// Ten thousand objects of 28 pixels.
constexpr lists::Rows objects{.count = 10000, .tall = 28};

// The command box's nine rows with the names of its three groups between them.
constexpr lists::Heading headings[] = {{0, 24}, {2, 32}, {3, 32}};
const lists::Rows grouped{.count = 9, .tall = 40, .headings = headings};


// A button that opens a popup with a search field in it, in a Dear ImGui with no card. A script
// draws frames between one step and the next, and this can have it all heard at once.
struct Opener {
    std::string words;
    bool expecting = false; // whether the button says that what's typed is for the popup

    Opener() {
        bench();
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = {400, 400};
        io.ClearInputKeys();
        io.ClearInputMouse();
        settle();
    }

    ~Opener() {
        popup::shut();
        settle();
        ImGui::SetCurrentContext(nullptr);
    }

    void frame() {
        ImGui::GetIO().DeltaTime = 1 / 60.0f;
        queue::begin();
        motion::begin(1 / 60.0, true);
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize({400, 400});
        ImGui::Begin("frame", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);

        Pen pen{ImGui::GetWindowDrawList(), 1, look::dark};
        ui::Box button{10, 10, 100, 28};
        if (control::press(pen, "opener", button)) {
            popup::open("opened", button);
        }
        if (expecting && ImGui::IsItemActive()) {
            typing::expect();
        }

        if (auto pane = popup::begin(pen, "opened", 200, 28, 8, {0, 0, 400, 400})) {
            words = search::field(pane->pen, "search", pane->box, "Find", words);
            popup::keep("search");
            popup::end();
        }

        ImGui::End();
        ImGui::EndFrame();
    }

    void settle() {
        for (int count = 0; count < 30; count++) {
            frame();
        }
    }

    void button(bool down) {
        ImGui::GetIO().AddMousePosEvent(50, 24);
        ImGui::GetIO().AddMouseButtonEvent(0, down);
    }

    // Each letter with its key, as a keyboard sends them.
    void type(const std::string& letters) {
        ImGuiIO& io = ImGui::GetIO();
        for (char letter : letters) {
            auto key = ImGuiKey(ImGuiKey_A + (letter - 'a'));
            io.AddKeyEvent(key, true);
            io.AddInputCharacter(unsigned(letter));
            io.AddKeyEvent(key, false);
        }
    }
};

} // namespace


TEST_CASE("a list of ten thousand rows draws only the rows on screen" * doctest::skip(!gpu())) {
    int still = number(list(sheet("wait 100\n"), "objects list")["drawn"]);
    CHECK(still >= tenRows);
    CHECK(still <= tenRows + 2);

    // 300 pixels down, where a row is cut off at each end.
    auto state = sheet(crates + "wheel -3\n");
    int scrolled = number(list(state, "objects list")["drawn"]);
    CHECK(scrolled >= tenRows);
    CHECK(scrolled <= tenRows + 2);

    CHECK(number(list(state, "objects list")["rows"]) == 10000);
    CHECK(number(list(state, "objects list")["scroll"]) == 300);
}


TEST_CASE("the arrow keys move the highlight and Enter chooses" * doctest::skip(!gpu())) {
    // Down to the second, and it's the lamp's.
    auto chosen = sheet(add + click + "key Down\nkey Enter\n");
    CHECK(added(chosen) == "script ");
    CHECK(number(chosen["lamp"]["steps"]) == 1);
    CHECK(chosen["popup"].isNull());

    // Up from the first goes round to the last of nine.
    auto round = sheet("key Ctrl+K\nkey Up\n");
    CHECK(number(list(round, "command")["lit"]) == 8);
}


TEST_CASE("a press let go on a row chooses it, over a control or not" * doctest::skip(!gpu())) {
    // The second of the components, which lies over nothing.
    CHECK(added(sheet(add + click + "point 1092 660\n" + click)) == "script ");

    // In a low window it opens upwards and its first row lies over the field for the scale.
    Temporary folder{L"orrery lists"};
    auto steps = scripted(folder, add + click + "point 1050 260\n" + click);
    auto ended = edit({"--sheet", "--state", "--size", "1280x700", "--script", steps});
    REQUIRE(ended.code == 0);
    auto state = parse(ended.printed.substr(ended.printed.find('{')));
    REQUIRE(state.ok());
    CHECK(added(state.value()["panels"]["sheet"]) == "mesh ");
}


TEST_CASE("the lit row stays put when the rows move under a still pointer" * doctest::skip(!gpu())) {
    // The pointer comes to the fifth row from somewhere else on the sheet, as its first place there
    // is doesn't count as a movement. Then two notches take other rows under it.
    auto state = sheet(aside + crates + "wheel -2\n");
    CHECK(number(list(state, "objects list")["lit"]) == 4);
    CHECK(number(list(state, "objects list")["scroll"]) == 200);
}


TEST_CASE("typing in a search field keeps the rows that match" * doctest::skip(!gpu())) {
    // The one that's called it comes ahead of the one that has a value by that name.
    auto named = sheet(add + click + "rush s o u n d Down Enter\n");
    CHECK(added(named) == "script ");

    // Nothing's chosen when nothing's left, and the popup and its caret stay.
    auto none = sheet(add + click + "type zz\nkey Enter\n");
    CHECK(number(list(none, "components")["rows"]) == 0);
    CHECK(none["popup"].asText() == "components");
    CHECK(none["typing"]["text"].asText() == "zz");
    CHECK(added(none) == "");

    // One object in ten is a light.
    auto lights = sheet(seeker + click + "type light\nkey Down\n");
    CHECK(number(list(lights, "objects list")["rows"]) == 1000);
    CHECK(number(list(lights, "objects list")["lit"]) == 1);
}


TEST_CASE("keys typed while Add component is held down reach its search field" * doctest::skip(!gpu())) {
    auto state = sheet(add + "press\nrush s o\nrelease\nrush u n d\n");

    CHECK(state["popup"].asText() == "components");
    CHECK(state["typing"]["field"].asText() == "component");
    CHECK(state["typing"]["text"].asText() == "sound");
}


TEST_CASE("Escape closes a popup and gives the keys back to what opened it" * doctest::skip(!gpu())) {
    auto field = sheet(x + click + "type 3\nkey Ctrl+K\ntype la\nkey Escape\ntype 4\n");
    CHECK(field["popup"].isNull());
    CHECK(field["typing"]["field"].asText() == "place x");
    CHECK(field["typing"]["text"].asText() == "34");

    // After a button Tab goes on from it, and that's round to the first field there is.
    auto button = sheet(add + click + "key Escape\nkey Tab\n");
    CHECK(button["popup"].isNull());
    CHECK(button["typing"]["field"].asText() == "objects");
}


TEST_CASE("a press outside a popup closes it and does nothing else" * doctest::skip(!gpu())) {
    auto once = sheet(add + click + shadows + click);
    CHECK(once["popup"].isNull());
    CHECK(once["lamp"]["shadows"].asBool());
    CHECK(number(once["lamp"]["steps"]) == 0);

    // The next press lands, while the popup is still on its way out. And on the button that opened it, the press only closes.
    CHECK(number(sheet(add + click + shadows + click + click, "on")["lamp"]["steps"]) == 1);
    CHECK(sheet(add + click + click)["popup"].isNull());
}


TEST_CASE("a press that closes a popup gives the caret back, and no key is lost" * doctest::skip(!gpu())) {
    auto state = sheet(lumens + click + "type 72\nkey Ctrl+K\n" + aside + "press\nrush 5\nrelease\nrush 1\n");

    CHECK(state["popup"].isNull());
    CHECK(state["typing"]["field"].asText() == "lumens");
    CHECK(state["typing"]["text"].asText() == "7251");
}


TEST_CASE("a popup opened and closed twice quickly ends up closed" * doctest::skip(!gpu())) {
    auto keyed = sheet("rush Ctrl+K Escape Ctrl+K Escape\n");
    CHECK(keyed["popup"].isNull());
    CHECK(keyed["typing"].isNull());

    // And one that fades, with no time between until the end.
    auto pressed = sheet(add + click + click + click + click + "wait 300\n", "on");
    CHECK(pressed["popup"].isNull());
    CHECK(list(pressed, "components").isNull());
}


TEST_CASE("Tab comes to a list, the arrow keys walk it and the next Tab leaves it" * doctest::skip(!gpu())) {
    // The first there is, when nothing has been used yet.
    CHECK(sheet("key Tab\n")["typing"]["field"].asText() == "objects");

    auto walked = sheet(seeker + click + "key Tab\nkey Down\nkey Down\n");
    CHECK(walked["typing"].isNull());
    CHECK(number(list(walked, "objects list")["lit"]) == 2);

    auto end = sheet(seeker + click + "key Tab\nkey End\n");
    CHECK(number(list(end, "objects list")["lit"]) == 9999);
    CHECK(number(list(end, "objects list")["scroll"]) == 280000 - 290);

    CHECK(sheet(seeker + click + "key Tab\nkey Tab\n")["typing"]["field"].asText() == "name");
}


TEST_CASE("a list that has stopped draws no frames" * doctest::skip(!gpu())) {
    // With no caret in it, which would blink.
    const std::string moved = seeker + click + "key Tab\nkey Down\nwait 1000\n";

    CHECK(frames(moved + "wait 5000\n") == frames(moved));
}


TEST_CASE("keys typed straight after a popup opens all reach its search field") {
    Opener opener;

    SUBCASE("in one burst with the press before them") {
        opener.button(true);
        opener.button(false);
        opener.type("camera");
    }
    SUBCASE("some of them before the button is let go") {
        opener.expecting = true;
        opener.button(true);
        opener.type("cam");
        opener.settle();
        opener.button(false);
        opener.type("era");
    }

    opener.settle();
    CHECK(opener.words == "camera");
}


TEST_CASE("a row lies where the rows and the headings over it leave it") {
    CHECK(lists::top(objects, 0) == 0);
    CHECK(lists::whole(objects) == 280000);

    CHECK(lists::top(grouped, 0) == 24);
    CHECK(lists::top(grouped, 1) == 64);
    CHECK(lists::top(grouped, 2) == 136);
    CHECK(lists::top(grouped, 3) == 208);
    CHECK(lists::whole(grouped) == 448);

    // On the first row, on the heading over the third, and past the end.
    CHECK(lists::at(grouped, 24) == 0);
    CHECK(lists::at(grouped, 110) == 2);
    CHECK(lists::at(grouped, 448) == 9);
}


TEST_CASE("the rows that show are the ones that touch the box") {
    auto first = lists::shown(objects, 0, 290);
    CHECK(first.first == 0);
    CHECK(first.last == 11);

    // 300 / 28 is 10.7 and 590 / 28 is 21.1.
    auto cut = lists::shown(objects, 300, 290);
    CHECK(cut.first == 10);
    CHECK(cut.last == 22);

    // A row and its heading are drawn together.
    CHECK(lists::shown(grouped, 0, 104).last == 2);
    CHECK(lists::shown(grouped, 0, 105).last == 3);
    CHECK(lists::shown({}, 0, 290).last == 0);
}


TEST_CASE("the last of ten thousand rows is placed to the pixel at 150%") {
    double down = lists::sight(objects, 9999, 0, 290);
    CHECK(down == 279710);

    // 290 - 28 is 262, and 262 * 1.5 is 393.
    CHECK(float(lists::top(objects, 9999) - down) * 1.5f == 393.0f);
}


TEST_CASE("a lit row is kept in sight with 28 pixels of the next one") {
    // The tenth ends at 280, so the list goes down to 280 + 28 - 290.
    CHECK(lists::sight(objects, 9, 0, 290) == 18);
    CHECK(lists::sight(objects, 5, 0, 290) == 0);
    // Upwards it's the one before that shows.
    CHECK(lists::sight(objects, 10, 1000, 290) == 252);
    CHECK(lists::sight(grouped, 0, 100, 200) == 0);
}


TEST_CASE("the arrow keys go round at the ends and a page stops there") {
    CHECK(lists::stepped(8, 1, 9) == 0);
    CHECK(lists::stepped(0, -1, 9) == 8);
    CHECK(lists::stepped(0, 1, 0) == 0);
    CHECK(lists::paged(3, 8, 9) == 8);
    CHECK(lists::paged(3, -8, 9) == 0);
    CHECK(lists::paged(0, 8, 0) == 0);
}


TEST_CASE("a popup goes under what opened it, or over it where there's no room") {
    ui::Box button{1568, 510, 328, 28};

    // 510 + 28 + 6.
    auto under = popup::place(button, 328, 302, {0, 0, 1920, 1080});
    CHECK_FALSE(under.over);
    CHECK(under.box.x == 1568.0f);
    CHECK(under.box.y == 544.0f);

    // 510 - 6 - 302.
    auto over = popup::place(button, 328, 302, {0, 0, 1920, 700});
    CHECK(over.over);
    CHECK(over.box.y == 202.0f);

    // Never nearer than 8 to a side.
    CHECK(popup::place({1800, 510, 28, 28}, 328, 302, {0, 0, 1920, 1080}).box.x == 1584.0f);
    CHECK(popup::place({2, 510, 28, 28}, 328, 302, {0, 0, 1920, 1080}).box.x == 8.0f);

    // The most there's room for is over the button here: 510 - 6 - 8.
    CHECK(popup::tallest(button, {0, 0, 1920, 700}) == 496.0f);
}


TEST_CASE("a search finds whole words first and then the starts of words") {
    auto rank = [](const std::string& name, const std::string& typed) {
        auto fit = match::fit(name, typed);
        return fit ? int(fit->rank) : -1;
    };

    CHECK(rank("Play", "play") == int(match::Rank::exact));
    CHECK(rank("Move tool", "mo") == int(match::Rank::start));
    CHECK(rank("Move tool", "to") == int(match::Rank::word));
    CHECK(rank("Move tool", "ove") == int(match::Rank::inside));
    CHECK(rank("Focus on Lamp", "fol") == int(match::Rank::split));
    CHECK(rank("side-by.side", "by side") == int(match::Rank::word));
    CHECK(rank("Play", "z") == -1);

    CHECK(match::fit("Move tool", "to")->places == std::vector{5, 6});
    CHECK(match::fit("Focus on Lamp", "fol")->places == std::vector{0, 1, 9});

    CHECK(match::trimmed("  Lamp ") == "lamp");
    CHECK(match::holding({"crate 1", "light 10", "crate 11"}, "crate") == std::vector{0, 2});
}
