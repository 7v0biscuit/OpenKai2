// SPDX-License-Identifier: GPL-3.0-only
#include "fight_screen.h"
#include "graphics_settings.h"
#include "input_bindings.h"
#include "raylib.h"
#include <chrono>
#include <iterator>
#include <cstring>
#include <iostream>

namespace openkai2::fight_screen {

namespace {
constexpr int pressed_keys[] = {KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_F5, KEY_F6, KEY_F9, KEY_BACKSPACE};
constexpr int held_keys[] = {KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN, KEY_PAGE_UP, KEY_PAGE_DOWN};
uint32_t guestPressed = 0, guestHeld = 0;

template <size_t count> int key_bit(const int (&keys)[count], int key) {
    for (size_t i = 0; i < count; ++i)
        if (keys[i] == key) return int(i);
    return -1;
}

Region hostRegions[2];
bool hostOn = false, hostWanted = false, hostEmbedded = false, hostBlack = false;
uint64_t hostShown[2] = {0, 0}, hostFrames = 0;

Region guestRegion;
std::atomic<bool> guestServing{false};
}

bool host_start() {
    if (hostOn) return true;
    const unsigned long process = current_process();
    const auto stamp = (unsigned long)(std::chrono::steady_clock::now().time_since_epoch().count() & 0xffffffu);
    for (unsigned role = 0; role < 2u; ++role) {
        if (!hostRegions[role].create(region_name(Role(role), process) + "-" + std::to_string(stamp))) {
            for (auto &region : hostRegions) region.close();
            std::cout << "[fight-screen] cannot share the Budokai 3 screen; it opens in its own window" << std::endl;
            return false;
        }
    }
    hostOn = true;
    std::cout << "[fight-screen] Budokai 3 shows inside this window" << std::endl;
    return true;
}

bool host_active() { return hostOn; }

std::string host_argument(Role role) {
    return hostOn ? "--screen=" + hostRegions[unsigned(role)].name() : std::string();
}

void host_frame(bool wanted) {
    if (!hostOn) return;
    hostWanted = wanted;
    for (auto &region : hostRegions) region.set_wanted(wanted);
    if (!wanted) return;
    std::array<std::array<uint8_t, packet_bytes>, 2> packets{};
    for (int port = 0; port < 2; ++port) input::sample(port, packets[size_t(port)].data(), true);
    for (auto &region : hostRegions) region.write_input(packets);
    uint32_t pressed = 0, held = 0;
    for (size_t i = 0; i < std::size(pressed_keys); ++i)
        if (IsKeyPressed(pressed_keys[i])) pressed |= 1u << i;
    for (size_t i = 0; i < std::size(held_keys); ++i)
        if (IsKeyDown(held_keys[i])) held |= 1u << i;
    for (auto &region : hostRegions) {
        if (region.serving()) region.add_keys(pressed, held);
        else region.add_keys(0u, 0u);
    }
}

std::string host_take_notice() {
    if (!hostOn) return {};
    for (auto &region : hostRegions)
        if (auto text = region.take_notice(); !text.empty()) return text;
    return {};
}

bool host_showing() { return hostOn && hostWanted; }

uint64_t host_frames() { return hostFrames; }

Frame host_take(std::vector<uint8_t> &pixels, uint32_t &width, uint32_t &height) {
    if (!hostOn || !hostWanted) {
        if (hostEmbedded) set_widescreen_scene_override(-1);
        hostEmbedded = false;
        hostBlack = false;
        return Frame::off;
    }
    hostEmbedded = true;
    for (unsigned role : {unsigned(Role::fights), unsigned(Role::story)}) {
        const auto &region = hostRegions[role];
        if (!region.serving()) continue;
        if (!region.take(pixels, width, height, hostShown[role])) return Frame::same;
        hostBlack = false;
        ++hostFrames;
        set_widescreen_scene_override(region.widescreen() ? 1 : 0);
        return Frame::fresh;
    }
    if (hostBlack) return Frame::same;
    hostBlack = true;
    width = 640u;
    height = 448u;
    pixels.assign(size_t(width) * size_t(height) * 4u, 0u);
    for (size_t i = 3; i < pixels.size(); i += 4u) pixels[i] = 255u;
    set_widescreen_scene_override(-1);
    return Frame::black;
}

void host_stop() {
    for (auto &region : hostRegions) region.close();
    hostOn = false;
}

bool guest_open(const std::string &name) {
    if (!guestRegion.open(name)) {
        std::cout << "[fight-screen] cannot open the shared screen " << name << std::endl;
        return false;
    }
    std::cout << "[fight-screen] showing inside the host game's window" << std::endl;
    return true;
}

bool guest_active() { return guestRegion.valid(); }

void guest_poll_keys() {
    if (!guestRegion.valid()) return;
    const uint32_t pressed = guestRegion.take_pressed();
    const bool serving = guestServing.load(std::memory_order_relaxed);
    guestPressed = serving ? pressed : 0u;
    guestHeld = serving ? guestRegion.held() : 0u;
}

void guest_notice(const std::string &text) {
    if (guestRegion.valid()) guestRegion.post_notice(text);
}

bool key_pressed(int key) {
    if (IsKeyPressed(key)) return true;
    const int bit = key_bit(pressed_keys, key);
    return bit >= 0 && (guestPressed >> bit & 1u);
}

bool key_down(int key) {
    if (IsKeyDown(key)) return true;
    const int bit = key_bit(held_keys, key);
    return bit >= 0 && (guestHeld >> bit & 1u);
}

void guest_serving(bool serving) {
    guestServing.store(serving, std::memory_order_relaxed);
    guestRegion.set_serving(serving);
}

void guest_publish(const uint8_t *rgba, uint32_t width, uint32_t height) {
    if (!guestRegion.valid() || !guestServing.load(std::memory_order_relaxed)) return;
    guestRegion.publish(rgba, width, height, widescreen_scene_active());
}

bool guest_input(int port, uint8_t *packet) {
    if (!guestRegion.valid()) return false;
    if (!guestServing.load(std::memory_order_relaxed) || !guestRegion.wanted()) {
        std::memset(packet, 0, packet_bytes);
        packet[0] = 0x01;
        packet[1] = 0x73;
        packet[2] = packet[3] = 0xff;
        packet[4] = packet[5] = packet[6] = packet[7] = 0x80;
        return true;
    }
    static uint8_t last[2][packet_bytes] = {};
    static bool held[2] = {false, false};
    const size_t slot = port == 1 ? 1u : 0u;
    if (guestRegion.read_input(port, packet)) {
        std::memcpy(last[slot], packet, packet_bytes);
        held[slot] = true;
    } else if (held[slot]) {
        std::memcpy(packet, last[slot], packet_bytes);
    } else {
        std::memset(packet, 0, packet_bytes);
        packet[0] = 0x01;
        packet[1] = 0x73;
        packet[2] = packet[3] = 0xff;
        packet[4] = packet[5] = packet[6] = packet[7] = 0x80;
    }
    return true;
}

}
