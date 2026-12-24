#pragma once
// What a frame costs, for `--time`. The processor's part is from the start of a frame's work to its last draw call, and the graphics
// card's is between two timestamps round the same calls. Neither counts the wait for the screen.
#include <d3d11.h>

// Which frames are timed: the window as it is, with the glass blurred again every frame, or the command box on its way open.
enum class Timed { nothing, drawn, blurred, opening };

namespace timing {
    void load(ID3D11Device* device);
    void begin();
    // Ends the frame, and keeps its times if `counted`. Returns true once enough are kept.
    bool end(bool counted);
    // Prints the middle and the 99th of 100 of each, which card drew, and how much of its memory the program holds.
    void report();
}
