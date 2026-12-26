// A picture in a real window. PowerShell reads each window's own pixels with PrintWindow, which
// gives them whatever lies over the window and never anybody else's, and it resizes, minimises and
// closes windows from outside, as a person would.
#include "gpu.h"

#include "core/platform.h"
#include "render/device.h"
#include "render/renderer.h"
#include "window/window.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

using namespace orrery;
using namespace orrery::render;
using orrery::window::Input;
using orrery::window::Window;


namespace {

// Seconds that only a hang would reach. A script compiles its C# before it does anything.
constexpr double hang = 300;

const doctest::skip needsBoth(!gpu() || !screen());
const doctest::skip needsWindow(!screen());
const doctest::skip needsLayer(!gpu() || !screen() || !listening());


// What each script starts with, after it's been given $window.
const char* const prelude = R"~(
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type -Namespace Orrery -Name User -MemberDefinition @'
public struct Rect { public int left, top, right, bottom; }
public struct Point { public int x, y; }
[DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr context);
[DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr window, out Rect rect);
[DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr window, out Rect rect);
[DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr window, ref Point point);
[DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr window, IntPtr into,
    uint flags);
[DllImport("user32.dll")] public static extern bool PostMessage(IntPtr window, uint message,
    IntPtr first, IntPtr second);
[DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr window, int command);
[DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr window, IntPtr after,
    int x, int y, int width, int height, uint flags);
[DllImport("user32.dll")] public static extern bool IsWindow(IntPtr window);
[DllImport("user32.dll", CharSet = CharSet.Unicode)]
public static extern IntPtr FindWindow(IntPtr kind, string title);
[DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr window);
[DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
'@
$user = [Orrery.User]
# Or Windows would give this script sizes divided by the screen's scale.
$null = $user::SetProcessDpiAwarenessContext([IntPtr](-4))
$window = [IntPtr]$window
)~";


// Saves the inside of the window as a PNG at $file. 2 is PW_RENDERFULLCONTENT, without which a
// flip model swap chain isn't seen.
const char* const photograph = R"~(
$outer = New-Object Orrery.User+Rect
$inner = New-Object Orrery.User+Rect
$corner = New-Object Orrery.User+Point
$null = $user::GetWindowRect($window, [ref]$outer)
$null = $user::GetClientRect($window, [ref]$inner)
$null = $user::ClientToScreen($window, [ref]$corner)
$format = [Drawing.Imaging.PixelFormat]::Format24bppRgb
$whole = New-Object Drawing.Bitmap (($outer.right - $outer.left),
    ($outer.bottom - $outer.top), $format)
$graphics = [Drawing.Graphics]::FromImage($whole)
$context = $graphics.GetHdc()
if (-not $user::PrintWindow($window, $context, 2)) { throw 'PrintWindow failed' }
$graphics.ReleaseHdc($context)
$client = New-Object Drawing.Rectangle ($corner.x - $outer.left), ($corner.y - $outer.top),
    $inner.right, $inner.bottom
$whole.Clone($client, $format).Save($file, [Drawing.Imaging.ImageFormat]::Png)
)~";


// Says whether the window called $title comes to the front as it opens. It prints 'ready' first, as
// a script takes a second or more to start and the window shouldn't be up for that.
const char* const watching = R"~(
'ready'
$limit = (Get-Date).AddSeconds(60)
do {
    Start-Sleep -Milliseconds 10
    $window = $user::FindWindow([IntPtr]::Zero, $title)
} while (-not $user::IsWindowVisible($window) -and (Get-Date) -lt $limit)
if (-not $user::IsWindowVisible($window)) { 'never seen'; exit }
# The front can move a moment after the window shows.
$until = (Get-Date).AddMilliseconds(100)
do {
    # Nothing is in front on a locked screen, and that's no fault of the window's.
    $front = $user::GetForegroundWindow()
    if ($front -eq $window) { 'in front'; exit }
    Start-Sleep -Milliseconds 10
} while ((Get-Date) -lt $until)
'behind'
)~";


// Starts PowerShell on a script about a window.
platform::Program script(void* window, const std::string& body) {
    size_t size = 0;
    getenv_s(&size, nullptr, 0, "windir");
    std::string windows(size, '\0');
    getenv_s(&size, windows.data(), windows.size(), "windir");
    windows.pop_back();

    std::filesystem::path root(windows);
    auto powershell = root / "System32/WindowsPowerShell/v1.0/powershell.exe";
    auto number = std::to_string(reinterpret_cast<std::uintptr_t>(window));
    std::string whole = "$window = " + number + "\n" + prelude + body;

    auto program = platform::Program::start(powershell, {"-NoProfile", "-Command", whole});
    REQUIRE(program.ok());
    return std::move(program.value());
}


// Runs a script about a window to its end.
void run(void* window, const std::string& body) {
    auto program = script(window, body);

    std::string printed;
    while (auto line = program.line(hang)) {
        printed += *line + "\n";
    }

    INFO(printed);
    REQUIRE(program.wait(hang) == 0);
}


// Opens a window whose inside is this size.
std::unique_ptr<Window> open(int width, int height) {
    auto window = Window::open("Orrery test", width, height);
    REQUIRE(window.ok());
    return std::move(window.value());
}


// Waits until the window gives this as its width, which SDL's thread tells it.
void becomes(Window& window, int width) {
    double deadline = platform::now() + hang;
    while (window.width() != width && platform::now() < deadline) {
        window.wait(0.1);
    }

    REQUIRE(window.width() == width);
}


// Sets the inside of a window to this size, from outside.
void resize(Window& window, int width, int height) {
    std::string wanted = "$width = " + std::to_string(width) + "\n";
    wanted += "$height = " + std::to_string(height) + "\n";

    run(window.handle(), wanted + R"~(
$outer = New-Object Orrery.User+Rect
$inner = New-Object Orrery.User+Rect
$null = $user::GetWindowRect($window, [ref]$outer)
$null = $user::GetClientRect($window, [ref]$inner)
$width += $outer.right - $outer.left - $inner.right
$height += $outer.bottom - $outer.top - $inner.bottom
$null = $user::SetWindowPos($window, 0, 0, 0, $width, $height, 0x16)
)~");

    becomes(window, width);
}


// A renderer on a level with a red box right of the middle and above it, so that a picture that's
// flipped or shifted doesn't pass for the right one.
struct Stage {
    // Ahead of the renderer, so that it looks after the renderer has closed.
    Quiet quiet;
    Level level;
    Temporary folder{L"orrery show"};
    std::unique_ptr<Renderer> renderer;

    Stage() {
        level.box(level.red(), {{1, 0.5, -4}});
        auto made = opened(level);
        REQUIRE(made.ok());
        renderer = std::move(made.value());
        renderer->refresh(level.world);
        std::filesystem::create_directories(folder.path);
    }

    // An eye of this size with the box drawn in it.
    std::unique_ptr<Eye> drawn(int width, int height, Layer layer = Layer::colour) {
        auto eye = renderer->eye(width, height);
        REQUIRE(eye != nullptr);
        REQUIRE(renderer->draw(*eye, {}, {}, layer).ok());
        return eye;
    }

    // What an eye of this size would see.
    Picture capture(int width, int height, Layer layer = Layer::colour) {
        auto picture = renderer->capture({}, width, height, layer);
        REQUIRE(picture.ok());
        return picture.value();
    }

    // The inside of a window, as Windows has it.
    Picture seen(const Window& window) {
        auto file = folder.path / "window.png";
        std::filesystem::remove(file);
        run(window.handle(), "$file = '" + platform::spell(file) + "'\n" + photograph);

        auto bytes = slurp(file);
        std::span encoded(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size());
        auto picture = platform::decode(encoded);
        REQUIRE(picture.ok());
        return picture.value();
    }
};


// How many pixels of a window differ by more than 1 from the picture at its top left and the
// background elsewhere. Windows rounds a window's bottom corners off, so those 8 by 8 are left.
int wrong(const Picture& window, const Picture& picture) {
    int count = 0;
    for (int y = 0; y < window.height; y++) {
        for (int x = 0; x < window.width; x++) {
            bool low = y >= window.height - 8;
            if (low && (x < 8 || x >= window.width - 8)) {
                continue;
            }

            std::vector<int> want{13, 13, 15};
            if (x < picture.width && y < picture.height) {
                want = colour(picture, x, y);
            }

            auto got = colour(window, x, y);
            for (int channel = 0; channel < 3; channel++) {
                if (std::abs(got[channel] - want[channel]) > 1) {
                    count++;
                    break;
                }
            }
        }
    }

    return count;
}


// Shows the eye, and checks that the window then holds this picture.
void shows(Stage& stage, Window& window, Eye& eye, const Picture& picture) {
    REQUIRE(stage.renderer->show(window, eye).ok());

    auto seen = stage.seen(window);
    REQUIRE(seen.width == window.width());
    REQUIRE(seen.height == window.height());
    CHECK(wrong(seen, picture) == 0);
}

} // namespace


TEST_CASE("a test's window leaves the keyboard with whoever is typing" * needsWindow) {
    auto title = "Orrery front test " + std::to_string(platform::pid());
    auto watcher = script(nullptr, "$title = '" + title + "'\n" + watching);
    REQUIRE(watcher.line(hang) == "ready");

    auto window = Window::open(title, 330, 200);
    REQUIRE(window.ok());
    std::string said = watcher.line(hang).value_or("no answer");

    // Closed before anything is checked, in case it has the keyboard.
    window.value().reset();

    CHECK(said == "behind");
    CHECK(watcher.wait(hang) == 0);
}


TEST_CASE("a window shows what a capture shows" * needsBoth) {
    Stage stage;
    auto window = open(330, 200);
    auto eye = stage.drawn(330, 200);
    auto capture = stage.capture(330, 200);

    // The box is in the picture and off its middle, or this proves little.
    REQUIRE(colour(capture, 208, 78) == std::vector<int>{255, 0, 0});
    REQUIRE(colour(capture, 122, 122) == std::vector<int>{13, 13, 15});

    shows(stage, *window, *eye, capture);
}


TEST_CASE("a window made smaller is drawn at its new size the next frame" * needsBoth) {
    Stage stage;
    auto window = open(330, 200);
    auto eye = stage.drawn(330, 200);

    // Several frames, so that the card has used both buffers before they're made again.
    for (int frame = 0; frame < 4; frame++) {
        REQUIRE(stage.renderer->show(*window, *eye).ok());
    }

    resize(*window, 270, 150);
    auto smaller = stage.drawn(270, 150);

    shows(stage, *window, *smaller, stage.capture(270, 150));
}


// Growing is what shows that the buffers were made again, as a smaller window over the old ones
// looks no different.
TEST_CASE("a window made larger is drawn at its new size the next frame" * needsBoth) {
    Stage stage;
    auto window = open(270, 150);
    auto eye = stage.drawn(270, 150);
    REQUIRE(stage.renderer->show(*window, *eye).ok());

    resize(*window, 390, 230);
    auto larger = stage.drawn(390, 230);

    shows(stage, *window, *larger, stage.capture(390, 230));
}


TEST_CASE("a window of no size is shown nothing, and draws again when it has one" * needsBoth) {
    Stage stage;
    auto window = open(330, 200);
    auto eye = stage.drawn(330, 200);
    REQUIRE(stage.renderer->show(*window, *eye).ok());

    // 7 is SW_SHOWMINNOACTIVE and 4 is SW_SHOWNOACTIVATE, neither of which takes the keyboard.
    run(window->handle(), "$null = $user::ShowWindow($window, 7)");
    becomes(*window, 0);

    CHECK(stage.renderer->show(*window, *eye).ok());
    auto frame = begin(*stage.renderer, *window);
    REQUIRE_FALSE(frame.ok());
    CHECK(frame.error().code == "busy");

    run(window->handle(), "$null = $user::ShowWindow($window, 4)");
    becomes(*window, 330);

    shows(stage, *window, *eye, stage.capture(330, 200));
}


TEST_CASE("a window closed between draw and show is no error" * needsBoth) {
    Stage stage;
    auto window = open(330, 200);
    window->poll();
    auto eye = stage.drawn(330, 200);

    // 0x10 is WM_CLOSE, which is what pressing the X sends.
    run(window->handle(), "$null = $user::PostMessage($window, 0x10, 0, 0)");
    bool closed = false;
    double deadline = platform::now() + hang;
    while (!closed && platform::now() < deadline) {
        for (const Input& input : window->wait(1)) {
            closed = closed || input.kind == Input::Kind::close;
        }
    }
    REQUIRE(closed);

    CHECK(stage.renderer->show(*window, *eye).ok());
}


TEST_CASE("a window that's let go loses its swap chain at the next frame" * needsBoth) {
    Stage stage;
    auto eye = stage.drawn(330, 200);
    auto first = open(330, 200);
    REQUIRE(stage.renderer->show(*first, *eye).ok());
    CHECK(direct3d::chains() == 1);

    void* handle = first->handle();
    first.reset();
    // ~Window doesn't wait, so this does.
    run(handle, "while ($user::IsWindow($window)) { Start-Sleep -Milliseconds 10 }");

    auto second = open(330, 200);
    shows(stage, *second, *eye, stage.capture(330, 200));
    CHECK(direct3d::chains() == 1);
}


TEST_CASE("an eye can be drawn while a window's frame is open" * needsBoth) {
    Stage stage;
    auto window = open(330, 200);
    auto eye = stage.renderer->eye(330, 200);

    auto frame = begin(*stage.renderer, *window);
    REQUIRE(frame.ok());
    CHECK(frame.value().width == 330);
    CHECK(frame.value().height == 200);

    // The editor draws its eyes between the two, and nothing but the clear is in the frame here.
    REQUIRE(stage.renderer->draw(*eye, {}, {}, Layer::colour).ok());
    REQUIRE(present(*stage.renderer, *window).ok());

    CHECK(wrong(stage.seen(*window), {}) == 0);
}


TEST_CASE("a frame that was never begun can't be presented" * needsBoth) {
    Stage stage;
    auto window = open(330, 200);

    auto never = present(*stage.renderer, *window);
    REQUIRE_FALSE(never.ok());
    CHECK(never.error().code == "invalid");

    auto eye = stage.drawn(330, 200);
    REQUIRE(stage.renderer->show(*window, *eye).ok());
    auto again = present(*stage.renderer, *window);
    REQUIRE_FALSE(again.ok());
    CHECK(again.error().code == "invalid");
}


TEST_CASE("a second begin before present is refused" * needsBoth) {
    Stage stage;
    auto window = open(330, 200);
    REQUIRE(begin(*stage.renderer, *window).ok());

    auto again = begin(*stage.renderer, *window);
    REQUIRE_FALSE(again.ok());
    CHECK(again.error().code == "invalid");
    CHECK(again.error().path == "window");

    // The first frame is still there to be presented.
    CHECK(present(*stage.renderer, *window).ok());
}


TEST_CASE("two windows on one renderer each show their own eye" * needsBoth) {
    Stage stage;
    auto one = open(330, 200);
    auto other = open(270, 150);
    auto flat = stage.drawn(330, 200, Layer::colour);
    auto normals = stage.drawn(270, 150, Layer::normal);

    REQUIRE(stage.renderer->show(*one, *flat).ok());
    REQUIRE(stage.renderer->show(*other, *normals).ok());

    CHECK(wrong(stage.seen(*one), stage.capture(330, 200, Layer::colour)) == 0);
    CHECK(wrong(stage.seen(*other), stage.capture(270, 150, Layer::normal)) == 0);
}


TEST_CASE("an eye smaller than its window is at the top left, unstretched" * needsBoth) {
    Stage stage;
    auto window = open(330, 200);
    auto eye = stage.drawn(250, 130);

    shows(stage, *window, *eye, stage.capture(250, 130));
}


TEST_CASE("an eye larger than its window is cut to fit" * needsBoth) {
    Stage stage;
    auto window = open(270, 150);
    auto eye = stage.drawn(330, 200);

    shows(stage, *window, *eye, stage.capture(330, 200));
}


// Where the driver doesn't wait for the screen, this is all that holds a loop back.
TEST_CASE("each show has a slot one period after the last") {
    // Halves and quarters, which a double holds exactly.
    CHECK(direct3d::slot(8, 0.5, 8.25) == 8.5);

    // One that comes late by less than a period doesn't put off the ones after it.
    CHECK(direct3d::slot(8, 0.5, 8.75) == 8.5);
}


TEST_CASE("a loop that stalls makes up one show and no more") {
    double late = direct3d::slot(8, 0.5, 20);
    CHECK(late == 19.5);
    CHECK(direct3d::slot(late, 0.5, 20) == 20);
    CHECK(direct3d::slot(20, 0.5, 20) == 20.5);
}


TEST_CASE("twenty windows shown and closed leave no message from the debug layer" * needsLayer) {
    Stage stage;
    auto eye = stage.drawn(330, 200);

    for (int index = 0; index < 20; index++) {
        auto window = open(330, 200);
        CHECK(stage.renderer->show(*window, *eye).ok());
    }
}


// Scaffolding, for a person to look at the sample room in a window until job 28's runner does it.
// It's skipped, so that no run opens it by itself. gpuTests.exe opens it when it's given --no-skip
// and this case's name as --test-case.
TEST_CASE("the sample room stays in a window until it's closed" * doctest::skip()) {
    // Seconds between looks at a minimised window, which show doesn't wait for.
    constexpr double pause = 0.1;
    // The fewest pixels an eye's side can have. A window smaller than this shows part of one.
    constexpr int smallest = 16;

    Quiet quiet;
    Level level(repository() / "samples/room");
    Id camera = level.load();
    auto looking = view(level.world, camera);
    REQUIRE(looking.ok());

    // The window is opened first, so that the renderer and what it holds of it go before it does.
    auto window = open(1280, 720);
    auto renderer = opened(level);
    REQUIRE(renderer.ok());
    renderer.value()->refresh(level.world);

    std::unique_ptr<Eye> eye;
    int width = 0, height = 0; // of the window the eye was made for
    bool closed = false;
    while (!closed) {
        bool minimised = window->width() < 1 || window->height() < 1;
        for (const Input& input : minimised ? window->wait(pause) : window->poll()) {
            closed = closed || input.kind == Input::Kind::close;
        }

        // Asked again, as it can have been minimised or brought back since.
        if (closed || window->width() < 1 || window->height() < 1) {
            continue;
        }

        // A new eye for a new size, so that the view has the window's aspect.
        if (!eye || width != window->width() || height != window->height()) {
            width = window->width();
            height = window->height();
            eye = renderer.value()->eye(std::max(width, smallest), std::max(height, smallest));
            REQUIRE(eye != nullptr);
            REQUIRE(renderer.value()->draw(*eye, looking.value(), {}, Layer::normal).ok());
        }

        REQUIRE(renderer.value()->show(*window, *eye).ok());
    }
}
