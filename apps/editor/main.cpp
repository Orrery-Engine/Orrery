// orrery-editor, where a person sees and changes a scene. So far it opens a sample of the letters
// and shapes everything in it will be drawn with.

#include "asset/cache.h"
#include "asset/models.h"
#include "core/json.h"
#include "core/platform.h"
#include "flags.h"
#include "project/project.h"
#include "render/direct3d.h"
#include "render/renderer.h"
#include "ui/draw.h"
#include "ui/due.h"
#include "ui/input.h"
#include "ui/lists.h"
#include "ui/look.h"
#include "ui/popup.h"
#include "ui/script.h"
#include "ui/sheet.h"
#include "ui/text.h"
#include "ui/typing.h"
#include "window/window.h"

#include <cmath>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

using namespace orrery;

// What the program exits with. A machine whose card can't draw the editor has a number of its own,
// so that whoever started it can tell that from a mistake.
constexpr int fine = 0;
constexpr int failed = 1;
constexpr int noCard = 2;

// Seconds that a window with nothing to draw sleeps before it looks again. Any input wakes it.
constexpr double asleep = 3600;

// The time that a script's changes are put down to, or its pictures would differ each time.
constexpr const char* scriptTime = "14:33:00";

// Seconds that a script's caret stays lit, and then as long again dark, which is what Windows starts out with, near
// enough. A person can change theirs, and the pictures would differ.
constexpr double scriptBlink = 0.5;

// A shot's size, and a window's that fits a laptop's screen with its title bar and the taskbar.
constexpr Size pictured{1920, 1080};
constexpr Size opened{1600, 900};


// A folder of this run's own, taken away when it ends.
struct Folder {
    std::filesystem::path path;

    ~Folder() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
};


// What --state says of one input. What a kind of input has nothing to say about is left out.
static Json told(const window::Input& input) {
    // In the order of window::Input::Kind.
    constexpr const char* kinds[] = {"key", "text", "pointer", "button", "wheel", "size", "scale", "front", "drop", "close"};
    using Kind = window::Input::Kind;
    Json::Map map{{"kind", kinds[int(input.kind)]}};

    if (!input.name.empty()) {
        map["name"] = input.name;
    }
    if (input.button) {
        map["button"] = input.button;
    }
    if (input.kind == Kind::wheel) {
        map["notches"] = input.notches;
    }
    if (input.kind == Kind::pointer || input.kind == Kind::button || input.kind == Kind::wheel || input.kind == Kind::drop) {
        map["x"] = input.x;
        map["y"] = input.y;
    }
    if (input.down) {
        map["down"] = true;
    }
    if (input.ctrl) {
        map["ctrl"] = true;
    }
    if (input.shift) {
        map["shift"] = true;
    }
    if (input.alt) {
        map["alt"] = true;
    }

    return map;
}


// The time of day where the person is, as 14:32:07.
static std::string hour() {
    std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &now);

    char words[sizeof("14:32:07")];
    std::strftime(words, sizeof(words), "%H:%M:%S", &local);
    return words;
}


// What --state says of the lamp.
static Json told(const ui::sample::Lamp& lamp) {
    // As the six figures of its colour say it.
    Json::List colour;
    for (double part : lamp.colour) {
        colour.push_back(std::round(part * 255));
    }

    return Json::Map{
        {"added", Json::List(lamp.added.begin(), lamp.added.end())},
        {"colour", colour},
        {"kind", lamp.kind},
        {"lumens", lamp.lumens},
        {"name", lamp.name},
        {"position", Json::List(lamp.position.begin(), lamp.position.end())},
        {"rotation", Json::List(lamp.rotation.begin(), lamp.rotation.end())},
        {"scale", lamp.scale},
        {"shadows", lamp.shadows},
        {"steps", lamp.steps},
    };
}


// What --state says of the line that's being typed in, which is nothing when there's none. The
// selection runs from where it was begun to the caret, counted in letters.
static Json told(const std::optional<ui::typing::Place>& place) {
    if (!place) {
        return nullptr;
    }

    return Json::Map{{"field", place->name}, {"from", place->from}, {"text", place->words}, {"to", place->to}};
}


// What --state says of the lists that the last frame drew.
static Json told(const std::vector<ui::lists::Seen>& lists) {
    Json::List all;
    for (const auto& list : lists) {
        Json lit = list.count > 0 ? Json(list.lit) : Json(nullptr);
        all.push_back(Json::Map{{"drawn", list.drawn}, {"lit", lit}, {"name", list.name}, {"rows", list.count}, {"scroll", list.down}});
    }

    return all;
}


// The sheet as the program holds it: what draws it, what it has heard, and when it's drawn again.
struct Sheet {
    ui::Drawing& drawing;
    const ui::Look& look;
    const Typed& typed;
    ui::Sheet sample;
    Json::List heard;           // every input, kept for --state
    float scale = 0;            // that the fonts are open at
    std::optional<double> next; // how long after the last frame it wants another, in seconds
    int frames = 0;             // drawn so far

    // A window's input and a script's both come through here.
    void hear(const window::Input& input) {
        if (typed.state) {
            heard.push_back(told(input));
        }
        ui::input::hear(input);
    }

    Result<Ok> frame(int width, int height, double wanted, double seconds) {
        if (scale != float(wanted)) {
            scale = float(wanted);
            auto loaded = ui::text::load(scale, look.strong);
            if (!loaded.ok()) {
                return loaded.error();
            }
        }

        // A script plays the same on every machine, whatever Windows says there.
        sample.animated = typed.movement.value_or(typed.headless() || platform::animated());
        sample.time = typed.headless() ? scriptTime : hour();
        sample.blink = typed.headless() ? scriptBlink : platform::blink();

        double start = platform::now();
        ui::Pen pen{&drawing.begin(width, height, seconds), scale, look};
        next = ui::sheet::draw(pen, float(width) / scale, float(height) / scale, sample);
        auto drawn = drawing.finish();
        frames++;

        if (typed.count) {
            int rows = 0;
            for (const auto& list : ui::lists::seen()) {
                rows += list.drawn;
            }
            std::printf("frame %d: %.3f ms, %d rows\n", frames, (platform::now() - start) * 1000, rows);
            // Or a program reading along would get the lines only when this one ends.
            std::fflush(stdout);
        }

        return drawn;
    }
};


// A path in full, for a sentence about it.
static std::string spelled(const std::filesystem::path& file) {
    std::error_code lost;
    return platform::spell(std::filesystem::absolute(file, lost).lexically_normal());
}


// Refuses a shot that has no folder to go in, so that it's told before anything has been played.
static Result<Ok> placed(const std::filesystem::path& shot) {
    if (shot.empty()) {
        return Ok{};
    }

    std::error_code lost;
    auto folder = std::filesystem::absolute(shot, lost).lexically_normal().parent_path();
    if (std::filesystem::is_directory(folder, lost)) {
        return Ok{};
    }

    std::string detail = "There's no folder at " + platform::spell(folder) + " to save the shot in. Make it, or give --shot another path.";
    return Error{"notFound", "--shot", detail, "", ""};
}


// Saves the last frame as a picture.
static Result<Ok> photograph(ui::Drawing& drawing, const std::filesystem::path& file) {
    auto picture = drawing.read();
    if (!picture.ok()) {
        return picture.error();
    }
    auto png = platform::encode(picture.value());
    if (!png.ok()) {
        return png.error();
    }

    std::string_view bytes(reinterpret_cast<const char*>(png.value().data()), png.value().size());
    auto written = platform::overwrite(file, bytes);
    if (!written.ok()) {
        // Windows' own sentence doesn't say which file, or that it may be a folder.
        Error error = written.error();
        error.detail = "The shot couldn't be saved at " + spelled(file) +
                       ". Check that it isn't a folder or a read-only file, and that the disk has "
                       "room.";
        return error;
    }

    return Ok{};
}


// Plays the script with no window, and then saves the shot. With no script it's the frames a window
// draws as it opens.
static Result<Ok> play(Sheet& sheet, std::span<const ui::script::Step> steps) {
    Size size = sheet.typed.size.value_or(pictured);

    auto hear = [&](const window::Input& input) { sheet.hear(input); };
    auto frame = [&](double seconds) -> Result<std::optional<double>> {
        double scale = sheet.typed.scale.value_or(1);
        auto drawn = sheet.frame(size.width, size.height, scale, seconds);
        if (!drawn.ok()) {
            return drawn.error();
        }
        return sheet.next;
    };

    auto played = ui::script::play(steps, hear, frame);
    if (!played.ok() || sheet.typed.shot.empty()) {
        return played;
    }

    return photograph(sheet.drawing, sheet.typed.shot);
}


// Sends Dear ImGui's copying and pasting to the window, which has the person's clipboard.
static void share(window::Window& window) {
    ImGuiPlatformIO& system = ImGui::GetPlatformIO();
    system.Platform_ClipboardUserData = &window;

    system.Platform_SetClipboardTextFn = [](ImGuiContext*, const char* words) {
        auto& system = ImGui::GetPlatformIO();
        static_cast<window::Window*>(system.Platform_ClipboardUserData)->copy(words);
    };

    system.Platform_GetClipboardTextFn = [](ImGuiContext*) {
        // Kept, as Dear ImGui reads it after this returns.
        static std::string pasted;
        auto& system = ImGui::GetPlatformIO();
        pasted = static_cast<window::Window*>(system.Platform_ClipboardUserData)->pasted();
        return pasted.c_str();
    };
}


// Shows the sheet in a window until somebody closes it. It draws nothing while nothing happens.
static Result<Ok> show(Sheet& sheet, window::Window& window) {
    share(window);

    ui::Due due;
    double last = platform::now();

    for (;;) {
        bool hidden = window.width() < 1 || window.height() < 1;
        double left = hidden ? asleep : due.rest(platform::now() - last).value_or(asleep);

        for (const auto& input : left > 0 ? window.wait(left) : window.poll()) {
            if (input.kind == window::Input::Kind::close) {
                return Ok{};
            }
            sheet.hear(input);
            due.heard(input);
        }

        // Read once, as a drag can change them while a frame is drawn.
        int width = window.width();
        int height = window.height();
        double now = platform::now();
        if (width < 1 || height < 1 || due.rest(now - last).value_or(asleep) > 0) {
            continue;
        }

        double scale = sheet.typed.scale.value_or(window.scale());
        auto drawn = sheet.frame(width, height, scale, now - last);
        last = now;
        if (!drawn.ok()) {
            return drawn.error();
        }

        // busy is a window that was minimised since, and the frame is drawn when it's back.
        auto shown = sheet.drawing.show(window);
        if (!shown.ok() && shown.error().code != "busy") {
            return shown.error();
        }
        if (shown.ok()) {
            due.drew(sheet.next);
        }
        window.show(ui::input::pointer());
    }
}


// The text of the script.
static Result<std::string> load(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        std::string detail = "There's no script to read at " + platform::spell(file) + ".";
        return Error{"notFound", "--script", detail, "", ""};
    }

    return std::string(std::istreambuf_iterator<char>(in), {});
}


// The script's steps, and none when no script was named. It's read before a card is asked for, so
// that a mistake in it is told on a machine with none.
static Result<std::vector<ui::script::Step>> steps(const Typed& typed) {
    if (typed.script.empty()) {
        return std::vector<ui::script::Step>{};
    }

    auto text = load(typed.script);
    if (!text.ok()) {
        return text.error();
    }

    std::error_code lost;
    auto folder = std::filesystem::absolute(typed.script, lost).parent_path();
    auto scale = float(typed.scale.value_or(1));
    return ui::script::read(text.value(), scale, folder);
}


// Says what went wrong, and gives back what to exit with. A missing card is shown in a box when
// boxed, as whoever opened the editor from Windows sees nothing that's printed.
static int say(const Error& error, bool boxed = false) {
    bool card = error.code == "notFound" && error.path == "gpu";

    if (card && boxed) {
        window::alert("Orrery", error.detail);
    } else {
        std::fprintf(stderr, "%s\n", error.detail.c_str());
    }

    return card ? noCard : failed;
}


// Opens the renderer and everything over it, and lets go of it all before it returns.
static int run(const Typed& typed, std::span<const ui::script::Step> script) {
    bool boxed = !typed.headless();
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
        return say(renderer.error(), boxed);
    }
    auto drawing = ui::Drawing::open(*renderer.value(), cache);
    if (!drawing.ok()) {
        return say(drawing.error(), boxed);
    }

    auto sample = ui::sheet::open(*drawing.value());
    if (!sample.ok()) {
        return say(sample.error(), boxed);
    }
    const ui::Look& look = typed.light ? ui::look::day : ui::look::dark;
    Sheet sheet{*drawing.value(), look, typed, sample.value()};

    if (typed.headless()) {
        auto played = play(sheet, script);
        if (!played.ok()) {
            return say(played.error());
        }
    } else {
        Size size = typed.size.value_or(opened);
        auto made = window::Window::open("Orrery", size.width, size.height);
        if (!made.ok()) {
            return say(made.error());
        }
        window = std::move(made.value());

        auto ended = show(sheet, *window);
        if (!ended.ok()) {
            return say(ended.error(), boxed);
        }
    }

    if (typed.state) {
        bool moving = sheet.next == 0;
        Json lamp = told(sheet.sample.lamp);
        Json typing = told(ui::typing::place());
        Json lists = told(ui::lists::seen());
        auto open = ui::popup::which();
        Json popup = open ? Json(*open) : Json(nullptr);
        Json panel = Json::Map{
            {"inputs", sheet.heard}, {"lamp", lamp}, {"lists", lists}, {"moving", moving}, {"popup", popup}, {"typing", typing},
        };
        Json state = Json::Map{{"panels", Json::Map{{"sheet", panel}}}};
        std::printf("%s", write(state).c_str());
        // A window's thread can still be running as the program ends, and the text would be lost.
        std::fflush(stdout);
    }

    return fine;
}


int main(int count, char** words) {
    auto typed = flags(count, words);
    if (!typed.ok()) {
        return say(typed.error());
    }

    auto room = placed(typed.value().shot);
    if (!room.ok()) {
        return say(room.error());
    }

    auto script = steps(typed.value());
    if (!script.ok()) {
        return say(script.error());
    }

    int code = run(typed.value(), script.value());

    // Asked once the renderer has closed, as the debug layer then reports what's still alive.
    for (const auto& message : render::direct3d::said()) {
        std::fprintf(stderr, "%s\n", message.c_str());
        code = failed;
    }

    return code;
}
