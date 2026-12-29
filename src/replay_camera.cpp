// SPDX-License-Identifier: GPL-3.0-only
#include "replay_camera.h"
#include "fight_screen.h"
#include "machine_state.h"
#include "ps2_runtime.h"
#include <raylib.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <iostream>

namespace openkai2 {
namespace {
constexpr float turn_speed = 1.6f, tilt_speed = 1.0f, zoom_speed = 1.2f, stick_dead_zone = 0.25f;

PS2Runtime::RecompiledFunction originalSetView = nullptr;
uint32_t focusOffset = 0;
CameraLayout focusLayout = CameraLayout::eye_then_target;
std::atomic<float> yaw{0.0f}, pitch{0.0f}, zoom{1.0f};
std::atomic<bool> announced{false};

void setView(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const uint32_t at = getRegU32(context, 4) & 0x1ffffffu;
    const CameraTurn turn{yaw.load(std::memory_order_relaxed), pitch.load(std::memory_order_relaxed), zoom.load(std::memory_order_relaxed)};
    if (!at || (at & 15u) || at > PS2_RAM_SIZE - focusOffset - 0x20u || turn.still() || !instant_replay_playing()) {
        originalSetView(memory, context, runtime);
        return;
    }
    float view[16], after[8], eye[4], target[4];
    std::memcpy(view, memory + at, sizeof view);
    std::memcpy(after, memory + at + focusOffset, sizeof after);
    if (!replay_camera::find_focus(view, after, focusLayout, eye, target)) {
        originalSetView(memory, context, runtime);
        return;
    }
    uint8_t kept[sizeof view];
    std::memcpy(kept, memory + at, sizeof kept);
    replay_camera::orbit(view, eye, target, turn);
    std::memcpy(memory + at, view, sizeof view);
    originalSetView(memory, context, runtime);
    std::memcpy(memory + at, kept, sizeof kept);
    if (!announced.exchange(true))
        std::cout << "[replay] camera turned around the fight at 0x" << std::hex << at << std::dec << std::endl;
}

void reset() {
    yaw.store(0.0f, std::memory_order_relaxed);
    pitch.store(0.0f, std::memory_order_relaxed);
    zoom.store(1.0f, std::memory_order_relaxed);
}

float stick(float value) { return std::fabs(value) < stick_dead_zone ? 0.0f : value; }
}

void install_replay_camera(PS2Runtime &runtime, uint32_t set_view, uint32_t focus_offset, CameraLayout layout) {
    focusOffset = focus_offset;
    focusLayout = layout;
    originalSetView = runtime.lookupFunction(set_view);
    if (!originalSetView || !runtime.replaceFunction(set_view, setView)) {
        originalSetView = nullptr;
        std::cerr << "[replay] the replay camera is unavailable in this game" << std::endl;
    }
}

void update_replay_camera() {
    if (!instant_replay_playing()) {
        reset();
        if (announced.exchange(false, std::memory_order_relaxed))
            std::cout << "[replay] the camera was turned, so the replay's drawing data no longer matches the game" << std::endl;
        return;
    }
    const bool pad = IsGamepadAvailable(0);
    if (fight_screen::key_pressed(KEY_BACKSPACE) || (pad && IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_THUMB))) {
        reset();
        return;
    }
    float across = float(fight_screen::key_down(KEY_RIGHT)) - float(fight_screen::key_down(KEY_LEFT));
    float upward = float(fight_screen::key_down(KEY_UP)) - float(fight_screen::key_down(KEY_DOWN));
    float farther = float(fight_screen::key_down(KEY_PAGE_DOWN)) - float(fight_screen::key_down(KEY_PAGE_UP));
    if (pad) {
        across += stick(GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_X));
        upward -= stick(GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_Y));
        farther += float(IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_TRIGGER_1)) - float(IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_TRIGGER_1));
    }
    if (across == 0.0f && upward == 0.0f && farther == 0.0f)
        return;
    const float step = std::min(GetFrameTime(), 0.1f);
    yaw.store(std::remainder(yaw.load(std::memory_order_relaxed) + across * turn_speed * step, 6.2831853f), std::memory_order_relaxed);
    pitch.store(std::clamp(pitch.load(std::memory_order_relaxed) + upward * tilt_speed * step, replay_camera::lowest_elevation - 0.3f, replay_camera::highest_elevation), std::memory_order_relaxed);
    zoom.store(std::clamp(zoom.load(std::memory_order_relaxed) * std::exp(farther * zoom_speed * step), replay_camera::nearest, replay_camera::farthest),
               std::memory_order_relaxed);
}

}
