// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "launcher/layout.h"
#include <cstdint>
#include <cstdlib>
#include <limits>

namespace openkai2::launcher::ui {

enum class PadDirection { none, left, right, up, down };

constexpr PadDirection stickDirection(int x, int y) {
    constexpr int deadZone=15000;
    const int ax=x<0 ? -x : x, ay=y<0 ? -y : y;
    if (ax<deadZone && ay<deadZone) return PadDirection::none;
    if (ax>ay) return x<0 ? PadDirection::left : PadDirection::right;
    return y<0 ? PadDirection::down : PadDirection::up;
}

struct PadEvent { PadDirection direction=PadDirection::none; uint16_t pressed=0; };

class PadNavigation {
    PadDirection held=PadDirection::none;
    uint16_t buttons=0;
    uint64_t repeatAt=0;
    bool ready=false;

public:
    void reset() { *this={}; }

    PadEvent update(PadDirection direction,uint16_t actions,uint64_t now) {
        if (!ready) {
            ready=direction==PadDirection::none && !actions;
            return {};
        }

        PadEvent event{PadDirection::none,uint16_t(actions & ~buttons)};
        buttons=actions;
        if (direction==PadDirection::none) {
            held=direction;
        } else if (direction!=held) {
            held=direction;
            repeatAt=now+330;
            event.direction=direction;
        } else if (now>=repeatAt) {
            repeatAt=now+92;
            event.direction=direction;
        }
        return event;
    }
};

inline int64_t focusDistance(const Cell& from,const Cell& candidate,PadDirection direction) {
    const int64_t dx=2LL*(candidate.x-from.x)+candidate.width-from.width;
    const int64_t dy=2LL*(candidate.y-from.y)+candidate.height-from.height;
    const bool horizontal=direction==PadDirection::left || direction==PadDirection::right;
    const bool forward=direction==PadDirection::right || direction==PadDirection::down;
    const int64_t primary=(horizontal ? dx : dy)*(forward ? 1 : -1);
    if (direction==PadDirection::none || primary<=0) return std::numeric_limits<int64_t>::max();
    const int64_t across=std::abs(horizontal ? dy : dx);
    const int64_t overlap=(horizontal ? from.height+candidate.height : from.width+candidate.width);
    const int64_t gap=std::max<int64_t>(0,across-overlap);
    return primary*primary+across*across+4*gap*gap;
}

}
