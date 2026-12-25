// Runs orrery-editor as somebody would, and reads the pictures it saves. The build puts it in
// build/dev.
#include "editor.h"

#include "core/json.h"
#include "ui/script.h"
#include "window/window.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace orrery;

namespace {

// The sheet at a size in pixels and a scale.
Picture sheet(const Temporary& folder, const std::string& size, const std::string& scale) {
    auto file = folder.path / (scale + ".png");
    auto shot = platform::spell(file);
    auto ended = edit({"--sheet", "--size", size, "--scale", scale, "--shot", shot});
    INFO(ended.printed);
    REQUIRE(ended.code == 0);

    return saved(file);
}


struct Extent {
    int left = 0, top = 0, right = 0, bottom = 0;
};


// The box round whatever is written inside this one, whose own top left pixel has nothing on it.
Extent written(const Picture& picture, const Extent& area) {
    // Steps of a channel that a pixel at the edge of a letter differs by, at the least.
    constexpr int visible = 40;

    auto ground = colour(picture, area.left, area.top);
    Extent found{area.right, area.bottom, area.left, area.top};

    for (int y = area.top; y < area.bottom; y++) {
        for (int x = area.left; x < area.right; x++) {
            if (std::abs(colour(picture, x, y)[0] - ground[0]) < visible) {
                continue;
            }
            found.left = std::min(found.left, x);
            found.top = std::min(found.top, y);
            found.right = std::max(found.right, x + 1);
            found.bottom = std::max(found.bottom, y + 1);
        }
    }

    return found;
}


// Every input of a script at 100%, in order. It has to read.
std::vector<window::Input> heard(std::string_view text) {
    auto steps = ui::script::read(text, 1, "scripts");
    INFO((steps.ok() ? "" : steps.error().detail));
    REQUIRE(steps.ok());

    std::vector<window::Input> inputs;
    for (const auto& step : steps.value()) {
        inputs.insert(inputs.end(), step.inputs.begin(), step.inputs.end());
    }
    return inputs;
}


// A script in a file of the test's own.
std::string scripted(const Temporary& folder, const std::string& text) {
    std::filesystem::create_directories(folder.path);
    auto file = folder.path / "test.script";
    std::ofstream(file, std::ios::binary) << text;
    return platform::spell(file);
}


// How many lines --count printed for a script.
int frames(const std::string& script) {
    Temporary folder{L"orrery count"};
    auto ended = edit({"--sheet", "--count", "--script", scripted(folder, script)});
    INFO(ended.printed);
    REQUIRE(ended.code == 0);

    int count = 0;
    for (size_t at = ended.printed.find("frame "); at != std::string::npos;
         at = ended.printed.find("frame ", at + 1)) {
        count++;
    }
    return count;
}


// Sends a close to the main window of a process, as pressing its X does.
void shut(uint32_t process) {
    size_t size = 0;
    getenv_s(&size, nullptr, 0, "windir");
    std::string windows(size, '\0');
    getenv_s(&size, windows.data(), windows.size(), "windir");
    windows.pop_back();

    std::filesystem::path root(windows);
    auto powershell = root / "System32/WindowsPowerShell/v1.0/powershell.exe";
    std::string script = "if (-not (Get-Process -Id " + std::to_string(process) +
                         ").CloseMainWindow()) { exit 1 }";
    auto program = platform::Program::start(powershell, {"-NoProfile", "-Command", script});
    REQUIRE(program.ok());

    std::string printed;
    while (auto line = program.value().line(editorHang)) {
        printed += *line + "\n";
    }
    INFO(printed);
    REQUIRE(program.value().wait(editorHang) == 0);
}

} // namespace


TEST_CASE("a window at 150% draws its letters at 150%" * doctest::skip(!gpu())) {
    Temporary folder{L"orrery toolkit"};
    std::filesystem::create_directories(folder.path);

    // Where the inspector's Lamp is, and the same place at 150%.
    Extent small = written(sheet(folder, "1920x1080", "1"), {1630, 64, 1690, 94});
    Extent large = written(sheet(folder, "2880x1620", "1.5"), {2445, 96, 2535, 141});

    double wide = small.right - small.left;
    double tall = small.bottom - small.top;
    REQUIRE(wide > 30);
    REQUIRE(tall > 10);

    // Each edge can fall a pixel either way.
    CHECK(large.right - large.left == doctest::Approx(wide * 1.5).epsilon(2 / (wide * 1.5)));
    CHECK(large.bottom - large.top == doctest::Approx(tall * 1.5).epsilon(2 / (tall * 1.5)));
    CHECK(std::abs(large.left - small.left * 1.5) <= 2);
}


// Needs no card, as the flags are read before one is opened.
TEST_CASE("a flag the editor doesn't know stops it and is named") {
    auto ended = edit({"--sheet", "--colour"});

    CHECK(ended.code == 1);
    CHECK(ended.printed.find("nothing called --colour") != std::string::npos);
}


// Needs a window, which is kept from coming to the front. Without the debug layer it would prove
// nothing.
TEST_CASE("the sheet opens and closes with nothing said by the debug layer" *
          doctest::skip(!gpu() || !window::Window::possible() || !listening())) {
    _putenv_s("SDL_WINDOW_ACTIVATE_WHEN_SHOWN", "0");
    auto file = repository() / "build/dev/orrery-editor.exe";
    auto program = platform::Program::start(file, {"--sheet", "--count"});
    REQUIRE(program.ok());

    // It has drawn, so there's a window with something in it to close.
    auto first = program.value().line(editorHang);
    REQUIRE(first.has_value());
    REQUIRE(first->starts_with("frame 1:"));

    shut(program.value().pid());

    std::string printed;
    while (auto line = program.value().line(editorHang)) {
        printed += *line + "\n";
    }
    INFO(printed);
    CHECK(program.value().wait(editorHang) == 0);
}


TEST_CASE("a script's steps arrive in order" * doctest::skip(!gpu())) {
    auto script = platform::spell(repository() / "tests/editor/sheet.script");
    auto ended = edit({"--sheet", "--script", script, "--state"});
    INFO(ended.printed);
    REQUIRE(ended.code == 0);

    auto state = parse(ended.printed.substr(ended.printed.find('{')));
    REQUIRE(state.ok());

    // Each input as its kind, its key or text, and whether it went down.
    std::vector<std::string> said;
    for (const Json& input : state.value()["panels"]["sheet"]["inputs"].asList()) {
        std::string each = input["kind"].asText();
        if (input["name"].isText() && each != "drop") {
            each += " " + input["name"].asText();
        }
        if (input["down"].asBool()) {
            each += " down";
        }
        said.push_back(each);
    }

    std::vector<std::string> wanted{
        "pointer",          "button down",   "button",       "wheel",
        "key Left Alt down", "button down",  "button",       "key Left Alt",
        "key Left Shift down", "key Home down", "key Home",  "key Left Shift",
        "text 12.5",        "text 7",        "key Tab down", "key Tab",
        "text 8",           "key Return down", "key Return", "drop"};
    CHECK(said == wanted);
}


// Needs no card, as a script is read before one is asked for.
TEST_CASE("a script with a step nobody knows stops and says which") {
    Temporary folder{L"orrery script"};
    auto file = scripted(folder, "point 1 2\n\npres\nwait 5\n");
    auto ended = edit({"--sheet", "--script", file});

    CHECK(ended.code == 1);
    CHECK(ended.printed.find("Line 3 of the script, \"pres\"") != std::string::npos);
    CHECK(ended.printed.find("no step called pres") != std::string::npos);
}


TEST_CASE("with nothing moving the sheet draws no frames" * doctest::skip(!gpu())) {
    // The window's first frames and the pointer's are drawn, or this would pass for a program that
    // draws nothing at all.
    int before = frames("point 100 100");
    CHECK(before > 0);

    CHECK(frames("point 100 100, wait 2000") == before);

    // And with the picture drifting a wait draws 60 frames a second, so the count does see a wait.
    CHECK(frames("key Space, wait 1000") == frames("key Space") + 60);
}


TEST_CASE("an empty script and blank steps read as no steps") {
    for (const char* text : {"", "\n\n", " , ,\r\n , \r\n", "\xEF\xBB\xBF"}) {
        auto steps = ui::script::read(text, 1, "");
        REQUIRE(steps.ok());
        CHECK(steps.value().empty());
    }
}


TEST_CASE("a script from Windows reads with its mark and line endings") {
    auto steps = ui::script::read("\xEF\xBB\xBFpress\r\n\r\nwait 80\r\n", 1, "");

    REQUIRE(steps.ok());
    REQUIRE(steps.value().size() == 2);
    CHECK(steps.value()[0].inputs.size() == 1);
    CHECK(steps.value()[1].wait == doctest::Approx(0.08));
}


TEST_CASE("a step that can't be read is refused with its line") {
    const char* wrong[] = {"point 1700",  "point 1 2 3", "point one 2", "point inf 2",
                           "wheel",       "wait",        "wait -1",     "wait 1e9",
                           "press top",   "key",         "key Shift+",  "key Hyper+K",
                           "hold",        "let Nothing", "type",        "rush",
                           "rush 7 Tba",  "drop",        "settle",      "await otis",
                           "Point 1 2"};

    for (const char* step : wrong) {
        INFO(step);
        auto steps = ui::script::read(std::string("press\n") + step, 1, "");

        REQUIRE_FALSE(steps.ok());
        CHECK(steps.error().code == "invalid");
        CHECK(steps.error().path == "line 2");
        CHECK(steps.error().got == step);
    }
}


TEST_CASE("a comma ends a step inside type, and the refusal says so") {
    auto steps = ui::script::read("type 1,5", 1, "");

    REQUIRE_FALSE(steps.ok());
    CHECK(steps.error().got == "5");
    CHECK(steps.error().detail.find("A comma ends a step, inside type too.") != std::string::npos);

    auto two = ui::script::read("type 1 , press", 1, "");
    REQUIRE(two.ok());
    CHECK(two.value().size() == 2);
    CHECK(two.value()[0].inputs[0].name == "1");
}


TEST_CASE("a point is scaled, and what follows it happens there") {
    auto steps = ui::script::read("point 1700 187, wheel -1", 1.5f, "");
    REQUIRE(steps.ok());

    // 1700 * 1.5 = 2550 and 187 * 1.5 = 280.5.
    const auto& wheel = steps.value()[1].inputs[0];
    CHECK(wheel.kind == window::Input::Kind::wheel);
    CHECK(wheel.x == 2550);
    CHECK(wheel.y == 280.5);
    CHECK(wheel.notches == -1);
}


TEST_CASE("a held key goes with what's pressed until it's let go") {
    auto inputs = heard("hold Ctrl, press right, key Ctrl+Shift+K, release right, let Ctrl, press");

    // Ctrl goes down once, stays down through Ctrl+Shift+K, and comes up at let.
    REQUIRE(inputs.size() == 9);
    CHECK(inputs[0].name == "Left Ctrl");
    CHECK(inputs[1].button == 3);
    CHECK(inputs[1].ctrl);
    CHECK(inputs[2].name == "Left Shift");
    CHECK(inputs[3].name == "K");
    CHECK(inputs[3].ctrl);
    CHECK(inputs[3].shift);
    CHECK(inputs[5].name == "Left Shift");
    CHECK_FALSE(inputs[5].shift);
    CHECK(inputs[6].ctrl);
    CHECK(inputs[7].name == "Left Ctrl");
    CHECK_FALSE(inputs[7].ctrl);
    CHECK_FALSE(inputs[8].ctrl);
}


TEST_CASE("rush types a number or one character and presses a key's name") {
    auto inputs = heard("rush 3 Tab 45 a");

    REQUIRE(inputs.size() == 5);
    CHECK(inputs[0].name == "3");
    CHECK(inputs[1].kind == window::Input::Kind::key);
    CHECK(inputs[3].kind == window::Input::Kind::text);
    CHECK(inputs[3].name == "45");
    CHECK(inputs[4].kind == window::Input::Kind::text);
}


TEST_CASE("a dropped file is found from the script's folder") {
    auto inputs = heard("point 10 20, drop models/a box.glb");

    CHECK(inputs[1].kind == window::Input::Kind::drop);
    CHECK(std::filesystem::path(inputs[1].name) == "scripts/models/a box.glb");
    CHECK(inputs[1].x == 10);
    CHECK(inputs[1].y == 20);
}
