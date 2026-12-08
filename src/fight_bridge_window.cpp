// SPDX-License-Identifier: GPL-3.0-only
#include "fight_bridge.h"
#include "host_audio.h"
#include "raylib.h"

namespace openkai2::fight_bridge {

void Bridge::present() {
    const bool show = !hidden_.load();
    if (show == shown_) return;
    shown_ = show;
    if (show) {
        ClearWindowState(FLAG_WINDOW_HIDDEN);
        SetWindowFocused();
    } else {
        SetWindowState(FLAG_WINDOW_HIDDEN);
    }
    set_host_audio_muted(!show);
}

}
