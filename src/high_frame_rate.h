// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <functional>
#include <string>

class PS2Runtime;

namespace openkai2 {

struct HighFrameRateGame {
    uint32_t scheduler = 0;
    uint32_t taskHead = 0;
    uint32_t taskSentinel = 0;
    uint32_t battlePointer = 0;
    uint32_t battleBytes = 0;
    uint32_t frameStep = 0;
    std::string battleTask = "[BTL] MAIN";
    std::function<float(const uint8_t *)> frameUnit;
    std::function<bool(const char *name, uint32_t flags)> drawTask;
};

bool high_frame_rate_blends(float before, float after);
unsigned high_frame_rate_limit(unsigned requested, const std::string &fpsLimit);
void install_high_frame_rate(PS2Runtime &runtime, HighFrameRateGame game, unsigned rate);
bool high_frame_rate_drawing();
bool has_battle_task(const uint8_t *memory, const HighFrameRateGame &game);
void reset_high_frame_rate();

}
