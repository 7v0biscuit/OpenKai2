// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "machine_state.h"
#include <raylib.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace openkai2 {
inline void draw_instant_replay_banner(bool saving = false) {
    if (!instant_replay_playing())
        return;
    const float scale = std::max(0.75f, float(GetScreenHeight()) / 1080.0f);
    const int size = int(30.0f * scale + 0.5f), small = int(18.0f * scale + 0.5f);
    char seconds[16];
    std::snprintf(seconds, sizeof seconds, "%.1f", std::max(0.0, instant_replay_seconds_left()));
    const bool slow = instant_replay_slow_motion();
    const char *hint = saving ? (slow ? "Saving a clip. F1 normal speed, F3 ends it" : "Saving a clip. F1 slow motion, F3 ends it")
                              : (slow ? "F1 normal speed, F3 returns to the game" : "F1 slow motion, F3 returns to the game");
    const char *camera = "Arrows or right stick turn the camera, Page Up/Down zoom, Backspace resets";
    const char *label = slow ? "REPLAY  1/2" : "REPLAY";
    const float title = float(MeasureText(label, size)), count = float(MeasureText(seconds, size));
    const float pad = 14.0f * scale, dot = 9.0f * scale, gap = 12.0f * scale;
    const float width = std::max({dot * 2.0f + gap + title + gap * 2.0f + count, float(MeasureText(hint, small)), float(MeasureText(camera, small))}) + pad * 2.0f;
    const float height = float(size + small * 2) + pad * 3.0f;
    const float x = 32.0f * scale, y = 32.0f * scale;
    DrawRectangleRounded({x, y, width, height}, 0.25f, 6, Color{8, 10, 16, 200});
    const float pulse = 0.55f + 0.45f * float(std::sin(GetTime() * 5.0));
    DrawCircleV({x + pad + dot, y + pad + float(size) * 0.5f}, dot, Color{230, 40, 40, (unsigned char)(255.0f * pulse)});
    DrawText(label, int(x + pad + dot * 2.0f + gap), int(y + pad), size, Color{245, 245, 240, 245});
    DrawText(seconds, int(x + width - pad - count), int(y + pad), size, Color{255, 200, 90, 245});
    DrawText(hint, int(x + pad), int(y + pad * 1.5f + float(size)), small, Color{200, 205, 215, 220});
    DrawText(camera, int(x + pad), int(y + pad * 2.0f + float(size + small)), small, Color{200, 205, 215, 220});
}
}
