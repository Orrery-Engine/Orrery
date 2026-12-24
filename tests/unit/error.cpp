#include "core/error.h"

#include <doctest/doctest.h>

TEST_CASE("a result holds either a value or an error") {
    orrery::Result<int> good(7);
    CHECK(good.ok());
    CHECK(good.value() == 7);
    orrery::Result<int> bad(orrery::Error{"notFound", "light.colour", "no such object", "", ""});
    CHECK_FALSE(bad.ok());
    CHECK(bad.error().code == "notFound");
    CHECK(bad.error().path == "light.colour");
}
