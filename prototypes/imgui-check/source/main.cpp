// Draws the inspector beside a picture of the room, and the command box over both, to find out whether Dear ImGui can carry the
// approved look.
//   check [--size 1920x1080] [--scale 1.5] [--text plain|loader|shaped] [--light] [--open] [--no-blur] [--movement on|off]
//         [--script "point 1700 187, press"] [--shot file.png] [--count] [--glow] [--time drawn|blurred|opening]
// Ctrl+K opens and shuts the command box, Ctrl+L goes between dark and light, and O has Otis set the Lamp to 880. --light and --open
// start that way. With --script it uses itself as script.h says, prints what came of it and exits, and with --shot it saves a picture of
// its window and exits. --count prints how many frames each second took, for seconds that had any. --glow lights the inspector's edge as
// brightly as the page lights the scene list's. --time draws frame after frame, prints what they cost as timing.h says and exits: `drawn`
// is the window as it is, `blurred` blurs the glass again every frame, and `opening` opens and shuts the command box over and over and
// counts the frames on the way open.
#include "glass.h"
#include "inspector.h"
#include "look.h"
#include "motion.h"
#include "palette.h"
#include "pool.h"
#include "quiet.h"
#include "script.h"
#include "surface.h"
#include "text.h"
#include "timing.h"
#include "typing.h"
#include "view.h"
#include "window.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>
#include <imgui_internal.h>
#include <stdexcept>
#include <string>

// The height of the page's top bar. It's left empty here, so everything under it stands where it does on the page.
static constexpr float bar = 44;

struct Options {
    SIZE size{1920, 1080};
    float scale = 0;
    Way way = Way::shaped;
    bool light = false, open = false, blur = true, count = false, glow = false;
    Movement movement = Movement::system;
    Timed time = Timed::nothing;
    std::string script;
    std::wstring shot;
};

static Options read(int count, char** words) {
    Options options;
    for (int index = 1; index < count; index++) {
        std::string name = words[index];
        if (name == "--light" || name == "--open" || name == "--no-blur") {
            (name == "--light" ? options.light : name == "--open" ? options.open : options.blur) = name != "--no-blur";
            continue;
        }
        if (name == "--count" || name == "--glow") {
            (name == "--count" ? options.count : options.glow) = true;
            continue;
        }
        std::string value = ++index < count ? words[index] : "";
        if (name == "--size" && sscanf_s(value.c_str(), "%ldx%ld", &options.size.cx, &options.size.cy) == 2 && options.size.cx > 0 && options.size.cy > 0) continue;
        if (name == "--scale" && (options.scale = std::strtof(value.c_str(), nullptr)) >= 0.5f && options.scale <= 4) continue;
        if (name == "--shot" && !value.empty()) {
            options.shot = std::filesystem::path(value).wstring();
            continue;
        }
        if (name == "--script" && !value.empty()) {
            options.script = value;
            continue;
        }
        if (name == "--movement" && (value == "on" || value == "off")) {
            options.movement = value == "on" ? Movement::on : Movement::off;
            continue;
        }
        if (name == "--time" && (value == "drawn" || value == "blurred" || value == "opening")) {
            options.time = value == "drawn" ? Timed::drawn : value == "blurred" ? Timed::blurred : Timed::opening;
            continue;
        }
        if (name == "--text" && (value == "plain" || value == "loader" || value == "shaped")) {
            options.way = value == "plain" ? Way::plain : value == "loader" ? Way::loader : Way::shaped;
            continue;
        }
        throw std::runtime_error("I don't understand " + name + " " + value + ". Try --size 1920x1080, --scale 1.5, --text plain, loader or shaped, --light, --open, --no-blur, --movement on or off, --script \"key Ctrl+K, wait 80\", --shot file.png, --count, --glow, --time drawn, blurred or opening.");
    }
    return options;
}

static void run(const Options& options) {
    bool shown = options.shot.empty() && options.script.empty();
    Window window(options.size, options.scale, shown);
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    ImGui_ImplWin32_Init(window.handle);
    ImGui_ImplDX11_Init(window.device.Get(), window.context.Get());
    shadow::load(window.device.Get());
    pool::load(window.device.Get());
    surface::load(window.device.Get(), options.glow);
    glass::load(window.device.Get());
    timing::load(window.device.Get());
    auto room = picture::read(window.device.Get(), std::filesystem::path(ROOM).wstring());

    float loaded = 0;
    const Look* worn = nullptr;
    bool light = options.light;
    auto movement = options.movement;
    if (options.open) palette::begin("la");
    Lamp lamp;
    // `step` is how long it is since the last frame, for a script. The window's own clock says so otherwise.
    auto frame = [&](double now, double step = 0) {
        const Look& look = light ? look::day : look::dark;
        if (loaded != window.scale || worn != &look) {
            text::load(options.way, loaded = window.scale, look.strong);
            window.dress(light);
            worn = &look;
        }
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        if (step) io.DeltaTime = float(step);
        typing::begin();
        motion::begin(now, movement == Movement::off || (movement == Movement::system && quiet::asked()));

        // Dear ImGui spreads quick keys over several frames, and the window can't sleep while some are left.
        if (ImGui::GetCurrentContext()->InputEventsQueue.Size) motion::busy();

        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_K) && !io.MouseDown[0]) palette::toggle();
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_L)) light = !light;
        if (ImGui::IsKeyChordPressed(ImGuiKey_O) && !palette::open() && !ImGui::IsAnyItemActive()) inspector::arrive(lamp, 880);

        // One window of Dear ImGui's over the whole of ours, showing nothing of its own.
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
        ImGui::Begin("frame", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBringToFrontOnFocus);
        Pen pen{ImGui::GetWindowDrawList(), window.scale, look};
        float wide = io.DisplaySize.x / pen.scale, tall = io.DisplaySize.y / pen.scale;
        float column = wide - look::gap - inspector::width;
        ImGui::BeginDisabled(palette::open());
        view::draw(pen, {look::gap, bar, column - 2 * look::gap, tall - bar - look::gap}, room);
        inspector::draw(pen, column, bar, lamp);
        quiet::draw(pen, wide, tall, movement);
        palette::pill(pen, wide);
        ImGui::EndDisabled();
        palette::draw(pen, wide, tall, room, options.blur);
        ImGui::End();
        ImGui::PopStyleVar(2);

        ImGui::Render();
        auto backdrop = ImGui::ColorConvertU32ToFloat4(look.backdrop);
        window.clear(&backdrop.x);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    };

    if (shown) {
        using Clock = std::chrono::steady_clock;
        auto start = Clock::now();
        long long second = 0;
        int frames = 0;
        window.run([&] {
            double now = std::chrono::duration<double>(Clock::now() - start).count();
            if (options.count && second != static_cast<long long>(now)) {
                std::printf("%lld %d\n", second, frames);
                std::fflush(stdout);
                second = static_cast<long long>(now);
                frames = 0;
            }
            frames++;
            if (options.time == Timed::nothing) {
                frame(now);
                window.present();
                return motion::rest();
            }
            // Timed, it draws again at once whether or not anything moved.
            if (options.time == Timed::blurred) glass::forget();
            if (options.time == Timed::opening && motion::rest() > 0) palette::toggle();
            timing::begin();
            frame(now);
            bool counted = options.time != Timed::opening || (palette::open() && motion::rest() == 0);
            if (timing::end(counted)) PostQuitMessage(0);
            window.present();
            return 0.0;
        });
        timing::report();
    } else {
        double now = 0;
        script::run(options.script, window.scale, [&](double step) { frame(now += step, step); });
        if (!options.shot.empty()) picture::write(window.device.Get(), window.pixels().Get(), options.shot);
        if (!options.script.empty()) {
            auto three = [](const float* axis) { return std::format("{:g} {:g} {:g}", axis[0], axis[1], axis[2]); };
            auto said = std::format("position {}, rotation {}, scale {:g}, kind {}, lumens {:g}, box {}, typing {}, rest {:g}\n", three(lamp.position), three(lamp.rotation), lamp.scale, lamp.kind, lamp.lumens, palette::open() ? "open" : "shut", typing::shown(), motion::rest());
            std::fputs(said.c_str(), stdout);
        }
    }
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
}

int main(int count, char** words) {
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
    try {
        run(read(count, words));
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
