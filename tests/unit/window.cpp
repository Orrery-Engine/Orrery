// Opening a window and hearing what happens to it. PowerShell plays the part of whoever else is at
// the machine, and closes, resizes and holds the windows from outside. It posts its keys and clicks
// to our own window, as anything that types for real would type into whatever is in front.
//
// Keys and text reach only the window in front, so those cases take the keyboard. They run on
// GitHub, or where ORRERY_TAKE_KEYBOARD is 1.

#include "window/window.h"
#include "core/platform.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace platform = orrery::platform;
namespace files = std::filesystem;
using orrery::window::Input;
using orrery::window::Window;

// Seconds that only a hang would reach. A script compiles its C# before it does anything, and that
// has taken over 20 seconds while other worktrees were building.
constexpr double hang = 300;

// Seconds a script holds a title bar when nobody tells it to let go. A second script may have to
// start during the hold on a busy day. It's under hang, so that the script gives up first.
constexpr int grip = 240;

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
[DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr window, uint message,
    IntPtr first, IntPtr second);
[DllImport("user32.dll")] public static extern bool AttachThreadInput(uint from, uint to, bool on);
[DllImport("user32.dll")] public static extern bool SetKeyboardState(byte[] keys);
[DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();
[DllImport("kernel32.dll")] public static extern IntPtr OpenThread(uint access, bool inherit,
    uint thread);
[DllImport("kernel32.dll")] public static extern uint SuspendThread(IntPtr thread);
[DllImport("kernel32.dll")] public static extern uint ResumeThread(IntPtr thread);
[DllImport("kernel32.dll")] public static extern IntPtr GlobalAlloc(uint flags, UIntPtr size);
[DllImport("kernel32.dll")] public static extern IntPtr GlobalLock(IntPtr memory);
[DllImport("kernel32.dll")] public static extern bool GlobalUnlock(IntPtr memory);
'@
$user = [Orrery.User]
# Or Windows would give this script sizes divided by the screen's scale.
$null = $user::SetProcessDpiAwarenessContext([IntPtr](-4))
$window = [IntPtr]$window
)~";


// An environment variable, and nothing when it isn't set.
static std::string variable(const char* name) {
    size_t size = 0;
    getenv_s(&size, nullptr, 0, name);
    if (!size) {
        return "";
    }

    std::string value(size, '\0');
    getenv_s(&size, value.data(), value.size(), name);
    value.pop_back();
    return value;
}


// Whether a case may take the keyboard from whoever is at the machine.
static bool keyboard() {
    if (variable("GITHUB_ACTIONS") == "true") {
        return true;
    }

    return variable("ORRERY_TAKE_KEYBOARD") == "1";
}


// What a case is left out for: a machine that can't open a window, or a keyboard it may not take.
static const doctest::skip needsWindow(!Window::possible());
static const doctest::skip needsFront(!Window::possible() || !keyboard());

// The clipboard may hold somebody's password, so its case runs only on GitHub's machines. Never set
// GITHUB_ACTIONS to run it anywhere else.
static const doctest::skip needsGitHub(!Window::possible() || variable("GITHUB_ACTIONS") != "true");


// Starts PowerShell on a script about a window.
static platform::Program script(const Window& window, const std::string& body) {
    files::path windows = variable("windir");
    auto powershell = windows / "System32/WindowsPowerShell/v1.0/powershell.exe";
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
    auto same = [&](const Input& input) { return input.kind == kind; };

    return static_cast<int>(std::count_if(inputs.begin(), inputs.end(), same));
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


TEST_CASE("a window opened 640 by 360 is that many pixels" * needsWindow) {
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


TEST_CASE("closing a window gives one close" * needsWindow) {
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


// Keeps the window's thread busy, then sends it a few messages that say nothing and a close. 0x7E
// is WM_DISPLAYCHANGE, which SDL answers by listing the screens again. That's slow, and it makes no
// event when they're as they were.
static const char* const busy = R"~(
foreach ($each in 1..300) { $null = $user::PostMessage($window, 0x7E, 0, 0) }
Start-Sleep -Milliseconds 50
foreach ($each in 1..8) { $null = $user::PostMessage($window, 0, 0, 0) }
$null = $user::PostMessage($window, 0x10, 0, 0)
)~";


TEST_CASE("a close sent while the window is busy is heard" * needsWindow) {
    auto window = open();
    window->poll();

    run(*window, busy);

    CHECK(count(until(*window, Input::Kind::close), Input::Kind::close) == 1);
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


TEST_CASE("a window made smaller gives its new size" * needsWindow) {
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


TEST_CASE("a minimised window is 0 by 0 until it comes back" * needsWindow) {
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


// The inputs of one kind, in the order they came.
static std::vector<Input> only(const std::vector<Input>& inputs, Input::Kind kind) {
    std::vector<Input> found;
    for (const Input& input : inputs) {
        if (input.kind == kind) {
            found.push_back(input);
        }
    }

    return found;
}


// Brings a window to the front. Windows lets a program do that only at some moments, and sharing
// the input of whoever is in front now, then coming back from minimised, is what asks hardest.
static const char* const forward = R"~(
$other = $user::GetWindowThreadProcessId($user::GetForegroundWindow(), 0)
$me = $user::GetCurrentThreadId()
$null = $user::AttachThreadInput($me, $other, $true)
$null = $user::ShowWindow($window, 6)
$null = $user::ShowWindow($window, 9)
$null = $user::SetForegroundWindow($window)
$null = $user::AttachThreadInput($me, $other, $false)
$user::GetForegroundWindow() -eq $window
)~";


// Brings a window forward, and fails the case when Windows refuses.
static void front(Window& window) {
    REQUIRE(run(window, forward) == "True");

    auto heard = only(until(window, Input::Kind::front), Input::Kind::front);
    REQUIRE(heard.back().down);
}


TEST_CASE("a window gives front when it comes forward and when it goes back" * needsFront) {
    auto first = open();
    auto second = open();
    first->poll();
    second->poll();

    front(*first);
    front(*second);

    auto went = only(until(*first, Input::Kind::front), Input::Kind::front);
    CHECK_FALSE(went.back().down);
}


// A file whose arrival tells a script to go on.
struct Signal {
    // The process ID keeps two worktrees testing at once out of each other's way.
    std::string name = "orrery window " + std::to_string(platform::pid());
    files::path file = files::temp_directory_path() / name;

    Signal() { files::remove(file); }
    ~Signal() {
        std::error_code ignored;
        files::remove(file, ignored);
    }
    void give() const { std::ofstream{file}; }
};


// The next line a script prints, so that a failed check shows what the script said.
static std::string answer(platform::Program& program) { return program.line(hang).value_or("nothing"); }


// What a script posting input starts with. The window's thread is stopped while the messages are
// posted, so that all of them are waiting when it looks. Otherwise Windows can say between two of
// them that the real mouse isn't over the window, which moves SDL's idea of where it is.
//
// SDL takes messages a round at a time, and at the end of a round it lets go of shift unless Windows
// says shift is down. A posted key changes nothing Windows says, and a round can end between any two
// of ours. So the script shares the window thread's input and says that left shift is down. Windows
// forgets that when the two part, so the script stays until the window has heard everything.
static const char* const posting = R"~(
function Send($message, $first, $second) {
    $null = $user::PostMessageW($window, $message, [IntPtr]$first, [IntPtr]$second)
}
function At($x, $y) { (($y -band 0xFFFF) -shl 16) -bor ($x -band 0xFFFF) }
function Press($code, $scan) { Send 0x100 $code (1 -bor ($scan -shl 16)) }
function Release($code, $scan) { Send 0x101 $code (0xC0000001 -bor ($scan -shl 16)) }
$thread = $user::GetWindowThreadProcessId($window, 0)
$stopped = $user::OpenThread(2, $false, $thread)
$null = $user::SuspendThread($stopped)
try {
if (-not $user::AttachThreadInput($user::GetCurrentThreadId(), $thread, $true)) { throw 'apart' }
$keys = New-Object byte[] 256
$keys[0xA0] = 0x80
if (-not $user::SetKeyboardState($keys)) { throw 'shift not set' }
)~";


// Posts what the script says and then a close, and gives back all the window said up to the close.
static std::vector<Input> post(Window& window, const std::string& messages) {
    Signal heard;
    std::string signal = "$signal = '" + platform::spell(heard.file) + "'\n";
    auto program = script(window, signal + posting + messages + R"~(
Send 0x10 0 0
} finally {
    $null = $user::ResumeThread($stopped)
}
'posted'
while (-not (Test-Path -LiteralPath $signal)) { Start-Sleep -Milliseconds 10 }
)~");
    REQUIRE(answer(program) == "posted");

    auto inputs = until(window, Input::Kind::close);
    heard.give();
    REQUIRE(program.wait(hang) == 0);
    return inputs;
}


TEST_CASE("a moved and clicked mouse says where, which button and how many clicks" * needsWindow) {
    auto window = open();
    window->poll();

    // Two left clicks, a middle one, a right one and a side button, which has no number.
    auto heard = post(*window, R"~(
Send 0x200 0 (At 100 50)
foreach ($each in 1, 2) {
    Send 0x201 1 (At 100 50)
    Send 0x202 0 (At 100 50)
}
Send 0x207 0x10 (At 100 50)
Send 0x208 0 (At 100 50)
Send 0x204 2 (At 100 50)
Send 0x205 0 (At 100 50)
Send 0x20B 0x10020 (At 100 50)
Send 0x20C 0x10000 (At 100 50)
)~");

    // Any of them, as the real mouse gives one of its own when the window opens under it.
    auto pointers = only(heard, Input::Kind::pointer);
    auto posted = [](const Input& pointer) { return pointer.x == 100 && pointer.y == 50; };
    CHECK(std::any_of(pointers.begin(), pointers.end(), posted));

    auto buttons = only(heard, Input::Kind::button);
    REQUIRE(buttons.size() == 8);
    CHECK(buttons[0].button == 1);
    CHECK(buttons[0].down);
    CHECK(buttons[0].clicks == 1);
    CHECK(buttons[0].x == 100);
    CHECK(buttons[0].y == 50);
    CHECK_FALSE(buttons[1].down);
    CHECK(buttons[2].clicks == 2);
    CHECK(buttons[4].button == 2);
    CHECK(buttons[6].button == 3);
}


TEST_CASE("a pointer held down is followed past the left edge" * needsWindow) {
    auto window = open();
    window->poll();

    auto heard = post(*window, R"~(
Send 0x200 0 (At 100 50)
Send 0x201 1 (At 100 50)
Send 0x200 1 (At -20 50)
Send 0x202 0 (At -20 50)
)~");

    auto pointers = only(heard, Input::Kind::pointer);
    auto outside = [](const Input& pointer) { return pointer.x == -20; };
    CHECK(std::any_of(pointers.begin(), pointers.end(), outside));
}


TEST_CASE("a wheel gives parts of a notch, over 0 away from the person" * needsWindow) {
    auto window = open();
    window->poll();

    // Half a notch away, two towards, and one sideways, which is left out.
    auto heard = post(*window, R"~(
Send 0x200 0 (At 100 50)
Send 0x20A (60 -shl 16) 0
Send 0x20A (-240 -shl 16) 0
Send 0x20E (120 -shl 16) 0
)~");

    auto wheels = only(heard, Input::Kind::wheel);
    REQUIRE(wheels.size() == 2);
    CHECK(wheels[0].notches == 0.5);
    CHECK(wheels[0].x == 100);
    CHECK(wheels[0].y == 50);
    CHECK(wheels[1].notches == -2);
}


TEST_CASE("a wheel and a click say which of ctrl, shift and alt are held" * needsWindow) {
    auto window = open();
    window->poll();

    auto heard = post(*window, R"~(
Send 0x200 0 (At 100 50)
Press 0x11 0x1D
Send 0x104 0x12 (1 -bor (0x38 -shl 16))
Press 0x10 0x2A
Send 0x20A (120 -shl 16) 0
Release 0x10 0x2A
Send 0x201 1 (At 100 50)
Send 0x202 0 (At 100 50)
Release 0x11 0x1D
Send 0x105 0x12 (0xC0000001 -bor (0x38 -shl 16))
)~");

    auto wheels = only(heard, Input::Kind::wheel);
    REQUIRE(wheels.size() == 1);
    CHECK(wheels[0].ctrl);
    CHECK(wheels[0].shift);
    CHECK(wheels[0].alt);

    auto buttons = only(heard, Input::Kind::button);
    REQUIRE(buttons.size() == 2);
    CHECK(buttons[0].ctrl);
    CHECK_FALSE(buttons[0].shift);
    CHECK(buttons[0].alt);
}


// A file in the temp folder, gone when the case is.
struct Dropped {
    // UTF-8, with an accent in it.
    std::string name = "orrery dr\xC3\xB6p " + std::to_string(platform::pid());
    files::path file = files::temp_directory_path() / std::u8string(name.begin(), name.end());

    Dropped() { std::ofstream{file}; }
    ~Dropped() {
        std::error_code ignored;
        files::remove(file, ignored);
    }
};


TEST_CASE("a dropped file gives its path" * needsWindow) {
    auto window = open();
    window->poll();
    Dropped dropped;
    std::string path = platform::spell(dropped.file);

    // The block Explorer hands over: where the names start, a point and two flags, the last saying
    // the names are wide. Not through post(), as Windows copies the block by sending to the
    // window's thread, which would wait on a stopped one for ever.
    run(*window, "$path = '" + path + "'\n" + R"~(
$bytes = [byte[]]([BitConverter]::GetBytes(20) + (New-Object byte[] 12) +
    [BitConverter]::GetBytes(1) + [Text.Encoding]::Unicode.GetBytes($path + "`0`0"))
$memory = $user::GlobalAlloc(0x42, [UIntPtr][uint32]$bytes.Length)
[Runtime.InteropServices.Marshal]::Copy($bytes, 0, $user::GlobalLock($memory), $bytes.Length)
$null = $user::GlobalUnlock($memory)
$null = $user::PostMessageW($window, 0x233, $memory, [IntPtr]::Zero)
$null = $user::PostMessageW($window, 0x10, [IntPtr]::Zero, [IntPtr]::Zero)
)~");
    auto heard = until(*window, Input::Kind::close);

    auto drops = only(heard, Input::Kind::drop);
    REQUIRE(drops.size() == 1);
    // A bool, so that a failure prints no path.
    bool same = drops[0].name == path;
    CHECK(same);
}


TEST_CASE("a key gives its name, whether it went down and whether it's repeating" * needsFront) {
    auto window = open();
    front(*window);

    auto heard = post(*window, R"~(
Press 0x4B 0x25
Press 0x4B 0x25
Release 0x4B 0x25
Press 0x1B 0x01
Release 0x1B 0x01
Press 0x25 0x14B
Release 0x25 0x14B
)~");

    auto keys = only(heard, Input::Kind::key);
    REQUIRE(keys.size() == 7);
    CHECK(keys[0].name == "K");
    CHECK(keys[0].down);
    CHECK_FALSE(keys[0].again);
    CHECK(keys[1].again);
    CHECK_FALSE(keys[2].down);
    CHECK(keys[3].name == "Escape");
    CHECK(keys[5].name == "Left");
}


TEST_CASE("Ctrl+Shift+Z arrives as Z with both held" * needsFront) {
    auto window = open();
    front(*window);

    auto heard = post(*window, R"~(
Press 0x11 0x1D
Press 0x10 0x2A
Press 0x5A 0x2C
Release 0x5A 0x2C
Release 0x10 0x2A
Release 0x11 0x1D
)~");

    auto keys = only(heard, Input::Kind::key);
    REQUIRE(keys.size() == 6);
    CHECK(keys[2].name == "Z");
    CHECK(keys[2].ctrl);
    CHECK(keys[2].shift);
    CHECK_FALSE(keys[2].alt);
}


TEST_CASE("a key held while the window loses the front is let go" * needsFront) {
    auto first = open();
    auto second = open();
    front(*first);
    post(*first, "Press 0x4B 0x25");

    front(*second);

    auto keys = only(until(*first, Input::Kind::key), Input::Kind::key);
    CHECK(keys.front().name == "K");
    CHECK_FALSE(keys.front().down);
}


TEST_CASE("typed text arrives as UTF-8, an emoji in one piece" * needsFront) {
    auto window = open();
    front(*window);

    // An e with an accent, then the two halves Windows sends a smiling face in.
    auto heard = post(*window, R"~(
Send 0x102 0xE9 1
Send 0x102 0xD83D 1
Send 0x102 0xDE00 1
)~");

    auto texts = only(heard, Input::Kind::text);
    REQUIRE(texts.size() == 2);
    CHECK(texts[0].name == "\xC3\xA9");
    CHECK(texts[1].name == "\xF0\x9F\x98\x80");
}


TEST_CASE("a copied line is pasted back as it was" * needsGitHub) {
    auto window = open();
    const std::string line = "caf\xC3\xA9 \xF0\x9F\x98\x80";

    window->copy(line);

    // A bool, so that a failure prints neither text.
    bool same = window->pasted() == line;
    CHECK(same);
}


TEST_CASE("waiting on a quiet window returns nothing" * needsWindow) {
    auto window = open();

    // A window that opens under the real mouse hears of it, so it isn't quiet straight away.
    bool still = false;
    double deadline = platform::now() + hang;
    while (!still && platform::now() < deadline) {
        still = window->wait(0.05).empty();
    }

    CHECK(still);
    CHECK(window->wait(-1).empty());
}


TEST_CASE("an input wakes a wait that has no end" * needsWindow) {
    auto window = open();
    window->poll();
    auto program = script(*window, "$null = $user::PostMessage($window, 0x10, 0, 0)");

    // The real mouse can wake it first, when the window opens under it.
    int closes = 0;
    while (!closes) {
        closes = count(window->wait(std::numeric_limits<double>::infinity()), Input::Kind::close);
    }

    CHECK(closes == 1);
    CHECK(program.wait(hang) == 0);
}


TEST_CASE("each of two windows hears only what happened to it" * needsWindow) {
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


TEST_CASE("a hundred windows opened and closed leave the process no bigger" * needsWindow) {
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
$limit = (Get-Date).AddSeconds($grip)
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
    values += "$grip = " + std::to_string(grip) + "\n";
    auto program = script(window, values + holding);

    // Polled all the while, as a game would be, since a hold starts when the message is taken.
    std::optional<std::string> said;
    double deadline = platform::now() + hang;
    while (!said && platform::now() < deadline) {
        window.poll();
        said = program.line(0.01);
    }
    REQUIRE(said.value_or("nothing") == "holding");
    return program;
}


// Waits until no other run on the machine is holding a title bar, and gives back the turn. They
// share one desktop, where a hold that starts in one program ends a hold already going in another.
static platform::Lock turn() {
    // No process ID, as every run has to find the same file.
    files::path file = files::temp_directory_path() / "orrery title bar";
    double deadline = platform::now() + hang;

    auto taken = platform::lock(file);
    if (!taken.ok()) {
        MESSAGE("Waiting for another run to let go of its title bar.");
    }

    while (!taken.ok() && platform::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        taken = platform::lock(file);
    }

    REQUIRE(taken.ok());
    return std::move(taken.value());
}


TEST_CASE("a held title bar leaves poll alone" * needsWindow) {
    auto held = turn();
    auto window = open();
    window->poll();
    Signal signal;

    auto program = hold(*window, signal);
    for (int index = 0; index < 100; index++) {
        window->poll();
    }
    signal.give();

    CHECK(answer(program) == "still held");
    CHECK(program.wait(hang) == 0);
}


TEST_CASE("what happens during a hold is heard before it ends" * needsWindow) {
    auto held = turn();
    auto window = open();
    window->poll();
    Signal signal;

    auto program = hold(*window, signal);
    // 0x10 is WM_CLOSE, sent once the bar is held.
    run(*window, "$null = $user::PostMessage($window, 0x10, 0, 0)");
    until(*window, Input::Kind::close);
    signal.give();

    CHECK(answer(program) == "still held");
    CHECK(program.wait(hang) == 0);
}


TEST_CASE("a window closed during a hold doesn't wait for the person" * needsWindow) {
    auto held = turn();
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

    CHECK(answer(program) == "still held");
    CHECK(gone.line(hang) == "gone");
}
