#pragma once

// A window and the input that reaches it.

#include "core/error.h"

#include <memory>
#include <string>
#include <vector>

namespace orrery::window {

struct Input {
    enum class Kind { size, scale, front, close };
    Kind kind;
    bool down = false; // front: whether the window is the one in front now
};


// What a Window shares with the thread SDL runs on.
struct State;


// One window. One thread at a time uses it, and no call but open and possible waits for Windows.
class Window {
public:
    // Whether SDL can open windows on this machine.
    static bool possible();

    // width and height are in pixels, as width() gives them.
    static Result<std::unique_ptr<Window>> open(std::string title, int width, int height);

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
    ~Window();

    std::vector<Input> poll();               // what has happened since the last call. Never waits
    std::vector<Input> wait(double seconds); // sleeps until something happens or the time is up
    int width() const;                       // in pixels, and 0 while minimised
    int height() const;
    double scale() const; // 1.0 at 100%
    void* handle() const; // the system's own window, for the device

private:
    explicit Window(std::shared_ptr<State> state);
    std::shared_ptr<State> state;
};

} // namespace orrery::window
