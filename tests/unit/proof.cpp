// Breaks the build on purpose, to see CI turn it away. This branch never merges.
#include <doctest/doctest.h>

#include <filesystem>
#include <process.h>

TEST_CASE("a lamp that's off is reported as on, so the build fails") {
    bool on = false;
    CHECK(on);
}

TEST_CASE("a case that skips itself is named in the summary") {
    MESSAGE("skipped: it's here to be counted");
    return;
}

// ping stands in for the hub, which this branch hasn't got, and 300 pings last about five minutes. Start-Process is what
// keeps it off ctest's output pipe: a child that holds the pipe would keep ctest waiting until the ping ended.
TEST_CASE("a program called orrery-hub is left running") {
    std::filesystem::copy_file("C:/Windows/System32/PING.EXE", "orrery-hub.exe", std::filesystem::copy_options::overwrite_existing);
    auto started = _spawnlp(_P_WAIT, "powershell", "powershell", "-NoProfile", "-Command",
                            "\"Start-Process -WindowStyle Hidden ./orrery-hub.exe '-n 300 127.0.0.1'\"", nullptr);
    CHECK(started == 0);
}
