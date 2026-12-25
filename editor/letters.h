// The lowering of letters that the editor's lists share.
#pragma once

#include <string>
#include <string_view>

namespace orrery::editor {

// The text with A to Z made small. It knows the 26 letters and nothing else, so every other byte
// stays as it is. They're written out because std::tolower goes by the machine's locale and can't
// take a negative char.
inline std::string lowered(std::string_view text) {
    std::string small(text);

    for (char& letter : small) {
        if (letter >= 'A' && letter <= 'Z') {
            letter = static_cast<char>(letter - 'A' + 'a');
        }
    }

    return small;
}

} // namespace orrery::editor
