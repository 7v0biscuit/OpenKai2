// SPDX-License-Identifier: GPL-3.0-only
#include "fight_bridge.h"
#include "fight_screen.h"
#include "host_audio.h"
#include "input_bindings.h"
#include "raylib.h"
#include "story_host.h"
#include <chrono>
#include <thread>

namespace openkai2::fight_bridge {

namespace {
constexpr int parked_present_ms = 50;
}

void start_hidden() {
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
}

void Bridge::present() {
    auto &story = story_host::active();
    const bool show = !hidden_.load() && !story.hidden();
    if (fight_screen::host_active()) {
        fight_screen::host_frame(!show);
        if (show == shown_) return;
        shown_ = show;
        input::set_blocked(!show);
        set_host_audio_muted(!show);
        return;
    }
    if (!show && story.parked()) std::this_thread::sleep_for(std::chrono::milliseconds(parked_present_ms));
    if (show == shown_) return;
    shown_ = show;
    if (show) {
        ClearWindowState(FLAG_WINDOW_HIDDEN);
        SetWindowFocused();
    } else {
        SetWindowState(FLAG_WINDOW_HIDDEN);
    }
    input::set_blocked(!show);
    set_host_audio_muted(!show);
}

}
