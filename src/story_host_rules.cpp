// SPDX-License-Identifier: GPL-3.0-only
#include "story_host.h"
#include "input_bindings.h"

namespace openkai2::story_host {
namespace {
constexpr unsigned boot_wait = 90u, open_wait = 30u, pulse_period = 24u, pulse_frames = 6u;

bool pulse(unsigned frames, unsigned wait) {
    return frames >= wait && frames % pulse_period < pulse_frames;
}
}

Step advance(Stage stage, const View &view, unsigned frames, bool wanted) {
    Step step{stage};
    switch (stage) {
    case Stage::off:
        break;
    case Stage::booting:
        if (view.title || view.menu) step.stage = Stage::parked;
        else if (pulse(frames, boot_wait)) step.press = input::pad_masks[input::Start];
        break;
    case Stage::parked:
        if (wanted) step.stage = Stage::opening;
        break;
    case Stage::opening:
        if (view.dragon_world) step.stage = Stage::story;
        else if (view.press_start && !view.title && pulse(frames, 0)) step.press = input::pad_masks[input::Start];
        else if (view.menu && pulse(frames, open_wait)) step.press = input::pad_masks[input::Cross];
        break;
    case Stage::story:
        if ((view.menu || view.title || view.press_start) && !view.dragon_world) {
            step.stage = Stage::parked;
            step.announce = true;
        }
        break;
    }
    return step;
}

}
