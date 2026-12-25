// Where the parts of the sample go in a window. It's arithmetic and draws nothing.
#pragma once

#include "ui/draw.h"

namespace orrery::ui::sample {

struct Places {
    Box room;
    Box inspector, letters, icons;

    // How far down the last of it reaches, which can be past the window's foot.
    float height = 0;
};


// Places everything for a window of this size, in the page's pixels. The room fills the window and
// the panels stand in a column beside it. A panel that doesn't fit there goes under the room, and
// in a narrow window they all do.
Places arrange(float width, float height);

} // namespace orrery::ui::sample
