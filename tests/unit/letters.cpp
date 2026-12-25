#include "editor/letters.h"

#include <doctest/doctest.h>

#include <string>

using namespace orrery::editor;


TEST_CASE("only the 26 capitals are made small") {
    // The neighbours of A and Z in ASCII, then a digit, a space and an underscore.
    CHECK(lowered("AZ@[ 09_AZaz") == "az@[ 09_azaz");
    CHECK(lowered("") == "");
}


TEST_CASE("an accented capital stays as it is while the rest are made small") {
    // A capital E with an acute accent, whose two bytes are c3 and 89.
    std::string accented = "\xc3\x89";

    CHECK(lowered(accented + "CLAIR") == accented + "clair");
}
