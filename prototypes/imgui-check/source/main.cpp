// Draws the inspector beside a picture of the room, to find out whether Dear ImGui can carry the approved look.
//   check [--size 1920x1080] [--scale 1.5] [--text plain|loader|shaped] [--shot file.png]
// With --shot it saves a picture of its window and exits.
#include "inspector.h"
#include "look.h"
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

struct Options {
    SIZE size{1920, 1080};
    float scale = 0;
    Way way = Way::shaped;
    std::wstring shot;
};

static Options read(int count, char** words) {
    Options options;
    for (int index = 1; index < count; index += 2) {
        std::string name = words[index], value = index + 1 < count ? words[index + 1] : "";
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
        throw std::runtime_error("I don't understand " + name + " " + value + ". Try --size 1920x1080, --scale 1.5, --text plain, loader or shaped, --shot file.png.");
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
    auto room = picture::read(window.device.Get(), std::filesystem::path(ROOM).wstring());

    float loaded = 0;
    Lamp lamp;
    auto frame = [&] {
        if (loaded != window.scale) text::load(options.way, loaded = window.scale);
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        // One window of Dear ImGui's over the whole of ours, showing nothing of its own.
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
        ImGui::Begin("frame", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
        Pen pen{ImGui::GetWindowDrawList(), window.scale};
        float wide = io.DisplaySize.x / pen.scale, tall = io.DisplaySize.y / pen.scale;
        float column = wide - look::gap - inspector::width;
        view::draw(pen, {look::gap, look::gap, column - 2 * look::gap, tall - 2 * look::gap}, room);
        inspector::draw(pen, column, look::gap, lamp);
        ImGui::End();
        ImGui::PopStyleVar(2);

        ImGui::Render();
        auto backdrop = ImGui::ColorConvertU32ToFloat4(look::backdrop);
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
