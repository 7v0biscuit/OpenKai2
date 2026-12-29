// SPDX-License-Identifier: GPL-3.0-only
#include "fight_bridge.h"
#include <algorithm>
#include <cmath>

namespace openkai2::fight_bridge {
namespace {

constexpr std::array<int16_t, 53> budokai2_fighters{0,  2,  3,  7,  10, 8,  11, 12, 13, 18, 19, 20, 21, 20, 21, 27, 28, 29,
                                                    30, 32, 33, 14, 42, 43, 5,  32, 6,  9,  4,  34, 35, 36, 37, 15, 7,  16,
                                                    6,  13, 0,  0,  16, 7,  14, 16, 37, 6,  12, 35, 35, 35, 35, 35, 35};
constexpr std::array<int16_t, 13> budokai2_stages{2, 3, 1, 0, 16, 6, 5, 7, 15, 11, 12, 16, 6};
constexpr std::array<int16_t, 25> budokai1_fighters{0,  2,  3,  7,  10, 8,  11, 12, 13, 18, 19, 20, 21,
                                                    20, 21, 27, 28, 29, 30, 32, 33, 14, 42, 43, 5};
constexpr std::array<int16_t, 17> budokai1_stages{5, 5, 4, 7, 2, 8, 1, 9, 0, 4, 14, 5, 7, 2, 8, 4, 8};
constexpr int16_t budokai3_costumes = 2;

}

const Host budokai2_host{"Budokai 2", request_bytes, request_header_bytes, request_side_bytes, side_character, side_costume, side_port,
                         current_stage, battle_pointer, battle_over, fighter_base, fighter_health, fighter_stride, battle_state,
                         battle_fighting, battle_knockout, task_first, task_end, task_next, "[BTL] MAIN",
                         budokai2_fighters.data(), budokai2_fighters.size(), budokai2_stages.data(), budokai2_stages.size()};
const Host budokai1_host{"Budokai 1", 0x80u, 0x10u, 0x30u, 0x10u, 0x11u, 0x13u,
                         0x3349f8u, 0x35e154u, 0u, 0x230u, 0x5180u, 0x6600u, 0xd03cu,
                         2u, 3u, 0x4e8fd8u, 0x4e9030u, 40u, "BTL MAIN",
                         budokai1_fighters.data(), budokai1_fighters.size(), budokai1_stages.data(), budokai1_stages.size()};

int16_t budokai3_fighter(const Host &host, uint8_t id) {
    return id < host.fighter_count ? host.fighters[id] : 0;
}

int16_t budokai3_stage(const Host &host, uint8_t id) {
    return id < host.stage_count ? host.stages[id] : 0;
}

int16_t budokai3_fighter(uint8_t budokai2) {
    return budokai3_fighter(budokai2_host, budokai2);
}

int16_t budokai3_stage(uint8_t budokai2) {
    return budokai3_stage(budokai2_host, budokai2);
}

bool computer_only(const Host &host, const uint8_t *request) {
    for (unsigned side = 0; side < 2u; ++side)
        if (int8_t(request[host.request_header + side * host.request_side + host.side_port]) >= 0) return false;
    return true;
}

bool computer_only(const uint8_t *request) {
    return computer_only(budokai2_host, request);
}

fight_link::Fight fight_from_request(const Host &host, const uint8_t *request, uint32_t stage, uint32_t id) {
    fight_link::Fight fight;
    fight.id = id;
    fight.stage = budokai3_stage(host, uint8_t(std::min<uint32_t>(stage, 0xffu)));
    for (unsigned side = 0; side < 2u; ++side) {
        const uint8_t *block = request + host.request_header + side * host.request_side;
        auto &want = fight.sides[side];
        want.character = budokai3_fighter(host, block[host.side_character]);
        want.costume = int16_t(block[host.side_costume] < budokai3_costumes ? block[host.side_costume] : 0);
        const int8_t port = int8_t(block[host.side_port]);
        want.pad = int16_t(port < 0 ? -1 : std::min<int>(port, 1));
    }
    return fight;
}

fight_link::Fight fight_from_request(const uint8_t *request, uint32_t stage, uint32_t id) {
    return fight_from_request(budokai2_host, request, stage, id);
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
