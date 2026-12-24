// Draws the inspector beside a picture of the room, and the command box over both, to find out whether Dear ImGui can carry the
// approved look.
//   check [--size 1920x1080] [--scale 1.5] [--text plain|loader|shaped] [--light] [--open] [--no-blur] [--shot file.png]
// Ctrl+K opens and shuts the command box, Escape shuts it, and Ctrl+L goes between dark and light. --light and --open start that
// way. With --shot it saves a picture of its window and exits.
#include "inspector.h"
#include "look.h"
#include "palette.h"
#include "pool.h"
#include "text.h"
#include "view.h"
#include "window.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>
#include <stdexcept>
#include <string>

// The height of the page's top bar. It's left empty here, so everything under it stands where it does on the page.
static constexpr float bar = 44;

struct Options {
    SIZE size{1920, 1080};
    float scale = 0;
    Way way = Way::shaped;
    bool light = false, open = false, blur = true;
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
        std::string value = ++index < count ? words[index] : "";
        if (name == "--size" && sscanf_s(value.c_str(), "%ldx%ld", &options.size.cx, &options.size.cy) == 2 && options.size.cx > 0 && options.size.cy > 0) continue;
        if (name == "--scale" && (options.scale = std::strtof(value.c_str(), nullptr)) >= 0.5f && options.scale <= 4) continue;
        if (name == "--shot" && !value.empty()) {
            options.shot = std::filesystem::path(value).wstring();
            continue;
        }
        if (name == "--text" && (value == "plain" || value == "loader" || value == "shaped")) {
            options.way = value == "plain" ? Way::plain : value == "loader" ? Way::loader : Way::shaped;
            continue;
        }
        throw std::runtime_error("I don't understand " + name + " " + value + ". Try --size 1920x1080, --scale 1.5, --text plain, loader or shaped, --light, --open, --no-blur, --shot file.png.");
    }
    return options;
}

static void run(const Options& options) {
    Window window(options.size, options.scale, options.shot.empty());
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    ImGui_ImplWin32_Init(window.handle);
    ImGui_ImplDX11_Init(window.device.Get(), window.context.Get());
    shadow::load(window.device.Get());
    pool::load(window.device.Get());
    glass::load(window.device.Get());
    auto room = picture::read(window.device.Get(), std::filesystem::path(ROOM).wstring());

    float loaded = 0;
    const Look* worn = nullptr;
    bool light = options.light, open = options.open;
    Lamp lamp;
    auto frame = [&] {
        const Look& look = light ? look::day : look::dark;
        if (loaded != window.scale || worn != &look) {
            text::load(options.way, loaded = window.scale, look.strong);
            window.dress(light);
            worn = &look;
        }
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        // One window of Dear ImGui's over the whole of ours, showing nothing of its own.
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
        ImGui::Begin("frame", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
        Pen pen{ImGui::GetWindowDrawList(), window.scale, look};
        float wide = io.DisplaySize.x / pen.scale, tall = io.DisplaySize.y / pen.scale;
        float column = wide - look::gap - inspector::width;
        view::draw(pen, {look::gap, bar, column - 2 * look::gap, tall - bar - look::gap}, room);
        inspector::draw(pen, column, bar, lamp);
        if (open) palette::draw(pen, wide, tall, room, options.blur);
        ImGui::End();
        ImGui::PopStyleVar(2);

        // What a key changes shows in the next frame, which the same press has already asked for.
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_K)) open = !open;
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) open = false;
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_L)) light = !light;

        ImGui::Render();
        auto backdrop = ImGui::ColorConvertU32ToFloat4(look.backdrop);
        window.clear(&backdrop.x);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    };

    if (options.shot.empty()) {
        window.run([&] {
            frame();
            window.present();
        });
    } else {
        frame();
        picture::write(window.device.Get(), window.pixels().Get(), options.shot);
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
