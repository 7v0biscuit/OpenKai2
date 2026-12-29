// SPDX-License-Identifier: GPL-3.0-only
#include "fight_screen.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#ifdef _WIN32
#include <process.h>
#define getpid _getpid
#else
#include <unistd.h>
#endif

using namespace openkai2::fight_screen;

namespace {
int failures = 0;
void check(bool ok, const char *what) {
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

std::vector<uint8_t> pattern(uint32_t width, uint32_t height, uint8_t seed) {
    std::vector<uint8_t> pixels(size_t(width) * height * 4u);
    for (size_t i = 0; i < pixels.size(); ++i) pixels[i] = uint8_t(i * 7u + seed);
    return pixels;
}
}

int main() {
    const std::string name = region_name(Role::fights, (unsigned long)getpid() + 7000000ul);
    {
        Region missing;
        check(!missing.open(name), "a region that was never made cannot be opened");
    }
    Region host;
    check(host.create(name), "the host makes the shared screen");
    Region second;
    check(!second.create(name), "a second host cannot take the same name");
    Region guest;
    check(guest.open(name), "the engine opens the shared screen");

    std::vector<uint8_t> out;
    uint32_t width = 0, height = 0;
    uint64_t shown = 0;
    check(!host.take(out, width, height, shown), "nothing is shown before the first frame");

    const auto first = pattern(640, 448, 1);
    guest.publish(first.data(), 640, 448, true);
    check(host.take(out, width, height, shown), "the host takes the first frame");
    check(width == 640 && height == 448 && out == first, "the first frame arrives whole");
    check(host.widescreen(), "the widescreen flag comes with the frame");
    check(!host.take(out, width, height, shown), "the same frame is not taken twice");

    const auto second_frame = pattern(1280, 896, 2), third = pattern(1280, 896, 3);
    guest.publish(second_frame.data(), 1280, 896, false);
    guest.publish(third.data(), 1280, 896, false);
    check(host.take(out, width, height, shown), "the host takes a newer frame");
    check(width == 1280 && height == 896 && out == third, "the newest of two frames is shown");
    check(!host.widescreen(), "the widescreen flag follows the newest frame");

    const auto large = pattern(16, 16, 4);
    guest.publish(large.data(), max_width + 1u, 16, false);
    check(!host.take(out, width, height, shown), "frames wider than the shared screen are dropped");

    check(!host.serving() && !guest.wanted(), "nothing is serving or wanted at first");
    guest.set_serving(true);
    host.set_wanted(true);
    check(host.serving() && guest.wanted(), "serving and wanted reach the other side");

    uint8_t packet[packet_bytes] = {};
    check(!guest.read_input(0, packet), "no input before the host sends any");
    std::array<std::array<uint8_t, packet_bytes>, 2> packets{};
    for (unsigned port = 0; port < 2; ++port)
        for (size_t i = 0; i < packet_bytes; ++i) packets[port][i] = uint8_t(port * 100u + i);
    host.write_input(packets);
    check(guest.read_input(0, packet) && packet[5] == 5u, "port 1 input reaches the engine");
    check(guest.read_input(1, packet) && packet[5] == 105u, "port 2 input reaches the engine");
    check(!guest.read_input(2, packet), "only two ports are shared");

    guest.close();
    host.close();
    Region late;
    check(!late.open(name), "the shared screen is gone once the host closes it");
    if (failures) return EXIT_FAILURE;
    std::puts("fight screen checks passed");
    return EXIT_SUCCESS;
}
