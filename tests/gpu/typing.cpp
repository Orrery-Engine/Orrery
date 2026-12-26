// Typing in the sample's fields by script, and the arithmetic behind it. The cases that rush keys
// and the one about the command box guard what editor/ui/queue.cpp and typing.cpp lean on inside
// Dear ImGui, which an update of it can change with no word from the build.
#include "editor.h"

#include "core/json.h"
#include "ui/controls/number.h"
#include "ui/queue.h"
#include "ui/text.h"
#include "ui/typing.h"
#include "ui/word.h"

#include <imgui.h>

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

// Long enough that the next press isn't the second of a double click.
const std::string later = "wait 1000\n";

const Measure metres;
const Measure lamplight{.step = 5, .least = 0, .most = 1600, .unit = "lm"};
const Measure degrees{.step = 1, .mark = "\u00b0"};


// What the sheet holds once a script has been played.
Json sheet(const std::string& script, const std::string& size = "1920x1080") {
    Temporary folder{L"orrery typing"};
    auto ended = edit({"--sheet", "--state", "--size", size, "--movement", "on", "--script", scripted(folder, script)});
    INFO(ended.printed);
    REQUIRE(ended.code == 0);

    auto state = parse(ended.printed.substr(ended.printed.find('{')));
    REQUIRE(state.ok());
    return state.value()["panels"]["sheet"];
}


// One of the lamp's three positions.
double place(const Json& sheet, size_t axis) { return sheet["lamp"]["position"].asList()[axis].asNumber(); }


// The line being typed in, as its field, its text with the selection in brackets, or a bar for the
// caret. The text has to be plain letters.
std::string written(const Json& sheet) {
    const Json& typing = sheet["typing"];
    if (typing.isNull()) {
        return "";
    }

    std::string text = typing["text"].asText();
    auto from = size_t(typing["from"].asNumber());
    auto to = size_t(typing["to"].asNumber());

    if (from == to) {
        text.insert(to, "|");
    } else {
        text.insert(std::max(from, to), "]");
        text.insert(std::min(from, to), "[");
    }
    return typing["field"].asText() + ": " + text;
}


// Two fields and nothing else, in a Dear ImGui with no card. It's for what a script can't do, such
// as keys pressed together, or a value that comes from somebody else.
struct Bench {
    double one = 1, other = 2;
    std::optional<Change> change; // the last one that the first field gave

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

        // Whatever the last case left pressed or being typed in, and a double click's time.
        io.ClearInputKeys();
        io.ClearInputMouse();
        settle();
        typing::end();
        settle();
        change.reset();
        one = 1;
        other = 2;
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
            change = given;
            one = given->value;
        }
        if (auto given = number::draw(pen, "other", {10, 50, 100, 28}, 0, other, metres)) {
            other = given->value;
        }

        ImGui::End();
        ImGui::EndFrame();
    }

    // Enough of them for everything that has been heard. It's half a second, in which a key that
    // isn't let go repeats.
    void settle() {
        for (int count = 0; count < 30; count++) {
            frame();
        }
    }

    void click(float across, float down) {
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent(across, down);
        io.AddMouseButtonEvent(0, true);
        io.AddMouseButtonEvent(0, false);
    }

    void key(ImGuiKey key, bool down) { ImGui::GetIO().AddKeyEvent(key, down); }
    void type(const char* words) { ImGui::GetIO().AddInputCharactersUTF8(words); }

    std::string text() {
        auto place = typing::place();
        return place ? place->name + ": " + place->words : "";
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
    CHECK(sheet(lumens + click + "type 725\n")["typing"]["text"].asText() == "725");

    auto dropped = sheet(lumens + click + "type 725\nkey Escape\n");
    CHECK(dropped["lamp"]["lumens"].asNumber() == 450);
    CHECK(dropped["lamp"]["steps"].asNumber() == 0);
    CHECK(written(dropped) == "");
}


TEST_CASE("text that isn't a number puts the old one back" * doctest::skip(!gpu())) {
    for (const std::string& text : {"bright", "12abc", "nan", "inf", "-", "1.2.3"}) {
        INFO(text);
        auto typed = sheet(lumens + click + "type " + text + "\nkey Enter\n");
        CHECK(typed["lamp"]["lumens"].asNumber() == 450);
        CHECK(typed["lamp"]["steps"].asNumber() == 0);
    }

    CHECK(sheet(lumens + click + "key Backspace\nkey Enter\n")["lamp"]["lumens"].asNumber() == 450);
}


TEST_CASE("keys typed straight after Tab all reach the next field" * doctest::skip(!gpu())) {
    auto typed = sheet(x + click + "rush 3 Tab 45 Tab 6.5 Enter\n");

    CHECK(place(typed, 0) == 3);
    CHECK(place(typed, 1) == 45);
    CHECK(place(typed, 2) == 6.5);

    // And straight after a click, and after the command box opens and shuts.
    CHECK(written(sheet(x + click + "rush 1 2 Tab 4 5 Home 9\n")) == "place y: 9|45");
    CHECK(written(sheet(x + click + "rush 7 Ctrl+K a b\n")) == "command: ab|");
    CHECK(written(sheet(x + click + "rush 7 Ctrl+K a b Escape 8\n")) == "place x: 78|");
}


TEST_CASE("a paste straight after Tab reaches the next field" * doctest::skip(!gpu())) {
    auto typed = sheet(x + click + "rush 12 Ctrl+A Ctrl+C Tab Ctrl+V Enter\n");

    CHECK(place(typed, 0) == 12);
    CHECK(place(typed, 1) == 12);
}


TEST_CASE("a field keeps its caret when a popup opens and shuts over it" * doctest::skip(!gpu())) {
    const std::string selected = lumens + click + "type 1250\nkey Shift+Left\nkey Shift+Left\n";
    CHECK(written(sheet(selected)) == "lumens: 12[50]");

    // Nothing is kept or dropped by it, and the text can be half a number.
    auto back = sheet(selected + "key Ctrl+K\ntype find\nkey Escape\n");
    CHECK(written(back) == "lumens: 12[50]");
    CHECK(back["lamp"]["lumens"].asNumber() == 450);

    CHECK(sheet(x + click + "type 1.\nkey Ctrl+K\nkey Ctrl+K\ntype 5\nkey Enter\n")["lamp"]["position"].asList()[0].asNumber() == 1.5);
    CHECK(sheet(selected + "key Ctrl+K\nkey Escape\nkey Enter\n")["lamp"]["lumens"].asNumber() == 1250);

    // The second Esc is the field's.
    auto dropped = sheet(selected + "key Ctrl+K\nkey Escape\nkey Escape\n");
    CHECK(written(dropped) == "");
    CHECK(dropped["lamp"]["lumens"].asNumber() == 450);
}


TEST_CASE("an Esc held a second shuts the command box and drops nothing" * doctest::skip(!gpu())) {
    auto held = sheet(lumens + click + "type 1250\nkey Ctrl+K\nhold Escape\nwait 1000\nlet Escape\n");

    CHECK(written(held) == "lumens: 1250|");
}


TEST_CASE("Tab goes to the next field and Shift and Tab to the one before" * doctest::skip(!gpu())) {
    CHECK(written(sheet(x + click + "key Tab\n")) == "place y: [0.98]");
    CHECK(written(sheet(x + click + "key Tab\nkey Tab\nkey Shift+Tab\n")) == "place y: [0.98]");

    auto both = sheet(x + click + "type 3\nkey Tab\ntype 4\nkey Shift+Tab\ntype 5\nkey Enter\n");
    CHECK(place(both, 0) == 5);
    CHECK(place(both, 1) == 4);
}


TEST_CASE("leaving a field untouched keeps 0.125" * doctest::skip(!gpu())) {
    const std::string eighth = x + click + "type 0.125\nkey Enter\n" + later;
    CHECK(place(sheet(eighth), 0) == 0.125);
    CHECK(written(sheet(eighth + click)) == "place x: [0.12]");

    for (const std::string& leaving : {"key Enter\n", "key Tab\n", "key Escape\n", "type 0.12\nkey Enter\n"}) {
        INFO(leaving);
        auto left = sheet(eighth + click + leaving);
        CHECK(place(left, 0) == 0.125);
        CHECK(left["lamp"]["steps"].asNumber() == 1);
    }
    CHECK(place(sheet(eighth + click + later + aside + click), 0) == 0.125);
}


TEST_CASE("a press anywhere else keeps what was typed, ahead of what the press does" * doctest::skip(!gpu())) {
    const std::string typed = lumens + click + "type 725\n";
    CHECK(sheet(typed + aside + click)["lamp"]["lumens"].asNumber() == 725);

    // The slider is drawn before the field, and both are the lumens. The press comes last.
    auto slid = sheet(typed + track + click);
    CHECK(slid["lamp"]["lumens"].asNumber() == 880);
    CHECK(slid["lamp"]["steps"].asNumber() == 2);

    // In another field it puts the caret there.
    auto moved = sheet(typed + x + click);
    CHECK(moved["lamp"]["lumens"].asNumber() == 725);
    CHECK(moved["typing"]["field"].asText() == "place x");
}


TEST_CASE("a typed number past the end is held at the end" * doctest::skip(!gpu())) {
    CHECK(sheet(lumens + click + "type 2000\nkey Enter\n")["lamp"]["lumens"].asNumber() == 1600);
    CHECK(sheet(lumens + click + "type -5\nkey Enter\n")["lamp"]["lumens"].asNumber() == 0);
}


TEST_CASE("copying from one field and pasting in the next takes the number along" * doctest::skip(!gpu())) {
    auto copied = sheet(lumens + click + "key Ctrl+C\nkey Escape\n" + x + click + "key Ctrl+V\nkey Enter\n");
    CHECK(place(copied, 0) == 450);
    CHECK(copied["lamp"]["lumens"].asNumber() == 450);

    // A minus sign as it's shown, which isn't the one on the keyboard.
    CHECK(place(sheet(x + click + "key Ctrl+C\nkey Tab\nkey Ctrl+V\nkey Enter\n"), 1) == -0.42);

    CHECK(written(sheet(lumens + click + "key Ctrl+X\n")) == "lumens: |");
}


TEST_CASE("Home and End go to the ends" * doctest::skip(!gpu())) {
    CHECK(written(sheet(lumens + click + "key Home\ntype 1\n")) == "lumens: 1|450");
    CHECK(written(sheet(lumens + click + "key Home\nkey End\ntype 1\n")) == "lumens: 4501|");
    CHECK(written(sheet(lumens + click + "key Home\nkey Shift+End\n")) == "lumens: [450]");
}


TEST_CASE("a double click takes a word" * doctest::skip(!gpu())) {
    const std::string renamed = name + click + "key Ctrl+A\ntype Old brass lamp\nkey Enter\n" + later;
    CHECK(sheet(renamed)["lamp"]["name"].asText() == "Old brass lamp");

    CHECK(written(sheet(renamed + name + click + click)) == "name: Old [brass] lamp");
    // Two more take it all.
    CHECK(written(sheet(renamed + name + click + click + click)) == "name: [Old brass lamp]");
}


TEST_CASE("a drag across the letters selects them" * doctest::skip(!gpu())) {
    const std::string renamed = name + click + "key Ctrl+A\ntype Old brass lamp\nkey Enter\n" + later;

    CHECK(written(sheet(renamed + "point 1632 80\npress\npoint 1900 80\nrelease\n")) == "name: [Old brass lamp]");
    // Up to the letter the pointer is on, wherever the font has that.
    auto partly = sheet(renamed + "point 1632 80\npress\npoint 1665 80\nrelease\n")["typing"];
    CHECK(partly["from"].asNumber() == 0);
    CHECK(partly["to"].asNumber() > 1);
    CHECK(partly["to"].asNumber() < 9);
}


TEST_CASE("an empty name leaves the old one" * doctest::skip(!gpu())) {
    auto emptied = sheet(name + click + "key Ctrl+A\nkey Backspace\nkey Enter\n");

    CHECK(emptied["lamp"]["name"].asText() == "Lamp");
    CHECK(emptied["lamp"]["steps"].asNumber() == 0);
}


TEST_CASE("Space typed in a field doesn't move the picture" * doctest::skip(!gpu())) {
    // Longer than anything takes to fade.
    const std::string space = "rush Space\nwait 1000\n";
    CHECK(sheet(space)["moving"].asBool());

    CHECK_FALSE(sheet(lumens + click + space)["moving"].asBool());
    CHECK_FALSE(sheet("key Ctrl+K\n" + space)["moving"].asBool());
    // Once nothing's being typed it's the picture's again.
    CHECK(sheet(lumens + click + "key Enter\n" + space)["moving"].asBool());
}


TEST_CASE("the command box opens with the caret in it, empty each time" * doctest::skip(!gpu())) {
    CHECK(written(sheet("key Ctrl+K\n")) == "command: |");
    CHECK(written(sheet("key Ctrl+K\ntype lam\n")) == "command: lam|");
    CHECK(written(sheet("key Ctrl+K\ntype lam\nkey Escape\nkey Ctrl+K\n")) == "command: |");
    CHECK(written(sheet("key Ctrl+K\nkey Escape\n")) == "");

    // The typing goes on after a press beside it, and after Enter.
    CHECK(written(sheet("key Ctrl+K\ntype lam\n" + aside + click + "type p\n")) == "command: lamp|");
    CHECK(written(sheet("key Ctrl+K\ntype lam\nkey Enter\ntype p\n")) == "command: lamp|");
}


TEST_CASE("a caret that blinks draws two frames a second" * doctest::skip(!gpu())) {
    // Typed in, as a number that's only been clicked has everything selected and shows no caret.
    const std::string typed = lumens + click + "type 7\n" + later;

    CHECK(frames(typed + "wait 10000\n") == frames(typed) + 20);
    CHECK(frames(lumens + click + later + "wait 10000\n") == frames(lumens + click + later));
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


TEST_CASE("a value that arrives while typing leaves the typing alone") {
    Bench bench;
    bench.click(50, 24);
    bench.settle();
    bench.type("7");
    bench.settle();

    bench.one = 300;
    bench.settle();
    CHECK(bench.text() == "one: 7");
    CHECK(bench.one == 300);

    SUBCASE("and Enter keeps what was typed") {
        bench.key(ImGuiKey_Enter, true);
        bench.settle();
        CHECK(bench.one == 7);
    }
    SUBCASE("and Escape leaves the one that came") {
        bench.key(ImGuiKey_Escape, true);
        bench.settle();
        CHECK(bench.one == 300);
    }
}


TEST_CASE("leaving a field that wasn't typed in keeps the value that came meanwhile") {
    Bench bench;
    bench.click(50, 24);
    bench.settle();

    bench.one = 300;
    bench.settle();
    bench.key(ImGuiKey_Tab, true);
    bench.settle();

    CHECK(bench.text() == "other: 2");
    CHECK(bench.one == 300);
    CHECK_FALSE(bench.change.has_value());
}


TEST_CASE("a typed number is given as it was typed, and as something new to undo") {
    Bench bench;
    bench.click(50, 24);
    bench.settle();
    bench.type("0.1254");
    bench.key(ImGuiKey_Enter, true);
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
        bench.settle();
        CHECK(bench.text() == "one: 5");
    }
    SUBCASE("Backspace pressed before Tab is let go") {
        bench.click(50, 24);
        bench.type("34");
        bench.key(ImGuiKey_Tab, true);
        bench.key(ImGuiKey_Backspace, true);
        bench.key(ImGuiKey_Tab, false);
        bench.key(ImGuiKey_Backspace, false);
        bench.settle();
        CHECK(bench.one == 34);
        CHECK(bench.text() == "other: ");
    }
    SUBCASE("Home and Delete") {
        bench.click(50, 24);
        bench.type("34");
        bench.key(ImGuiKey_Home, true);
        bench.key(ImGuiKey_Delete, true);
        bench.key(ImGuiKey_Home, false);
        bench.key(ImGuiKey_Delete, false);
        bench.settle();
        CHECK(bench.text() == "one: 4");
    }
    SUBCASE("Shift pressed straight after Tab doesn't turn it round") {
        bench.click(50, 24);
        bench.type("34");
        bench.key(ImGuiKey_Tab, true);
        bench.key(ImGuiMod_Shift, true);
        bench.key(ImGuiKey_Tab, false);
        bench.settle();
        CHECK(bench.text() == "other: 2");
    }
    SUBCASE("Ctrl pressed straight after a figure") {
        bench.click(50, 24);
        bench.key(ImGuiKey_3, true);
        bench.type("3");
        bench.key(ImGuiMod_Ctrl, true);
        bench.settle();
        CHECK(bench.text() == "one: 3");
    }
    SUBCASE("a press in the next field, with figures ahead of it and after it") {
        bench.click(50, 24);
        bench.type("34");
        bench.click(50, 64);
        bench.type("56");
        bench.key(ImGuiKey_Enter, true);
        bench.settle();
        CHECK(bench.one == 34);
        CHECK(bench.other == 56);
    }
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

    for (const char* text : {"", " ", "-", "+-3", "1,5", "12abc", "nan", "inf", "1e999", "450 lm", "4 5"}) {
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
