// Opening a window and hearing what happens to it. PowerShell plays the part of whoever else is at
// the machine, and closes, resizes and holds the windows from outside.

#include "window/window.h"
#include "core/platform.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace platform = orrery::platform;
namespace files = std::filesystem;
using orrery::window::Input;
using orrery::window::Window;

// Seconds that only a hang would reach.
constexpr double hang = 60;

// A test's window shouldn't take the keyboard from whoever is typing. SDL copies the environment
// once, so this has to come above every case, as their skip starts SDL before main.
static const int quiet = _putenv_s("SDL_WINDOW_ACTIVATE_WHEN_SHOWN", "0");

// What each script starts with. It takes $window and whatever else the case set above it.
static const char* const prelude = R"~(
$ErrorActionPreference = 'Stop'
Add-Type -Namespace Orrery -Name User -MemberDefinition @'
public struct Rect { public int left, top, right, bottom; }
public struct Thread {
    public int size, flags;
    public IntPtr active, focus, capture, menu, moved, caret;
    public Rect place;
}
[DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr context);
[DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr window);
[DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr window, out Rect rect);
[DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr window, out Rect rect);
[DllImport("user32.dll")] public static extern bool PostMessage(IntPtr window, uint message,
    IntPtr first, IntPtr second);
[DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr window, int command);
[DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr window, IntPtr after,
    int x, int y, int width, int height, uint flags);
[DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr window);
[DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
[DllImport("user32.dll")] public static extern bool IsWindow(IntPtr window);
[DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr window,
    IntPtr process);
[DllImport("user32.dll")] public static extern bool GetGUIThreadInfo(uint thread, ref Thread info);
'@
$user = [Orrery.User]
# Or Windows would give this script sizes divided by the screen's scale.
$null = $user::SetProcessDpiAwarenessContext([IntPtr](-4))
$window = [IntPtr]$window
)~";


// Starts PowerShell on a script about a window.
static platform::Program script(const Window& window, const std::string& body) {
    char windows[260];
    size_t length = 0;
    REQUIRE(getenv_s(&length, windows, "windir") == 0);
    auto powershell = files::path(windows) / "System32/WindowsPowerShell/v1.0/powershell.exe";
    auto number = std::to_string(reinterpret_cast<std::uintptr_t>(window.handle()));
    std::string whole = "$window = " + number + "\n" + prelude + body;

    auto program = platform::Program::start(powershell, {"-NoProfile", "-Command", whole});
    REQUIRE(program.ok());
    return std::move(program.value());
}


// Runs a script to its end and gives back the last line it printed.
static std::string run(const Window& window, const std::string& body) {
    auto program = script(window, body);

    std::string last;
    while (auto line = program.line(hang)) {
        last = *line;
    }

    auto code = program.wait(hang);
    INFO(last);
    REQUIRE(code == 0);
    return last;
}


// Opens a window, and fails the case when it can't.
static std::unique_ptr<Window> open(int width = 640, int height = 360) {
    auto window = Window::open("Orrery test", width, height);
    REQUIRE(window.ok());
    return std::move(window.value());
}


// How many of the inputs are of this kind.
static int count(const std::vector<Input>& inputs, Input::Kind kind) {
    return static_cast<int>(std::count_if(inputs.begin(), inputs.end(),
                                          [&](const Input& input) { return input.kind == kind; }));
}


// Waits until the window has said something of this kind, and gives back all it said by then.
static std::vector<Input> until(Window& window, Input::Kind kind) {
    std::vector<Input> heard;
    double deadline = platform::now() + hang;

    while (!count(heard, kind) && platform::now() < deadline) {
        for (const Input& input : window.wait(1)) {
            heard.push_back(input);
        }
    }

    REQUIRE(count(heard, kind) > 0);
    return heard;
}


TEST_CASE("a window opened 640 by 360 is that many pixels" * doctest::skip(!Window::possible())) {
    auto window = open();

    CHECK(window->width() == 640);
    CHECK(window->height() == 360);

    // As Windows itself has it, and at the scale Windows says the screen is.
    std::string size = run(*window, R"~(
$rect = New-Object Orrery.User+Rect
$null = $user::GetClientRect($window, [ref]$rect)
"$($rect.right) $($rect.bottom) $($user::GetDpiForWindow($window))"
)~");
    CHECK(size == "640 360 " + std::to_string(static_cast<int>(window->scale() * 96 + 0.5)));
}


TEST_CASE("closing a window gives one close" * doctest::skip(!Window::possible())) {
    auto window = open();
    window->poll();

    // The resize comes after the close, so hearing it means no second close is on its way.
    run(*window, R"~(
$null = $user::PostMessage($window, 0x10, 0, 0)
$null = $user::SetWindowPos($window, 0, 0, 0, 500, 400, 0x16)
)~");
    auto heard = until(*window, Input::Kind::size);

    CHECK(count(heard, Input::Kind::close) == 1);
    CHECK(window->width() > 0);
}


// Sets a window's client area, as somebody dragging its edge would.
static const char* const resize = R"~(
$outer = New-Object Orrery.User+Rect
$inner = New-Object Orrery.User+Rect
$null = $user::GetWindowRect($window, [ref]$outer)
$null = $user::GetClientRect($window, [ref]$inner)
$wide = 400 + $outer.right - $outer.left - $inner.right
$high = 300 + $outer.bottom - $outer.top - $inner.bottom
$null = $user::SetWindowPos($window, 0, 0, 0, $wide, $high, 0x16)
)~";


TEST_CASE("a window made smaller gives its new size" * doctest::skip(!Window::possible())) {
    auto window = open();
    window->poll();

    run(*window, resize);
    auto heard = until(*window, Input::Kind::size);
    CHECK(window->width() == 400);
    CHECK(window->height() == 300);

    // A close sent afterwards, so that a second size would have arrived before it.
    run(*window, "$null = $user::PostMessage($window, 0x10, 0, 0)");
    for (const Input& input : until(*window, Input::Kind::close)) {
        heard.push_back(input);
    }
    CHECK(count(heard, Input::Kind::size) == 1);
}


TEST_CASE("a minimised window is 0 by 0 until it comes back" * doctest::skip(!Window::possible())) {
    auto window = open();
    window->poll();

    run(*window, "$null = $user::ShowWindow($window, 7)");
    CHECK(count(until(*window, Input::Kind::size), Input::Kind::size) == 1);
    CHECK(window->width() == 0);
    CHECK(window->height() == 0);

    run(*window, "$null = $user::ShowWindow($window, 4)");
    CHECK(count(until(*window, Input::Kind::size), Input::Kind::size) == 1);
    CHECK(window->width() == 640);
    CHECK(window->height() == 360);
}


TEST_CASE("a window gives front when it comes forward and when it goes back" *
          doctest::skip(!Window::possible())) {
    auto first = open();
    auto second = open();
    first->poll();
    second->poll();

    const std::string forward = R"~(
$null = $user::SetForegroundWindow($window)
$user::GetForegroundWindow() -eq $window
)~";

    // Windows lets a program take the front only at some moments, and not while somebody types.
    if (run(*first, forward) != "True") {
        MESSAGE("NOT TRIED: Windows wouldn't bring a test window to the front.");
        return;
    }
    auto came = until(*first, Input::Kind::front);
    CHECK(came.back().down);

    if (run(*second, forward) != "True") {
        MESSAGE("HALF TRIED: Windows wouldn't bring the second test window to the front.");
        return;
    }
    auto went = until(*first, Input::Kind::front);
    CHECK_FALSE(went.back().down);
    CHECK(until(*second, Input::Kind::front).back().down);
}


TEST_CASE("waiting on a quiet window returns nothing" * doctest::skip(!Window::possible())) {
    auto window = open();
    window->poll();

    CHECK(window->wait(0.05).empty());
}


TEST_CASE("each of two windows hears only what happened to it" *
          doctest::skip(!Window::possible())) {
    auto first = open();
    auto second = open();
    first->poll();
    second->poll();

    run(*first, "$null = $user::PostMessage($window, 0x10, 0, 0)");
    run(*second, resize);

    CHECK(count(until(*first, Input::Kind::close), Input::Kind::size) == 0);
    CHECK(count(until(*second, Input::Kind::size), Input::Kind::close) == 0);
    CHECK(first->width() == 640);
    CHECK(second->width() == 400);
}


TEST_CASE("a window with no width or height is refused") {
    auto narrow = Window::open("Orrery test", 0, 360);
    REQUIRE_FALSE(narrow.ok());
    CHECK(narrow.error().code == "range");
    CHECK(narrow.error().path == "width");

    auto flat = Window::open("Orrery test", 640, 0);
    REQUIRE_FALSE(flat.ok());
    CHECK(flat.error().code == "range");
    CHECK(flat.error().path == "height");
}


TEST_CASE("a hundred windows opened and closed leave the process no bigger" *
          doctest::skip(!Window::possible())) {
    // The first window of a process loads about 9 MB of Windows' own that stays.
    open();
    open();
    auto before = platform::memory();

    for (int index = 0; index < 100; index++) {
        open();
    }
    // Closing isn't waited for, and jobs run in turn, so one more open means the hundred are gone.
    open();

    auto after = platform::memory();
    auto left = static_cast<long long>(after) - static_cast<long long>(before);
    MESSAGE("A hundred windows left ", left, " bytes behind.");
    CHECK(left < 8 * 1024 * 1024);
}


// A file whose arrival tells a script to let go.
struct Signal {
    // The process ID keeps two worktrees testing at once out of each other's way.
    files::path file =
        files::temp_directory_path() / ("orrery window " + std::to_string(platform::pid()));

    Signal() {
        files::remove(file);
    }
    ~Signal() {
        std::error_code ignored;
        files::remove(file, ignored);
    }
    void give() const {
        std::ofstream{file};
    }
};


// Holds a title bar, as somebody starting to drag it does, until the file arrives. It says at the
// end whether the window was held all along.
static const char* const holding = R"~(
$thread = $user::GetWindowThreadProcessId($window, 0)
function Test-Held {
    $info = New-Object Orrery.User+Thread
    $info.size = [Runtime.InteropServices.Marshal]::SizeOf($info)
    $null = $user::GetGUIThreadInfo($thread, [ref]$info)
    ($info.flags -band 2) -and $info.moved -eq $window
}
$limit = (Get-Date).AddSeconds(30)
$null = $user::PostMessage($window, 0x112, 0xF010, 0)
while (-not (Test-Held) -and (Get-Date) -lt $limit) { Start-Sleep -Milliseconds 10 }
if (-not (Test-Held)) { 'never held'; exit }
'holding'
while (-not (Test-Path -LiteralPath $signal) -and (Get-Date) -lt $limit) {
    Start-Sleep -Milliseconds 10
}
if (Test-Held) { if ((Get-Date) -lt $limit) { 'still held' } else { 'held to the limit' } }
else { 'let go early' }
# WM_CANCELMODE, which ends the hold.
$null = $user::PostMessage($window, 0x1F, 0, 0)
while ((Test-Held) -and (Get-Date) -lt $limit.AddSeconds(30)) { Start-Sleep -Milliseconds 10 }
)~";


// Starts the script above, and comes back once the window is held.
static platform::Program hold(Window& window, const Signal& signal) {
    std::string values = "$signal = '" + platform::spell(signal.file) + "'\n";
    auto program = script(window, values + holding);

    // Polled all the while, as a game would be, since a hold starts when the message is taken.
    std::optional<std::string> said;
    double deadline = platform::now() + hang;
    while (!said && platform::now() < deadline) {
        window.poll();
        said = program.line(0.01);
    }
    REQUIRE(said == "holding");
    return program;
}


TEST_CASE("a held title bar leaves poll alone" * doctest::skip(!Window::possible())) {
    auto window = open();
    window->poll();
    Signal signal;

    auto program = hold(*window, signal);
    for (int index = 0; index < 100; index++) {
        window->poll();
    }
    signal.give();

    CHECK(program.line(hang) == "still held");
    CHECK(program.wait(hang) == 0);
}


TEST_CASE("what happens during a hold is heard before it ends" *
          doctest::skip(!Window::possible())) {
    auto window = open();
    window->poll();
    Signal signal;

    auto program = hold(*window, signal);
    // 0x10 is WM_CLOSE, sent once the bar is held.
    run(*window, "$null = $user::PostMessage($window, 0x10, 0, 0)");
    until(*window, Input::Kind::close);
    signal.give();

    CHECK(program.line(hang) == "still held");
    CHECK(program.wait(hang) == 0);
}


TEST_CASE("a window closed during a hold doesn't wait for the person" *
          doctest::skip(!Window::possible())) {
    auto window = open();
    Signal signal;
    auto program = hold(*window, signal);
    auto gone = script(*window, R"~(
$limit = (Get-Date).AddSeconds(60)
'watching'
while ($user::IsWindow($window) -and (Get-Date) -lt $limit) { Start-Sleep -Milliseconds 10 }
if ($user::IsWindow($window)) { 'there' } else { 'gone' }
)~");
    REQUIRE(gone.line(hang) == "watching");

    window.reset();
    signal.give();

    CHECK(program.line(hang) == "still held");
    CHECK(gone.line(hang) == "gone");
}
