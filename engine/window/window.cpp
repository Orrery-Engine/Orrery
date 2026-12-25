// Windows, and the thread SDL runs on.
//
// While somebody holds a title bar or an edge, Windows keeps the thread that owns the window inside
// its own loop until they let go. So SDL has a thread to itself, and a program only ever takes what
// that thread has left for it.

#include "window/window.h"

#include <SDL3/SDL.h>

#include <chrono>
#include <condition_variable>
#include <functional>
#include <future>
#include <map>
#include <mutex>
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

    std::map<SDL_WindowID, std::shared_ptr<State>> windows; // the window thread's alone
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


// SDL calls this as it makes each event, which it goes on doing while a title bar is held. Its
// queue is only read after the person lets go.
static bool SDLCALL hear(void* data, SDL_Event* event) {
    if (event->type < SDL_EVENT_WINDOW_FIRST || event->type > SDL_EVENT_WINDOW_LAST) {
        return true;
    }

    Host& host = *static_cast<Host*>(data);
    auto found = host.windows.find(event->window.windowID);
    if (found == host.windows.end()) {
        return true;
    }
    State& state = *found->second;

    // SDL has two events for one change of size, so what counts is whether the size differs.
    Shape now = measure(state.sdl);

    std::lock_guard guard(host.lock);

    if (now.width != state.shape.width || now.height != state.shape.height) {
        state.shape.width = now.width;
        state.shape.height = now.height;
        state.inputs.push_back({Input::Kind::size});
    }

    if (now.scale != state.shape.scale) {
        state.shape.scale = now.scale;
        state.inputs.push_back({Input::Kind::scale});
    }

    if (event->type == SDL_EVENT_WINDOW_FOCUS_GAINED) {
        state.inputs.push_back({Input::Kind::front, true});
    }

    if (event->type == SDL_EVENT_WINDOW_FOCUS_LOST) {
        state.inputs.push_back({Input::Kind::front, false});
    }

    if (event->type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
        state.inputs.push_back({Input::Kind::close});
    }

    host.changed.notify_all();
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
    // Never destroyed, as the thread is still using it while main's statics go. Windows ends the
    // thread with the process, even in the middle of a held title bar.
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

    // An event is what brings the thread out of SDL_WaitEvent. Not under the lock, as SDL calls
    // hear while holding its own.
    if (video) {
        SDL_Event wake{};
        wake.type = SDL_EVENT_USER;
        SDL_PushEvent(&wake);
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

    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        return SDL_GetError();
    }
    SDL_AddEventWatch(hear, &here);

    std::lock_guard guard(here.lock);
    here.video = true;
    return "";
}


// Makes the SDL window for a state. Gives back why it couldn't. Window thread only.
static std::string create(const std::shared_ptr<State>& state, const std::string& title, int width,
                          int height) {
    if (std::string why = start(); !why.empty()) {
        return why;
    }

    // Hidden until it's listed, so that hear gets everything that showing it does.
    SDL_Window* sdl =
        SDL_CreateWindow(title.c_str(), width, height, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN);
    if (!sdl) {
        return SDL_GetError();
    }

    state->sdl = sdl;
    state->handle = SDL_GetPointerProperty(SDL_GetWindowProperties(sdl),
                                           SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
    state->shape = measure(sdl);

    host().windows[SDL_GetWindowID(sdl)] = state;
    SDL_ShowWindow(sdl);
    return "";
}


bool Window::possible() {
    static const bool answer = ask(start).empty();

    return answer;
}


Result<std::unique_ptr<Window>> Window::open(std::string title, int width, int height) {
    if (width < 1) {
        return Error{"range", "width", "A window is at least 1 pixel wide. Ask for 1 or more.",
                     "at least 1", std::to_string(width)};
    }
    if (height < 1) {
        return Error{"range", "height", "A window is at least 1 pixel high. Ask for 1 or more.",
                     "at least 1", std::to_string(height)};
    }

    auto state = std::make_shared<State>();
    std::string why = ask([&] { return create(state, title, width, height); });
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
    host().changed.wait_for(guard, std::chrono::duration<double>(seconds),
                            [&] { return !state->inputs.empty(); });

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


void* Window::handle() const {
    return state->handle;
}

} // namespace orrery::window
