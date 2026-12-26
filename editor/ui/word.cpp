// Finding a word in some text, for a double click.
#include "ui/word.h"

#include <imgui_internal.h>

#include <cwctype>
#include <vector>

namespace orrery::ui {

// One letter, and the bytes it takes.
struct Letter {
    unsigned code = 0;
    Span bytes;
};


int word::before(const std::string& words, int byte) {
    if (byte <= 0) {
        return 0;
    }

    int start = byte - 1;
    // The bytes that carry a letter on are those from 0x80 to 0xBF.
    while (start > 0 && (static_cast<unsigned char>(words[size_t(start)]) & 0xC0) == 0x80) {
        start--;
    }

    return start;
}


Span word::around(const std::string& words, int byte) {
    std::vector<Letter> letters;
    size_t under = 0;

    for (int from = 0; from < int(words.size());) {
        Letter letter;
        int length = ImTextCharFromUtf8(&letter.code, words.c_str() + from, nullptr);
        letter.bytes = {from, from + length};

        if (from <= byte) {
            under = letters.size();
        }
        letters.push_back(letter);
        from += length;
    }

    if (letters.empty()) {
        return {};
    }

    auto figure = [&](size_t index) { return index < letters.size() && letters[index].code >= '0' && letters[index].code <= '9'; };
    auto joins = [&](size_t index) {
        unsigned code = letters[index].code;
        bool point = code == '.' && index > 0 && figure(index - 1) && figure(index + 1);
        return point || code == '_' || std::iswalnum(wint_t(code)) != 0;
    };

    size_t first = under;
    size_t last = under;

    if (joins(under)) {
        while (first > 0 && joins(first - 1)) {
            first--;
        }
        while (last + 1 < letters.size() && joins(last + 1)) {
            last++;
        }
    }

    return {letters[first].bytes.from, letters[last].bytes.to};
}

} // namespace orrery::ui
