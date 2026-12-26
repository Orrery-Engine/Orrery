// A line of words that can be written over, such as a name. It looks like plain words until the
// pointer is over it.
#pragma once

#include "ui/controls/control.h"
#include "ui/text.h"

#include <optional>
#include <string>

namespace orrery::ui::words {

// Draws the words in a field this size, from a little inside its left side. Gives back what they
// were changed to, once somebody has finished typing. That can be nothing at all, which the panel
// may refuse.
std::optional<std::string> draw(const Pen& pen, const char* name, const Box& box, Style style, const std::string& value);

} // namespace orrery::ui::words
