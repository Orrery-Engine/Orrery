#pragma once
// DirectWrite in place of stb_truetype, as a font loader for Dear ImGui.
#include <imgui.h>
#include <string>
#include <vector>

// One font at one exact size. Dear ImGui rounds sizes to whole pixels, and 13 at 150% is 19.5.
struct Cut {
    const wchar_t* family;
    int weight;
    float pixels;
    // How far right of a whole pixel the letters are drawn, for text that lands between pixels.
    float shift = 0;
    // How bright the letters will be, from 0 to 1. Bright ones on the dark are drawn heavier.
    float light = 1;
};

namespace loader {
    ImFont* add(ImFontAtlas* atlas, const Cut& cut);
    // How far each character moves the next one along, kerned and with tabular figures.
    std::vector<float> advances(const Cut& cut, const std::wstring& words);
}
