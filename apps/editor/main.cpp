// orrery-editor, where a person sees and changes a scene. So far it opens a sample of the letters
// and shapes everything in it will be drawn with.

#include "asset/cache.h"
#include "asset/models.h"
#include "core/platform.h"
#include "project/project.h"
#include "render/direct3d.h"
#include "render/renderer.h"
#include "ui/draw.h"
#include "ui/input.h"
#include "ui/look.h"
#include "ui/sheet.h"
#include "ui/text.h"
#include "window/window.h"

#include <charconv>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

using namespace orrery;

// What the program exits with. A machine whose card can't draw the editor has a number of its own,
// so that whoever started it can tell that from a mistake.
constexpr int fine = 0;
constexpr int failed = 1;
constexpr int noCard = 2;

// The scales the page's pixels can be drawn at. Beyond them a panel has no room or no letters.
constexpr double leastScale = 0.5;
constexpr double mostScale = 4;

// The frames drawn once something has happened. Dear ImGui takes one or two more to settle.
constexpr int settling = 3;

// Seconds between those frames in a shot, which has no clock of its own.
constexpr double tick = 1 / 60.0;

// Seconds that a window with nothing to draw sleeps before it looks again. Any input wakes it.
constexpr double asleep = 3600;


struct Size {
    int width = 0, height = 0;
};

// A shot's size, and a window's that fits a laptop's screen with its title bar and the taskbar.
constexpr Size pictured{1920, 1080};
constexpr Size opened{1600, 900};


// What somebody typed.
struct Typed {
    bool sheet = false, light = false;
    std::optional<Size> size;    // in pixels
    std::optional<double> scale; // or else the screen's, and 1 for a shot
    std::filesystem::path shot;  // empty for a window
};


static Error refused(const std::string& flag, const std::string& detail) {
    return {"invalid", flag, detail, "", ""};
}


// Two sides in pixels, as 1920x1080. Nothing for anything else.
static std::optional<Size> sides(std::string_view text) {
    Size size;
    const char* end = text.data() + text.size();

    auto width = std::from_chars(text.data(), end, size.width);
    if (width.ec != std::errc() || width.ptr == end || *width.ptr != 'x') {
        return std::nullopt;
    }

    auto height = std::from_chars(width.ptr + 1, end, size.height);
    if (height.ec != std::errc() || height.ptr != end) {
        return std::nullopt;
    }

    bool drawable = size.width >= 1 && size.width <= sideLimit && size.height >= 1 &&
                    size.height <= sideLimit;
    return drawable ? std::optional(size) : std::nullopt;
}


// Reads the command line. The error's detail is a sentence for whoever typed it.
static Result<Typed> split(int count, char** words) {
    Typed typed;

    for (int index = 1; index < count; index++) {
        std::string flag = words[index];
        if (flag == "--sheet") {
            typed.sheet = true;
            continue;
        }
        if (flag == "--light") {
            typed.light = true;
            continue;
        }
        if (flag != "--size" && flag != "--scale" && flag != "--shot") {
            return refused(flag, "orrery-editor takes nothing called " + flag +
                                     ". It takes --sheet, --size 1920x1080, --scale 1.5, --light "
                                     "and --shot out.png.");
        }

        // The rest are followed by a value.
        std::string value = index + 1 < count ? words[++index] : "";

        if (flag == "--size") {
            typed.size = sides(value);
            if (!typed.size) {
                return refused(flag, "--size takes a width and a height in pixels, from 1 to " +
                                         std::to_string(sideLimit) + ", such as 1920x1080.");
            }
        } else if (flag == "--scale") {
            double scale = 0;
            const char* end = value.data() + value.size();
            auto read = std::from_chars(value.data(), end, scale);
            bool whole = read.ec == std::errc() && read.ptr == end;
            // Written so that nan is refused too.
            if (!whole || !(scale >= leastScale && scale <= mostScale)) {
                return refused(flag, "--scale takes a number from 0.5 to 4, such as 1.5.");
            }
            typed.scale = scale;
        } else {
            if (value.empty() || value.starts_with("--")) {
                return refused(flag, "--shot takes the file to save, such as out.png.");
            }
            typed.shot = value;
        }
    }

    if (!typed.sheet) {
        return refused("", "There's nothing to open yet but the sample, with --sheet.");
    }

    return typed;
}


// A folder of this run's own, taken away when it ends.
struct Folder {
    std::filesystem::path path;

    ~Folder() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
};


// Draws the sheet, for as many frames as it's asked to.
struct Sheet {
    ui::Drawing& drawing;
    const ui::Look& look;
    ui::Sheet sample;
    float scale = 0;     // that the fonts are open at
    bool moving = false; // whether the last frame wants another after it

    Result<Ok> frame(int width, int height, double wanted, double seconds) {
        if (scale != float(wanted)) {
            scale = float(wanted);
            auto loaded = ui::text::load(scale, look.strong);
            if (!loaded.ok()) {
                return loaded.error();
            }
        }

        ui::Pen pen{&drawing.begin(width, height, seconds), scale, look};
        moving = ui::sheet::draw(pen, float(width) / scale, float(height) / scale, sample);
        return drawing.finish();
    }
};


// Saves the sheet as a picture.
static Result<Ok> photograph(ui::Drawing& drawing, Sheet& sheet, const Typed& typed) {
    Size size = typed.size.value_or(pictured);

    for (int frame = 0; frame < settling; frame++) {
        auto drawn = sheet.frame(size.width, size.height, typed.scale.value_or(1), tick);
        if (!drawn.ok()) {
            return drawn.error();
        }
    }

    auto picture = drawing.read();
    if (!picture.ok()) {
        return picture.error();
    }
    auto png = platform::encode(picture.value());
    if (!png.ok()) {
        return png.error();
    }

    std::string_view bytes(reinterpret_cast<const char*>(png.value().data()), png.value().size());
    return platform::overwrite(typed.shot, bytes);
}


// Shows the sheet in a window until somebody closes it. It draws nothing while nothing happens.
static Result<Ok> show(ui::Drawing& drawing, Sheet& sheet, window::Window& window,
                       const Typed& typed) {
    int due = settling;
    double last = platform::now();

    for (;;) {
        bool hidden = window.width() < 1 || window.height() < 1;
        bool resting = hidden || (due == 0 && !sheet.moving && !ui::input::waiting());

        for (const auto& input : resting ? window.wait(asleep) : window.poll()) {
            if (input.kind == window::Input::Kind::close) {
                return Ok{};
            }
            ui::input::hear(input);
            due = settling;
        }

        // Read once, as a drag can change them while a frame is drawn.
        int width = window.width();
        int height = window.height();
        bool wanted = due > 0 || sheet.moving || ui::input::waiting();
        if (width < 1 || height < 1 || !wanted) {
            continue;
        }

        double now = platform::now();
        auto drawn = sheet.frame(width, height, typed.scale.value_or(window.scale()), now - last);
        last = now;
        if (!drawn.ok()) {
            return drawn.error();
        }

        // busy is a window that was minimised since, and the frame is drawn when it's back.
        auto shown = drawing.show(window);
        if (!shown.ok() && shown.error().code != "busy") {
            return shown.error();
        }
        if (shown.ok() && due > 0) {
            due--;
        }
    }
}


// Says what went wrong, and gives back what to exit with.
static int say(const Error& error) {
    std::fprintf(stderr, "%s\n", error.detail.c_str());

    return error.code == "notFound" && error.path == "gpu" ? noCard : failed;
}


// Opens the renderer and everything over it, and lets go of it all before it returns.
static int run(const Typed& typed) {
    std::error_code lost;
    auto temporary = std::filesystem::temp_directory_path(lost);
    if (lost) {
        return say({"notFound", "", "Windows has no temporary folder to work in.", "", ""});
    }

    // A renderer draws a project's models, and a sheet has no project, so it gets an empty one. Its
    // folder has the process's ID in its name, so that two sheets don't share it. They do share the
    // cache, which is made for that. Job 19 brings one folder for every program on the machine, and
    // the cache moves there.
    auto shared = temporary / "orrery editor";
    Cache cache(shared / "cache");
    Folder folder{shared / ("sheet " + std::to_string(platform::pid()))};
    std::error_code ignored;
    std::filesystem::remove_all(folder.path, ignored);
    std::filesystem::create_directories(folder.path, ignored);

    Migrations migrations;
    auto project = Project::create(folder.path, "Sheet", migrations);
    if (!project.ok()) {
        return say(project.error());
    }
    Models models(project.value(), migrations, cache);

    // Declared ahead of the renderer, which has to let go of the window before the window goes.
    // Opened after it, so that a machine with no card for it never sees one.
    std::unique_ptr<window::Window> window;

    auto renderer = render::Renderer::open(models, cache);
    if (!renderer.ok()) {
        return say(renderer.error());
    }
    auto drawing = ui::Drawing::open(*renderer.value(), cache);
    if (!drawing.ok()) {
        return say(drawing.error());
    }

    auto sample = ui::sheet::open(*drawing.value());
    if (!sample.ok()) {
        return say(sample.error());
    }
    Sheet sheet{*drawing.value(), typed.light ? ui::look::day : ui::look::dark, sample.value()};

    if (!typed.shot.empty()) {
        auto saved = photograph(*drawing.value(), sheet, typed);
        return saved.ok() ? fine : say(saved.error());
    }

    Size size = typed.size.value_or(opened);
    auto made = window::Window::open("Orrery", size.width, size.height);
    if (!made.ok()) {
        return say(made.error());
    }
    window = std::move(made.value());

    auto ended = show(*drawing.value(), sheet, *window, typed);
    return ended.ok() ? fine : say(ended.error());
}


int main(int count, char** words) {
    auto typed = split(count, words);
    if (!typed.ok()) {
        return say(typed.error());
    }

    int code = run(typed.value());

    // Asked once the renderer has closed, as the debug layer then reports what's still alive.
    for (const auto& message : render::direct3d::said()) {
        std::fprintf(stderr, "%s\n", message.c_str());
        code = failed;
    }

    return code;
}
