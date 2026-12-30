// SPDX-License-Identifier: GPL-3.0-only
#include "fight_bridge.h"
#include <algorithm>
#include <cmath>

namespace openkai2::fight_bridge {
namespace {

constexpr std::array<int16_t, 53> fighters{0,  2,  3,  7,  10, 8,  11, 12, 13, 18, 19, 20, 21, 20, 21, 27, 28, 29,
                                           30, 32, 33, 14, 42, 43, 5,  32, 6,  9,  4,  34, 35, 36, 37, 15, 7,  16,
                                           6,  13, 0,  0,  16, 7,  14, 16, 37, 6,  12, 35, 35, 35, 35, 35, 35};
constexpr std::array<int16_t, 13> stages{2, 3, 1, 0, 16, 6, 5, 7, 15, 11, 12, 16, 6};
constexpr int16_t budokai3_costumes = 2;

}

int16_t budokai3_fighter(uint8_t budokai2) {
    return budokai2 < fighters.size() ? fighters[budokai2] : 0;
}

int16_t budokai3_stage(uint8_t budokai2) {
    return budokai2 < stages.size() ? stages[budokai2] : 0;
}

bool computer_only(const uint8_t *request) {
    for (unsigned side = 0; side < 2u; ++side)
        if (int8_t(request[request_header_bytes + side * request_side_bytes + side_port]) >= 0) return false;
    return true;
}

fight_link::Fight fight_from_request(const uint8_t *request, uint32_t stage, uint32_t id) {
    fight_link::Fight fight;
    fight.id = id;
    fight.stage = budokai3_stage(uint8_t(std::min<uint32_t>(stage, 0xffu)));
    for (unsigned side = 0; side < 2u; ++side) {
        const uint8_t *block = request + request_header_bytes + side * request_side_bytes;
        auto &want = fight.sides[side];
        want.character = budokai3_fighter(block[side_character]);
        want.costume = int16_t(block[side_costume] < budokai3_costumes ? block[side_costume] : 0);
        const int8_t port = int8_t(block[side_port]);
        want.pad = int16_t(port < 0 ? -1 : std::min<int>(port, 1));
    }
    return fight;
}

std::array<float, 2> settled_health(const fight_link::Outcome &outcome, const std::array<Health, 2> &budokai2) {
    std::array<float, 2> settled{};
    for (unsigned side = 0; side < 2u; ++side) {
        if (outcome.winner != int(side)) continue;
        const float share = outcome.limit[side] > 0.0f ? std::clamp(outcome.health[side] / outcome.limit[side], 0.0f, 1.0f) : 1.0f;
        settled[side] = std::max(1.0f, std::round(budokai2[side].limit * share));
    }
    return settled;
}

std::array<bool, 2> losers(const fight_link::Outcome &outcome) {
    return {outcome.winner != 0, outcome.winner != 1};
}

std::string quote_argument(const std::string &argument) {
    if (!argument.empty() && argument.find_first_of(" \t\"") == std::string::npos) return argument;
    std::string quoted = "\"";
    unsigned slashes = 0;
    for (const char c : argument) {
        if (c == '\\') {
            ++slashes;
            continue;
        }
        quoted.append(c == '"' ? slashes * 2u + 1u : slashes, '\\');
        slashes = 0;
        quoted += c;
    }
    quoted.append(slashes * 2u, '\\');
    return quoted + "\"";
}

}
