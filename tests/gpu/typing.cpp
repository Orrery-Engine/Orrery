// Typing in the sample's fields by script, typing in a few of the same controls with no program, and
// the arithmetic behind it. The cases that rush keys and the one about the command box guard what
// editor/ui/queue.cpp and typing.cpp lean on inside Dear ImGui, which an update of it can change
// with no word from the build.
#include "editor.h"

#include "core/json.h"
#include "ui/controls/number.h"
#include "ui/controls/slider.h"
#include "ui/controls/words.h"
#include "ui/queue.h"
#include "ui/text.h"
#include "ui/typing.h"
#include "ui/word.h"

#include <imgui_internal.h>

#include <algorithm>
#include <optional>
#include <string>

using namespace orrery;
using namespace orrery::ui;

namespace {

// Where the fields are in a sheet of 1920 by 1080, as a script's steps.
const std::string x = "point 1690 187\n";
const std::string lumens = "point 1850 412\n";
const std::string track = "point 1734 412\n";
const std::string name = "point 1700 80\n";
const std::string aside = "point 900 900\n";

const std::string click = "press\nrelease\n";

const Measure metres;
const Measure hundred{.step = 1, .least = 0, .most = 100};
const Measure lamplight{.step = 5, .least = 0, .most = 1600, .unit = "lm"};
const Measure degrees{.step = 1, .mark = "\u00b0"};


// What the sheet holds once a script has been played.
Json sheet(const std::string& script) {
    Temporary folder{L"orrery typing"};
    auto ended = edit({"--sheet", "--state", "--movement", "on", "--script", scripted(folder, script)});
    INFO(ended.printed);
    REQUIRE(ended.code == 0);

    auto state = parse(ended.printed.substr(ended.printed.find('{')));
    REQUIRE(state.ok());
    return state.value()["panels"]["sheet"];
}


// One of the lamp's three positions.
double place(const Json& sheet, size_t axis) { return sheet["lamp"]["position"].asList()[axis].asNumber(); }


// A line that's being typed in, as its field and its text with the selection in brackets, or a bar
// for the caret. A real minus sign becomes a hyphen, and the rest has to be plain letters.
std::string marked(const typing::Place& place) {
    const std::string minus = "\u2212";
    std::string text = place.words;
    if (size_t at = text.find(minus); at != std::string::npos) {
        text.replace(at, minus.size(), "-");
    }

    auto [from, to] = std::minmax(place.from, place.to);
    if (from == to) {
        text.insert(size_t(to), "|");
    } else {
        text.insert(size_t(to), "]");
        text.insert(size_t(from), "[");
    }

    return place.name + ": " + text;
}


// The same for the line that has the caret in the sheet, or nothing when none has.
std::string written(const Json& sheet) {
    const Json& typing = sheet["typing"];
    if (typing.isNull()) {
        return "";
    }

    int from = int(typing["from"].asNumber());
    int to = int(typing["to"].asNumber());
    return marked({typing["field"].asText(), typing["text"].asText(), from, to});
}


// A place on the bench.
struct Spot {
    float x, y;
};

// Two number fields with a slider between them, and a name, in a Dear ImGui with no card. It needs
// no program, and it does what a script can't, such as pressing keys together or having a value come
// from somebody else.
struct Bench {
    static constexpr Spot first{50, 24}, slider{60, 64}, second{50, 104}, label{100, 144}, nowhere{350, 180};

    // Where the number in the first field ends, and where the name starts.
    static constexpr float end = 102, start = 15;

    double one = 1, other = 2, slid = 40;
    std::string called = "Old brass lamp";
    std::optional<Change> change; // the last one that the first field or the slider gave
    int changes = 0;              // how many there have been of those

    Bench() {
        // One for every case, and never let go. A program has one, so text keeps its fonts for good
        // and can't open them in a second.
        static ImGuiContext* context = nullptr;
        bool opened = context != nullptr;
        if (!opened) {
            context = ImGui::CreateContext();
        }
        ImGui::SetCurrentContext(context);

        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = {400, 200};
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        if (!opened) {
            REQUIRE(text::load(1, look::dark.strong).ok());
        }

        // Or a test would write over the clipboard of whoever runs it.
        static std::string copied;
        copied.clear();
        ImGuiPlatformIO& system = ImGui::GetPlatformIO();
        system.Platform_SetClipboardTextFn = [](ImGuiContext*, const char* words) { copied = words; };
        system.Platform_GetClipboardTextFn = [](ImGuiContext*) { return copied.c_str(); };

        // Whatever the last case left pressed or being typed in, and a double click's time.
        io.ClearInputKeys();
        io.ClearInputMouse();
        settle();
        typing::end();
        context->NavId = 0;
        settle();
        one = 1;
        other = 2;
        slid = 40;
        called = "Old brass lamp";
        change.reset();
        changes = 0;
    }

    ~Bench() { ImGui::SetCurrentContext(nullptr); }

    void frame() {
        ImGui::GetIO().DeltaTime = 1 / 60.0f;
        queue::begin();
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize({400, 200});
        ImGui::Begin("frame", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);

        Pen pen{ImGui::GetWindowDrawList(), 1, look::dark};
        if (auto given = number::draw(pen, "one", {10, 10, 100, 28}, 0, one, metres)) {
            one = given->value;
            note(*given);
        }
        if (auto given = slider::draw(pen, "slider", {10, 50, 100, 28}, slid, hundred)) {
            slid = given->value;
            note(*given);
        }
        if (auto given = number::draw(pen, "other", {10, 90, 100, 28}, 0, other, metres)) {
            other = given->value;
        }
        if (auto given = words::draw(pen, "name", {10, 130, 200, 28}, title, called)) {
            called = *given;
        }

        ImGui::End();
        ImGui::EndFrame();
    }

    void note(const Change& given) {
        change = given;
        changes++;
    }

    // Enough frames for everything that has been heard. It's half a second, in which a key that
    // isn't let go repeats, and after which a press isn't the second of a double click.
    void settle() {
        for (int count = 0; count < 30; count++) {
            frame();
        }
    }

    void point(Spot spot) { ImGui::GetIO().AddMousePosEvent(spot.x, spot.y); }
    void button(bool down) { ImGui::GetIO().AddMouseButtonEvent(0, down); }
    void key(ImGuiKey key, bool down) { ImGui::GetIO().AddKeyEvent(key, down); }
    void type(const char* words) { ImGui::GetIO().AddInputCharactersUTF8(words); }

    void press(Spot spot) {
        point(spot);
        button(true);
    }

    void click(Spot spot) {
        press(spot);
        button(false);
    }

    void tap(ImGuiKey pressed, ImGuiKey with = ImGuiKey_None) {
        if (with) {
            key(with, true);
        }
        key(pressed, true);
        key(pressed, false);
        if (with) {
            key(with, false);
        }
    }

    // The line being typed in, once everything's answered.
    std::string text() {
        settle();
        auto place = typing::place();
        return place ? marked(*place) : "";
    }
};

} // namespace


TEST_CASE("a press that moves 2 pixels is a click that selects the whole number" * doctest::skip(!gpu())) {
    auto pressed = sheet(lumens + "press\npoint 1852 412\nrelease\n");

    CHECK(written(pressed) == "lumens: [450]");
    CHECK(pressed["lamp"]["steps"].asNumber() == 0);
    // And one that moves 3 is a drag, which puts no caret in.
    CHECK(written(sheet(lumens + "press\npoint 1853 412\nrelease\n")) == "");
}


TEST_CASE("typing a number and pressing Enter keeps it" * doctest::skip(!gpu())) {
    auto typed = sheet(lumens + click + "type 725\nkey Enter\n");

    CHECK(typed["lamp"]["lumens"].asNumber() == 725);
    CHECK(typed["lamp"]["steps"].asNumber() == 1);
    CHECK(written(typed) == "");
}


TEST_CASE("Escape puts the old number back" * doctest::skip(!gpu())) {
    auto dropped = sheet(lumens + click + "type 725\nkey Escape\n");

    CHECK(dropped["lamp"]["lumens"].asNumber() == 450);
    CHECK(dropped["lamp"]["steps"].asNumber() == 0);
    CHECK(written(dropped) == "");
}


TEST_CASE("text that isn't a number puts the old one back" * doctest::skip(!gpu())) {
    std::string script;
    for (const char* text : {"bright", "12abc", "nan", "inf", "-", "1.2.3"}) {
        script += lumens + click + "type " + text + "\nkey Enter\n";
    }

    auto typed = sheet(script + lumens + click + "key Backspace\nkey Enter\n");
    CHECK(typed["lamp"]["lumens"].asNumber() == 450);
    CHECK(typed["lamp"]["steps"].asNumber() == 0);
}


TEST_CASE("keys typed straight after Tab all reach the next field" * doctest::skip(!gpu())) {
    auto typed = sheet(x + click + "rush 3 Tab 45 Tab 6.5 Enter\n");

    CHECK(place(typed, 0) == 3);
    CHECK(place(typed, 1) == 45);
    CHECK(place(typed, 2) == 6.5);

    // And straight after the command box opens and shuts.
    CHECK(written(sheet(x + click + "rush 7 Ctrl+K a b\n")) == "command: ab|");
    CHECK(written(sheet(x + click + "rush 7 Ctrl+K a b Escape 8\n")) == "place x: 78|");
}


TEST_CASE("Enter, Tab and a number go into the next field" * doctest::skip(!gpu())) {
    auto typed = sheet(x + click + "type 3\nkey Enter\nkey Tab\ntype 4\nkey Enter\n");
    CHECK(place(typed, 0) == 3);
    CHECK(place(typed, 1) == 4);

    // The command box has a line of its own, and the place is kept while it's open.
    CHECK(written(sheet(x + click + "key Enter\nkey Ctrl+K\nkey Escape\nkey Tab\n")) == "place y: [0.98]");
}


TEST_CASE("a field keeps its caret when a popup opens and shuts over it" * doctest::skip(!gpu())) {
    const std::string selected = lumens + click + "type 1250\nkey Shift+Left\nkey Shift+Left\n";

    // Nothing is kept or dropped by it.
    auto back = sheet(selected + "key Ctrl+K\ntype find\nkey Escape\n");
    CHECK(written(back) == "lumens: 12[50]");
    CHECK(back["lamp"]["lumens"].asNumber() == 450);

    // The text can be half a number, and Enter keeps what was typed before the box opened.
    auto kept =
        sheet(x + click + "type 1.\nkey Ctrl+K\nkey Ctrl+K\ntype 5\nkey Enter\n" + selected + "key Ctrl+K\nkey Escape\nkey Enter\n");
    CHECK(place(kept, 0) == 1.5);
    CHECK(kept["lamp"]["lumens"].asNumber() == 1250);

    // The second Esc is the field's.
    auto dropped = sheet(selected + "key Ctrl+K\nkey Escape\nkey Escape\n");
    CHECK(written(dropped) == "");
    CHECK(dropped["lamp"]["lumens"].asNumber() == 450);
}


TEST_CASE("a half-typed field keeps its ring while the command box is open" * doctest::skip(!gpu())) {
    Temporary folder{L"orrery typing"};
    const std::string box = "key Ctrl+K\n" + aside + "wait 1000\n";
    auto bare = played(folder, box);
    auto typed = played(folder, x + click + "type 3\n" + box);

    // On the ring's top edge, away from its corners.
    CHECK(colour(typed, 1690, 173)[2] > colour(bare, 1690, 173)[2] + 30);
}


TEST_CASE("an Esc held a second shuts the command box and drops nothing" * doctest::skip(!gpu())) {
    auto held = sheet(lumens + click + "type 1250\nkey Ctrl+K\nhold Escape\nwait 1000\nlet Escape\n");

    CHECK(written(held) == "lumens: 1250|");
}


TEST_CASE("a press anywhere else keeps what was typed, ahead of what the press does" * doctest::skip(!gpu())) {
    const std::string typed = lumens + click + "type 725\n";
    CHECK(sheet(typed + aside + click)["lamp"]["lumens"].asNumber() == 725);

    // The slider is drawn before the field, and both are the lumens. The press comes last.
    auto slid = sheet(typed + track + click);
    CHECK(slid["lamp"]["lumens"].asNumber() == 880);
    CHECK(slid["lamp"]["steps"].asNumber() == 2);
}


TEST_CASE("a typed number past the end is held at the end" * doctest::skip(!gpu())) {
    CHECK(sheet(lumens + click + "type 2000\nkey Enter\n")["lamp"]["lumens"].asNumber() == 1600);
    CHECK(sheet(lumens + click + "type -5\nkey Enter\n")["lamp"]["lumens"].asNumber() == 0);
}


TEST_CASE("an empty name leaves the old one" * doctest::skip(!gpu())) {
    auto emptied = sheet(name + click + "key Backspace\nkey Enter\n");

    CHECK(emptied["lamp"]["name"].asText() == "Lamp");
    CHECK(emptied["lamp"]["steps"].asNumber() == 0);
}


TEST_CASE("Space typed in a field doesn't move the picture" * doctest::skip(!gpu())) {
    // Longer than anything takes to fade.
    const std::string space = "rush Space\nwait 1000\n";
    CHECK_FALSE(sheet(lumens + click + space)["moving"].asBool());

    // Nor in the command box. Once nothing's being typed it's the picture's again.
    CHECK(sheet("key Ctrl+K\n" + space + "key Escape\n" + space)["moving"].asBool());
}


TEST_CASE("the command box opens with the caret in it, empty each time" * doctest::skip(!gpu())) {
    CHECK(written(sheet("key Ctrl+K\ntype lam\nkey Escape\nkey Ctrl+K\n")) == "command: |");
    CHECK(written(sheet("key Ctrl+K\nkey Escape\n")) == "");

    // The typing goes on after a press beside it, and after Enter.
    CHECK(written(sheet("key Ctrl+K\ntype la\n" + aside + click + "type m\nkey Enter\ntype p\n")) == "command: lamp|");
}


TEST_CASE("keys typed in the command box while the button is down wait for its release" * doctest::skip(!gpu())) {
    // On the box's own line, on the box below it, and beside the box.
    for (const char* spot : {"point 900 152\n", "point 900 400\n", "point 300 900\n"}) {
        INFO(spot);
        CHECK(written(sheet(std::string("key Ctrl+K\n") + spot + "press\nrush g r\nrelease\nrush i\n")) == "command: gri|");
    }
}


TEST_CASE("a caret that blinks draws two frames a second" * doctest::skip(!gpu())) {
    // Typed in, as a number that's only been clicked has everything selected and shows no caret.
    const std::string typed = lumens + click + "type 7\nwait 1000\n";
    const std::string selected = lumens + click + "wait 1000\n";

    CHECK(frames(typed + "wait 10000\n") == frames(typed) + 20);
    CHECK(frames(selected + "wait 10000\n") == frames(selected));
}


TEST_CASE("Tab brings a field that's scrolled away into sight" * doctest::skip(!gpu())) {
    // In a window 700 wide the inspector stands under the room, past the window's foot.
    Temporary folder{L"orrery typing"};
    auto before = played(folder, "", "700x600");
    auto after = played(folder, "key Tab\n", "700x600");

    int count = 0;
    for (int row = 0; row < 600; row += 5) {
        count += colour(before, 350, row) != colour(after, 350, row);
    }
    CHECK(count > 30);
}


TEST_CASE("Tab goes to the next field and Shift and Tab to the one before") {
    Bench bench;

    SUBCASE("while the caret is in a field") {
        bench.click(Bench::first);
        bench.tap(ImGuiKey_Tab);
        CHECK(bench.text() == "other: [2]");
        bench.tap(ImGuiKey_Tab, ImGuiMod_Shift);
        CHECK(bench.text() == "one: [1]");
    }
    SUBCASE("after Enter") {
        bench.click(Bench::second);
        bench.type("3");
        bench.tap(ImGuiKey_Enter);
        bench.settle();
        bench.tap(ImGuiKey_Tab);
        CHECK(bench.text() == "name: [Old brass lamp]");
        bench.click(Bench::second);
        bench.tap(ImGuiKey_Enter);
        bench.settle();
        bench.tap(ImGuiKey_Tab, ImGuiMod_Shift);
        CHECK(bench.text() == "one: [1]");
        CHECK(bench.other == 3);
    }
    SUBCASE("after Escape") {
        bench.click(Bench::first);
        bench.type("3");
        bench.tap(ImGuiKey_Escape);
        bench.settle();
        bench.tap(ImGuiKey_Tab);
        CHECK(bench.text() == "other: [2]");
        CHECK(bench.one == 1);
    }
    SUBCASE("after a press on the slider") {
        bench.click(Bench::slider);
        bench.settle();
        bench.tap(ImGuiKey_Tab);
        CHECK(bench.text() == "other: [2]");
        bench.click(Bench::slider);
        bench.settle();
        bench.tap(ImGuiKey_Tab, ImGuiMod_Shift);
        CHECK(bench.text() == "one: [1]");
    }
    SUBCASE("from the last one round to the first") {
        bench.click(Bench::label);
        bench.tap(ImGuiKey_Enter);
        bench.settle();
        bench.tap(ImGuiKey_Tab);
        CHECK(bench.text() == "one: [1]");
    }
    SUBCASE("with a paste straight after it") {
        bench.click(Bench::first);
        bench.type("12");
        bench.tap(ImGuiKey_A, ImGuiMod_Ctrl);
        bench.tap(ImGuiKey_C, ImGuiMod_Ctrl);
        bench.tap(ImGuiKey_Tab);
        bench.tap(ImGuiKey_V, ImGuiMod_Ctrl);
        bench.tap(ImGuiKey_Enter);
        bench.settle();
        CHECK(bench.one == 12);
        CHECK(bench.other == 12);
    }
}


TEST_CASE("leaving a field untouched keeps 0.125") {
    Bench bench;
    bench.one = 0.125;
    bench.click(Bench::first);
    CHECK(bench.text() == "one: [0.125]");

    SUBCASE("with Enter") { bench.tap(ImGuiKey_Enter); }
    SUBCASE("with Tab") { bench.tap(ImGuiKey_Tab); }
    SUBCASE("with Escape") { bench.tap(ImGuiKey_Escape); }
    SUBCASE("with a press elsewhere") { bench.click(Bench::nowhere); }
    SUBCASE("with the same number typed over it") {
        bench.type("0.125");
        bench.tap(ImGuiKey_Enter);
    }

    bench.settle();
    CHECK(bench.one == 0.125);
    CHECK(bench.changes == 0);
}


TEST_CASE("an open field shows every figure of its number") {
    Bench bench;
    bench.one = 0.005;
    bench.click(Bench::first);
    bench.settle();
    bench.tap(ImGuiKey_Home);
    bench.type("3");
    CHECK(bench.text() == "one: 3|0.005");
    bench.tap(ImGuiKey_Enter);
    bench.settle();
    CHECK(bench.one == 30.005);

    // And one that Tab goes to.
    bench.other = -1234.56789;
    bench.tap(ImGuiKey_Tab);
    CHECK(bench.text() == "other: [-1234.56789]");

    CHECK(number::exact(100000) == "100000");
    CHECK(number::exact(-0.42) == "\u22120.42");
    CHECK(number::exact(0.1 + 0.2) == "0.30000000000000004");
    CHECK(number::exact(0) == "0");
    for (double value : {1e300, -5e-324, 1.0 / 3, -123456789012345680000.0, 0.0000012345678901234567}) {
        INFO(value);
        CHECK(number::read(number::exact(value), metres) == value);
    }
}


TEST_CASE("a double click in a number takes all of it with its sign") {
    // On the minus, on a figure and on the point.
    for (float across : {76.0f, 82.0f, 88.0f, 93.0f, 99.0f}) {
        INFO(across);
        Bench bench;
        bench.one = -0.42;
        bench.click({across, 24});
        bench.click({across, 24});
        CHECK(bench.text() == "one: [-0.42]");

        bench.type("5");
        bench.tap(ImGuiKey_Enter);
        bench.settle();
        CHECK(bench.one == 5);
    }
}


TEST_CASE("a press beside an open number selects it, and one in it puts the caret there") {
    Bench bench;
    bench.one = -0.42;
    bench.click(Bench::first);
    bench.settle();

    bench.click({Bench::end - 5, 24});
    CHECK(bench.text().find('|') != std::string::npos);

    for (float across : {14.0f, 60.0f, Bench::end + 4}) {
        INFO(across);
        bench.tap(ImGuiKey_End);
        bench.settle();
        bench.click({across, 24});
        CHECK(bench.text() == "one: [-0.42]");
    }
}


TEST_CASE("the first click on a name selects it, and the next puts the caret there") {
    Bench bench;
    Spot after{Bench::start + text::until(title, bench.called, 4), 144};

    bench.click(after);
    CHECK(bench.text() == "name: [Old brass lamp]");
    bench.click(after);
    CHECK(bench.text() == "name: Old |brass lamp");
}


TEST_CASE("a double click takes a word") {
    Bench bench;
    Spot inside{Bench::start + text::until(title, bench.called, 6), 144};

    bench.click(inside);
    bench.click(inside);
    CHECK(bench.text() == "name: Old [brass] lamp");

    // A third takes it all.
    bench.click(inside);
    bench.click(inside);
    bench.click(inside);
    CHECK(bench.text() == "name: [Old brass lamp]");
}


TEST_CASE("a drag across the letters selects them") {
    Bench bench;
    auto until = [&](int byte) { return Spot{Bench::start + text::until(title, bench.called, byte), 144}; };

    bench.press(until(4));
    bench.point(until(9));
    bench.button(false);
    CHECK(bench.text() == "name: Old [brass] lamp");

    // And back again, past the start.
    bench.press(until(9));
    bench.point({5, 144});
    bench.button(false);
    CHECK(bench.text() == "name: [Old brass] lamp");
}


TEST_CASE("keys typed before the button is let go wait for the field to open") {
    Bench bench;

    SUBCASE("in a number") {
        bench.press(Bench::first);
        bench.settle();
        bench.type("8");
        CHECK(bench.text() == "");
        // A window with nothing else to do goes to sleep meanwhile.
        CHECK_FALSE(queue::waiting());

        bench.button(false);
        CHECK(queue::waiting());
        bench.type("6");
        CHECK(bench.text() == "one: 86|");
    }
    SUBCASE("in a number, all in one frame, from another that's being typed in") {
        bench.click(Bench::first);
        bench.type("7");
        bench.press(Bench::second);
        bench.type("8");
        bench.button(false);
        bench.type("6");
        CHECK(bench.text() == "other: 86|");
        CHECK(bench.one == 7);
    }
    SUBCASE("in a name") {
        bench.press(Bench::label);
        bench.type("Do");
        bench.settle();
        bench.type("or");
        bench.settle();
        bench.button(false);
        CHECK(bench.text() == "name: Door|");
    }
}


TEST_CASE("nothing typed during a drag lands in a field") {
    Bench bench;

    SUBCASE("on a field, with the keys ahead of the first movement") {
        bench.press(Bench::first);
        bench.type("5");
        bench.tap(ImGuiKey_Tab);
        bench.type("6");
        bench.settle();
        bench.point({70, 24});
        bench.settle();
        CHECK(bench.one == 1.2);
    }
    SUBCASE("on a field, with the keys after it") {
        bench.press(Bench::first);
        bench.point({70, 24});
        bench.settle();
        bench.tap(ImGuiKey_Tab);
        bench.type("6");
    }
    SUBCASE("on the slider") {
        bench.press(Bench::slider);
        bench.settle();
        bench.tap(ImGuiKey_Tab);
        bench.type("6");
    }
    SUBCASE("on a field, after Escape and before the button is let go") {
        bench.press(Bench::first);
        bench.point({70, 24});
        bench.settle();
        bench.tap(ImGuiKey_Escape);
        bench.tap(ImGuiKey_Tab);
        bench.type("6");
    }

    bench.settle();
    CHECK_FALSE(queue::waiting());
    bench.button(false);
    CHECK(bench.text() == "");
    bench.tap(ImGuiKey_Enter);
    bench.settle();
    CHECK(bench.one != 6);
    CHECK(bench.other == 2);
}


TEST_CASE("keys typed straight after a drag is let go are all answered") {
    Bench bench;
    bench.press(Bench::slider);
    bench.settle();

    // All in one frame, with one key too early.
    bench.type("6");
    bench.button(false);
    bench.tap(ImGuiKey_Tab);
    bench.type("7");
    CHECK(bench.text() == "other: 7|");
    CHECK(bench.slid == 50);
}


TEST_CASE("Escape in the middle of a drag puts back what the number was") {
    Bench bench;

    SUBCASE("on a field") {
        bench.press(Bench::first);
        bench.point({70, 24});
        bench.settle();
        CHECK(bench.one == 1.2);

        bench.tap(ImGuiKey_Escape);
        bench.settle();
        CHECK(bench.one == 1);
        // The button is still down, and the drag is over.
        bench.point({90, 24});
    }
    SUBCASE("on the slider") {
        bench.press(Bench::slider);
        bench.settle();
        CHECK(bench.slid == 50);

        bench.tap(ImGuiKey_Escape);
        bench.settle();
        CHECK(bench.slid == 40);
        bench.point({90, 64});
    }

    bench.settle();
    bench.button(false);
    CHECK(bench.text() == "");
    CHECK(bench.one == 1);
    CHECK(bench.slid == 40);
    CHECK(bench.changes == 2);
    REQUIRE(bench.change.has_value());
    CHECK_FALSE(bench.change->first);
}


TEST_CASE("copying from one field and pasting in the next takes the number along") {
    Bench bench;
    // A minus sign as it's shown, which isn't the one on the keyboard.
    bench.one = -0.42;

    bench.click(Bench::first);
    bench.tap(ImGuiKey_C, ImGuiMod_Ctrl);
    bench.tap(ImGuiKey_Tab);
    bench.tap(ImGuiKey_V, ImGuiMod_Ctrl);
    bench.tap(ImGuiKey_Enter);
    bench.settle();
    CHECK(bench.other == -0.42);
    CHECK(bench.one == -0.42);

    bench.click(Bench::first);
    bench.tap(ImGuiKey_X, ImGuiMod_Ctrl);
    CHECK(bench.text() == "one: |");
}


TEST_CASE("Home and End go to the ends") {
    Bench bench;
    bench.one = 450;
    bench.click(Bench::first);

    bench.tap(ImGuiKey_Home);
    CHECK(bench.text() == "one: |450");
    bench.tap(ImGuiKey_End);
    CHECK(bench.text() == "one: 450|");
    bench.tap(ImGuiKey_Home, ImGuiMod_Shift);
    CHECK(bench.text() == "one: [450]");
}


TEST_CASE("a value that arrives while typing leaves the typing alone") {
    Bench bench;
    bench.click(Bench::first);
    bench.type("7");
    bench.settle();

    bench.one = 300;
    CHECK(bench.text() == "one: 7|");
    CHECK(bench.one == 300);

    SUBCASE("and Enter keeps what was typed") {
        bench.tap(ImGuiKey_Enter);
        bench.settle();
        CHECK(bench.one == 7);
    }
    SUBCASE("and Escape leaves the one that came") {
        bench.tap(ImGuiKey_Escape);
        bench.settle();
        CHECK(bench.one == 300);
    }
}


TEST_CASE("leaving a field that wasn't typed in keeps the value that came meanwhile") {
    Bench bench;
    bench.click(Bench::first);
    bench.settle();

    bench.one = 300;
    bench.settle();
    bench.tap(ImGuiKey_Tab);

    CHECK(bench.text() == "other: [2]");
    CHECK(bench.one == 300);
    CHECK(bench.changes == 0);
}


TEST_CASE("a typed number is given as it was typed, and as something new to undo") {
    Bench bench;
    bench.click(Bench::first);
    bench.type("0.1254");
    bench.tap(ImGuiKey_Enter);
    bench.settle();

    REQUIRE(bench.change.has_value());
    CHECK(bench.change->value == 0.1254);
    CHECK(bench.change->first);
}


// A quick hand has the next key down before it lets the last one go, and a slow frame hears them
// all at once.
TEST_CASE("keys pressed together in one frame are all answered") {
    Bench bench;

    SUBCASE("a figure pressed before Tab is let go, with nothing being typed in") {
        bench.key(ImGuiKey_Tab, true);
        bench.key(ImGuiKey_5, true);
        bench.type("5");
        bench.key(ImGuiKey_Tab, false);
        bench.key(ImGuiKey_5, false);
        CHECK(bench.text() == "one: 5|");
    }
    SUBCASE("Backspace pressed before Tab is let go") {
        bench.click(Bench::first);
        bench.type("34");
        bench.key(ImGuiKey_Tab, true);
        bench.key(ImGuiKey_Backspace, true);
        bench.key(ImGuiKey_Tab, false);
        bench.key(ImGuiKey_Backspace, false);
        CHECK(bench.text() == "other: |");
        CHECK(bench.one == 34);
    }
    SUBCASE("Home and Delete") {
        bench.click(Bench::first);
        bench.type("34");
        bench.key(ImGuiKey_Home, true);
        bench.key(ImGuiKey_Delete, true);
        bench.key(ImGuiKey_Home, false);
        bench.key(ImGuiKey_Delete, false);
        CHECK(bench.text() == "one: |4");
    }
    SUBCASE("Shift pressed straight after Tab doesn't turn it round") {
        bench.click(Bench::second);
        bench.type("34");
        bench.key(ImGuiKey_Tab, true);
        bench.key(ImGuiMod_Shift, true);
        bench.key(ImGuiKey_Tab, false);
        CHECK(bench.text() == "name: [Old brass lamp]");
    }
    SUBCASE("Ctrl pressed straight after a figure") {
        bench.click(Bench::first);
        bench.key(ImGuiKey_3, true);
        bench.type("3");
        bench.key(ImGuiMod_Ctrl, true);
        CHECK(bench.text() == "one: 3|");
    }
    SUBCASE("a press in the next field, with figures ahead of it and after it") {
        bench.click(Bench::first);
        bench.type("34");
        bench.click(Bench::second);
        bench.type("56");
        bench.key(ImGuiKey_Enter, true);
        bench.settle();
        CHECK(bench.one == 34);
        CHECK(bench.other == 56);
    }
}


TEST_CASE("words too long for their room end in three dots") {
    Bench bench; // for its fonts
    const std::string number = "\u2212100000000";
    float room = text::width(body, number);
    CHECK(text::fit(body, number, room) == number);

    std::string cut = text::fit(body, number, room - 1);
    CHECK(cut.starts_with("\u22121000"));
    CHECK(cut.ends_with("\u2026"));
    CHECK(text::width(body, cut) <= room - 1);

    // With no space left hanging, and nothing but the dots where there's room for no more.
    std::string words = "Old brass lamp";
    float four = text::until(body, words, 4) + text::width(body, "\u2026");
    CHECK(text::fit(body, words, four) == "Old\u2026");
    CHECK(text::fit(body, words, 1) == "\u2026");
}


TEST_CASE("a number is read with either minus, and with its mark or unit") {
    CHECK(number::read("12.5", metres) == 12.5);
    CHECK(number::read(" -0.42 ", metres) == -0.42);
    CHECK(number::read("\u22120.42", metres) == -0.42);
    CHECK(number::read("+3", metres) == 3);
    CHECK(number::read(".5", metres) == 0.5);
    CHECK(number::read("45\u00b0", degrees) == 45);
    CHECK(number::read("450 lm", lamplight) == 450);
    CHECK(number::read("2000", lamplight) == 2000);

    for (const char* text : {"", " ", "-", "+-3", "12abc", "nan", "inf", "1e999", "450 lm", "4 5"}) {
        INFO(text);
        CHECK_FALSE(number::read(text, metres).has_value());
    }
}


TEST_CASE("a comma is read as the point unless it could part thousands") {
    CHECK(number::read("1,5", metres) == 1.5);
    CHECK(number::read("0,125", metres) == 0.125);
    CHECK(number::read("\u22120,125", metres) == -0.125);
    CHECK(number::read(",125", metres) == 0.125);
    CHECK(number::read("12,3456", metres) == 12.3456);
    CHECK(number::read("22,5\u00b0", degrees) == 22.5);

    for (const char* text : {"1,000", "\u221212,345", "1,000,000", "1,000.5", "1.5,5", ",", "1,5,5"}) {
        INFO(text);
        CHECK_FALSE(number::read(text, metres).has_value());
    }
}


TEST_CASE("a word is letters and figures together, or one mark by itself") {
    const std::string words = "Old lamp_2, 0.98m.";

    CHECK(word::around(words, 0) == Span{0, 3});
    CHECK(word::around(words, 3) == Span{3, 4});
    CHECK(word::around(words, 6) == Span{4, 10});
    CHECK(word::around(words, 10) == Span{10, 11});
    CHECK(word::around(words, 13) == Span{12, 17});
    // Past the end it's the last one.
    CHECK(word::around(words, 18) == Span{17, 18});
    CHECK(word::around("", 0) == Span{0, 0});

    // The minus sign is three bytes, and an e with an accent is two.
    CHECK(word::around("\u22120.42", 3) == Span{3, 7});
    CHECK(word::around("caf\u00e9 bar", 1) == Span{0, 5});
    CHECK(word::before("caf\u00e9", 5) == 3);
    CHECK(word::before("caf\u00e9", 0) == 0);
}
