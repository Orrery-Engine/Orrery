#pragma once

// A window and the input that reaches it.

#include "core/error.h"

#include <memory>
#include <string>
#include <vector>

namespace orrery::window {

// Something that happened in a window. Which of the rest is filled in depends on the kind.
struct Input {
    enum class Kind { key, text, pointer, button, wheel, size, scale, front, drop, close };
    Kind kind;

    // key: "K", "Escape", "Left". text: what was typed. drop: the file's path, as UTF-8.
    std::string name;

    // key and button: pressed or let go. front: whether the window is the one in front now.
    bool down = false;

    // key: Windows repeated it, because it's being held.
    bool again = false;

    // key, button and wheel.
    bool ctrl = false, shift = false, alt = false;

    int button = 0; // 1 left, 2 middle, 3 right
    int clicks = 0; // button: 2 for a double click

    // pointer, button, wheel and drop: pixels from the window's top left.
    double x = 0, y = 0;

    // wheel: over 0 is away from the person.
    double notches = 0;
};


// The shape of the mouse's pointer.
enum class Pointer { arrow, text, across, updown, hand };


// What a Window shares with the thread SDL runs on.
struct State;


// One window. One thread at a time uses it. open, possible and pasted are the only calls that wait
// for Windows, so they're the ones that can stall while somebody holds a title bar.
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
    void show(Pointer pointer);
    std::string pasted() const; // the text on the clipboard
    void copy(const std::string& text);
    void* handle() const; // the system's own window, for the device

private:
    explicit Window(std::shared_ptr<State> state);
    std::shared_ptr<State> state;
};


// A message box, with or without a window open. Returns when somebody closes it. Where Windows
// can't show one, the words are printed.
void alert(const std::string& title, const std::string& text);

} // namespace orrery::window
