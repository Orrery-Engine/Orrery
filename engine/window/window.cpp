// Windows, and the thread SDL runs on.
//
// While somebody holds a title bar or an edge, Windows keeps the thread that owns the window inside
// its own loop until they let go. So SDL has a thread to itself, and a program only ever takes what
// that thread has left for it.

#include "window/window.h"

#include <SDL3/SDL.h>

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <functional>
#include <future>
#include <map>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

namespace orrery::window {

// How often the thread looks for Windows' messages while it has no window. COM keeps a hidden
// window on the thread, which has to be answered. Waiting in SDL instead would look every
// millisecond.
constexpr auto idle = std::chrono::milliseconds(100);


// A window's size in pixels and its scale.
struct Shape {
    int width = 0;
    int height = 0;
    float scale = 1;
};


struct State {
    SDL_Window* sdl = nullptr; // the window thread's alone
    void* handle = nullptr;    // set before open returns, and never again

    // The rest is under the host's lock.
    std::vector<Input> inputs;
    Shape shape;
};


namespace {

// The one thread that calls SDL, and what it's handed.
struct Host {
    std::mutex lock;
    std::condition_variable changed; // a job or an input has arrived
    std::vector<std::function<void()>> jobs;
    bool video = false; // whether SDL is up, and so may be what the thread is waiting in

    Pointer pointer = Pointer::arrow; // the shape last asked for, by any window

    std::map<SDL_WindowID, std::shared_ptr<State>> windows; // the window thread's alone
    std::map<Pointer, SDL_Cursor*> cursors;                 // the window thread's alone
};

} // namespace


// The shape the window has now, and 0 by 0 while it's minimised. Window thread only.
static Shape measure(SDL_Window* sdl) {
    Shape now;
    now.scale = SDL_GetWindowDisplayScale(sdl);

    if (!(SDL_GetWindowFlags(sdl) & SDL_WINDOW_MINIMIZED)) {
        SDL_GetWindowSizeInPixels(sdl, &now.width, &now.height);
    }

    return now;
}


// The window an event is about, and 0 for an event that says nothing to a program. Each kind of
// event keeps it in a field of its own.
static SDL_WindowID addressee(const SDL_Event& event) {
    if (event.type >= SDL_EVENT_WINDOW_FIRST && event.type <= SDL_EVENT_WINDOW_LAST) {
        return event.window.windowID;
    }

    switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        return event.key.windowID;
    case SDL_EVENT_TEXT_INPUT:
        return event.text.windowID;
    case SDL_EVENT_MOUSE_MOTION:
        return event.motion.windowID;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        return event.button.windowID;
    case SDL_EVENT_MOUSE_WHEEL:
        return event.wheel.windowID;
    case SDL_EVENT_DROP_FILE:
        return event.drop.windowID;
    default:
        return 0;
    }
}


// An input of this kind that says which of Ctrl, Shift and Alt are held.
static Input held(Input::Kind kind, SDL_Keymod keys) {
    Input input{kind};
    input.ctrl = (keys & SDL_KMOD_CTRL) != 0;
    input.shift = (keys & SDL_KMOD_SHIFT) != 0;
    input.alt = (keys & SDL_KMOD_ALT) != 0;

    return input;
}


// What an event tells a program, if anything. A change of size or scale isn't here, as it takes the
// window's last shape to know of one.
static std::optional<Input> translate(const SDL_Event& event) {
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP: {
        Input key = held(Input::Kind::key, event.key.mod);
        key.name = SDL_GetKeyName(event.key.key);
        key.down = event.key.down;
        key.again = event.key.repeat;
        return key;
    }

    case SDL_EVENT_TEXT_INPUT: {
        Input text{Input::Kind::text};
        text.name = event.text.text;
        return text;
    }

    case SDL_EVENT_MOUSE_MOTION: {
        Input pointer{Input::Kind::pointer};
        pointer.x = event.motion.x;
        pointer.y = event.motion.y;
        return pointer;
    }

    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        // SDL numbers left, middle and right as Input does. The side buttons come after.
        if (event.button.button > SDL_BUTTON_RIGHT) {
            return std::nullopt;
        }

        Input button = held(Input::Kind::button, SDL_GetModState());
        button.button = event.button.button;
        button.down = event.button.down;
        button.clicks = event.button.clicks;
        button.x = event.button.x;
        button.y = event.button.y;
        return button;
    }

    case SDL_EVENT_MOUSE_WHEEL: {
        // A wheel tipped sideways has nothing up or down to say.
        if (event.wheel.y == 0) {
            return std::nullopt;
        }

        Input wheel = held(Input::Kind::wheel, SDL_GetModState());
        bool flipped = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED;
        wheel.notches = flipped ? -event.wheel.y : event.wheel.y;
        wheel.x = event.wheel.mouse_x;
        wheel.y = event.wheel.mouse_y;
        return wheel;
    }

    case SDL_EVENT_DROP_FILE: {
        Input drop{Input::Kind::drop};
        drop.name = event.drop.data;
        drop.x = event.drop.x;
        drop.y = event.drop.y;
        return drop;
    }

    case SDL_EVENT_WINDOW_FOCUS_GAINED:
    case SDL_EVENT_WINDOW_FOCUS_LOST: {
        Input front{Input::Kind::front};
        front.down = event.type == SDL_EVENT_WINDOW_FOCUS_GAINED;
        return front;
    }

    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        return Input{Input::Kind::close};

    default:
        return std::nullopt;
    }
}


// SDL calls this as it makes each event, which it goes on doing while a title bar is held. Its
// queue is only read after the person lets go.
static bool SDLCALL hear(void* data, SDL_Event* event) {
    // Every other event stops here, among them the one post() has wake() push from other threads,
    // which mustn't reach the list of windows.
    SDL_WindowID window = addressee(*event);
    if (!window) {
        return true;
    }

    Host& host = *static_cast<Host*>(data);
    auto found = host.windows.find(window);
    if (found == host.windows.end()) {
        return true;
    }
    State& state = *found->second;

    // SDL lets go of held keys when the front goes to nobody, and not when it goes straight to
    // another of our windows. Each key let go comes back through hear, so this is before the lock.
    if (event->type == SDL_EVENT_WINDOW_FOCUS_LOST) {
        SDL_ResetKeyboard();
    }

    // SDL has two events for one change of size, so what counts is whether the size differs.
    std::optional<Shape> now;
    if (event->type >= SDL_EVENT_WINDOW_FIRST && event->type <= SDL_EVENT_WINDOW_LAST) {
        now = measure(state.sdl);
    }
    std::optional<Input> input = translate(*event);

    std::lock_guard guard(host.lock);

    if (now && (now->width != state.shape.width || now->height != state.shape.height)) {
        state.shape.width = now->width;
        state.shape.height = now->height;
        state.inputs.push_back({Input::Kind::size});
    }

    if (now && now->scale != state.shape.scale) {
        state.shape.scale = now->scale;
        state.inputs.push_back({Input::Kind::scale});
    }

    if (input) {
        state.inputs.push_back(std::move(*input));
    }

    host.changed.notify_all();
    return true;
}


// Leaves an event in SDL's queue, which brings the window thread out of SDL_WaitEvent.
static void wake() {
    SDL_Event event{};
    event.type = SDL_EVENT_USER;
    SDL_PushEvent(&event);
}


// SDL calls this with each message it takes from Windows. When messages keep coming SDL stops with
// some still waiting, and SDL_WaitEvent then sleeps on them until another arrives. With an event
// left here it returns, and so it only sleeps after a look that found no message.
static bool SDLCALL taken(void*, MSG*) {
    // One is enough, and nobody reads the queue while a title bar is held.
    if (!SDL_HasEvent(SDL_EVENT_USER)) {
        wake();
    }

    return true;
}


// The window thread: runs what it's handed, and lets SDL answer Windows in between.
static void serve(Host* host) {
    for (;;) {
        std::vector<std::function<void()>> jobs;
        bool video = false;
        {
            std::unique_lock guard(host->lock);

            if (host->windows.empty()) {
                host->changed.wait_for(guard, idle, [&] { return !host->jobs.empty(); });
            }

            jobs.swap(host->jobs);
            video = host->video;
        }

        for (auto& job : jobs) {
            job();
        }

        if (!jobs.empty() || !video) {
            continue;
        }

        // hear has had each event already, so reading them only empties the queue.
        SDL_Event event;
        if (host->windows.empty()) {
            while (SDL_PollEvent(&event)) {
            }
        } else {
            SDL_WaitEvent(&event);
        }
    }
}


// The host, started at the first call. SDL takes the first thread that starts it for its main
// thread for good, so there's one for the life of the process.
static Host& host() {
    // Never destroyed, as the thread is still using it while the program's own globals go. Windows
    // ends the thread with the process, even in the middle of a held title bar.
    static Host* only = [] {
        auto* made = new Host;
        std::thread(serve, made).detach();
        return made;
    }();

    return *only;
}


// Hands the window thread a job and returns at once.
static void post(std::function<void()> job) {
    Host& to = host();
    bool video = false;
    {
        std::lock_guard guard(to.lock);
        to.jobs.push_back(std::move(job));
        video = to.video;
    }
    to.changed.notify_all();

    // Not under the lock, as SDL calls hear while holding its own.
    if (video) {
        wake();
    }
}


// Runs a job on the window thread and waits. The job gives back why it failed, or nothing.
static std::string ask(std::function<std::string()> job) {
    auto task = std::make_shared<std::packaged_task<std::string()>>(std::move(job));
    auto said = task->get_future();

    post([task] { (*task)(); });

    return said.get();
}


// Starts SDL's video if it isn't up. Gives back why it couldn't. Window thread only.
static std::string start() {
    Host& here = host();
    if (here.video) {
        return "";
    }

    // Ctrl+C has to go on ending the program. SDL would turn it into an event.
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");

    // Or an editor left open would keep the screen awake.
    SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "1");

    // The click that brings a window forward counts, as it does in other programs on Windows.
    SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");

    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        return SDL_GetError();
    }
    SDL_AddEventWatch(hear, &here);
    SDL_SetWindowsMessageHook(taken, nullptr);

    std::lock_guard guard(here.lock);
    here.video = true;
    return "";
}


// Makes the SDL window for a state. Gives back why it couldn't. Window thread only.
static std::string create(std::shared_ptr<State> state, const char* title, int width, int height) {
    if (std::string why = start(); !why.empty()) {
        return why;
    }

    // Hidden until it's listed, so that hear gets everything that showing it does.
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN;
    SDL_Window* sdl = SDL_CreateWindow(title, width, height, flags);
    if (!sdl) {
        return SDL_GetError();
    }

    state->sdl = sdl;
    SDL_PropertiesID properties = SDL_GetWindowProperties(sdl);
    state->handle = SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
    state->shape = measure(sdl);

    host().windows[SDL_GetWindowID(sdl)] = state;
    SDL_ShowWindow(sdl);
    // Without this SDL gives keys and never the text they type.
    SDL_StartTextInput(sdl);
    return "";
}


// SDL's name for a shape.
static SDL_SystemCursor shape(Pointer pointer) {
    switch (pointer) {
    case Pointer::text:
        return SDL_SYSTEM_CURSOR_TEXT;
    case Pointer::across:
        return SDL_SYSTEM_CURSOR_EW_RESIZE;
    case Pointer::updown:
        return SDL_SYSTEM_CURSOR_NS_RESIZE;
    case Pointer::hand:
        return SDL_SYSTEM_CURSOR_POINTER;
    case Pointer::arrow:
        break;
    }

    return SDL_SYSTEM_CURSOR_DEFAULT;
}


bool Window::possible() {
    static const bool answer = ask(start).empty();

    return answer;
}


Result<std::unique_ptr<Window>> Window::open(std::string title, int width, int height) {
    if (width < 1) {
        std::string given = std::to_string(width);
        return Error{"range", "width", "A window is at least 1 pixel wide.", "at least 1", given};
    }
    if (height < 1) {
        std::string given = std::to_string(height);
        return Error{"range", "height", "A window is at least 1 pixel high.", "at least 1", given};
    }

    auto state = std::make_shared<State>();
    std::string why = ask([&] { return create(state, title.c_str(), width, height); });
    if (!why.empty()) {
        return Error{"notFound", "window", "SDL couldn't open a window: " + why, "", ""};
    }

    return std::unique_ptr<Window>(new Window(std::move(state)));
}


Window::Window(std::shared_ptr<State> state) : state(std::move(state)) {}


// Not waited for. While a title bar is held the thread can't get to it until the person lets go.
Window::~Window() {
    post([state = state] {
        host().windows.erase(SDL_GetWindowID(state->sdl));
        SDL_DestroyWindow(state->sdl);
    });
}


std::vector<Input> Window::poll() {
    std::lock_guard guard(host().lock);

    return std::exchange(state->inputs, {});
}


std::vector<Input> Window::wait(double seconds) {
    std::unique_lock guard(host().lock);
    std::chrono::duration<double> time(seconds);
    host().changed.wait_for(guard, time, [&] { return !state->inputs.empty(); });

    return std::exchange(state->inputs, {});
}


int Window::width() const {
    std::lock_guard guard(host().lock);

    return state->shape.width;
}


int Window::height() const {
    std::lock_guard guard(host().lock);

    return state->shape.height;
}


double Window::scale() const {
    std::lock_guard guard(host().lock);

    return state->shape.scale;
}


void Window::show(Pointer pointer) {
    Host& here = host();
    {
        std::lock_guard guard(here.lock);

        // A program calls this every frame, so an unchanged shape mustn't wake the thread.
        if (pointer == here.pointer) {
            return;
        }
        here.pointer = pointer;
    }

    post([pointer] {
        SDL_Cursor*& cursor = host().cursors[pointer];
        if (!cursor) {
            cursor = SDL_CreateSystemCursor(shape(pointer));
        }
        SDL_SetCursor(cursor);
    });
}


std::string Window::pasted() const {
    return ask([] {
        char* text = SDL_GetClipboardText();
        std::string copied = text;
        SDL_free(text);
        return copied;
    });
}


void Window::copy(const std::string& text) {
    post([text] { SDL_SetClipboardText(text.c_str()); });
}


void* Window::handle() const { return state->handle; }


// On the window thread. SDL wants a box on its main thread, which is the one it was started on, and
// that thread also owns any window the box could come up over.
void alert(const std::string& title, const std::string& text) {
    std::string why = ask([&]() -> std::string {
        auto kind = SDL_MESSAGEBOX_ERROR;
        bool shown = SDL_ShowSimpleMessageBox(kind, title.c_str(), text.c_str(), nullptr);
        return shown ? "" : SDL_GetError();
    });

    if (!why.empty()) {
        std::fprintf(stderr, "%s\n", text.c_str());
    }
}

} // namespace orrery::window
