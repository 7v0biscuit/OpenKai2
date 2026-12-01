// SPDX-License-Identifier: GPL-3.0-only
#include "budokai15.h"
#include "ps2_runtime.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace openkai2 {
namespace {
constexpr uint32_t pad_read = 0x10afd8u, apply_hits = 0x19e510u, change_health = 0x1acda0u, choose_action = 0x1a7520u;
constexpr uint32_t battle_pointer = 0x35e154u, first_player = 0x230u, player_stride = 0x6600u;
constexpr uint32_t root = 0x0u, pending_hit = 0x648cu, health = 0x4f50u, health_max = 0x4f54u, ki = 0x4f58u, ki_max = 0x4f5cu, action = 0x65bfu;
constexpr uint16_t button_l2 = 0x0100u, button_l1 = 0x0400u, button_guard = 0x4000u;
constexpr float ki_bar = 100.0f, hyper_entry = 3.0f * ki_bar, hyper_drain = ki_bar / 120.0f;
constexpr float teleport_cost = ki_bar, hyper_teleport_cost = 0.5f * ki_bar, teleport_distance = 12.0f;
constexpr float hyper_attack = 1.25f, hyper_defence = 0.8f;
constexpr unsigned counter_window = 8u;
constexpr int8_t action_idle = 0, action_charge = 4;

struct Fighter {
    uint16_t held = 0, pressed = 0;
    unsigned guardAge = ~0u;
    bool hyper = false;
};

Fighter fighters[2];
PS2Runtime::RecompiledFunction originalPadRead = nullptr, originalApplyHits = nullptr, originalChangeHealth = nullptr;
PS2Runtime::RecompiledFunction originalChooseAction = nullptr;

uint32_t battle(const uint8_t *memory) {
    uint32_t work = 0;
    std::memcpy(&work, memory + battle_pointer, 4);
    work &= 0x1ffffffu;
    return work >= 0x100000u && work + first_player + 2u * player_stride <= PS2_RAM_SIZE ? work : 0u;
}

float readFloat(const uint8_t *memory, uint32_t address) {
    float value = 0.0f;
    std::memcpy(&value, memory + address, 4);
    return value;
}

void writeFloat(uint8_t *memory, uint32_t address, float value) { std::memcpy(memory + address, &value, 4); }

int playerIndex(const uint8_t *memory, uint32_t player) {
    const uint32_t work = battle(memory);
    if (!work) return -1;
    if (player == work + first_player) return 0;
    if (player == work + first_player + player_stride) return 1;
    return -1;
}

bool fighting(const uint8_t *memory, uint32_t player) {
    const float max = readFloat(memory, player + health_max);
    return std::isfinite(max) && max > 0.0f && readFloat(memory, player + health) > 0.0f;
}

void readPad(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const uint32_t port = getRegU32(context, 4), data = getRegU32(context, 6) & 0x1ffffffu;
    originalPadRead(memory, context, runtime);
    if (port > 1u || getRegU32(context, 2) != 1u || data > PS2_RAM_SIZE - 4u) return;
    uint16_t raw = 0;
    std::memcpy(&raw, memory + data + 2u, 2);
    const uint16_t held = uint16_t(~raw);
    Fighter &fighter = fighters[port];
    fighter.pressed |= uint16_t(held & ~fighter.held);
    fighter.held = held;
}

void chooseAction(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const uint32_t player = getRegU32(context, 4) & 0x1ffffffu;
    originalChooseAction(memory, context, runtime);
    const int index = playerIndex(memory, player);
    if (index < 0 || !fighting(memory, player)) return;
    const int32_t wish = int32_t(getRegU32(context, 2));
    const int8_t state = int8_t(memory[player + action]);
    const bool wanted = fighters[index].held & button_l2;
    if (wanted && (wish < 0 || wish == action_idle) && (state == action_idle || state == action_charge) &&
        readFloat(memory, player + ki) < readFloat(memory, player + ki_max))
        setReturnS32(context, action_charge);
    else if (!wanted && state == action_charge && wish < 0)
        setReturnS32(context, action_idle);
}

void teleportBehind(uint8_t *memory, uint32_t defender, uint32_t attacker) {
    const float ax = readFloat(memory, attacker + root), az = readFloat(memory, attacker + root + 8u);
    const float dx = ax - readFloat(memory, defender + root), dz = az - readFloat(memory, defender + root + 8u);
    const float length = std::sqrt(dx * dx + dz * dz);
    if (!std::isfinite(length) || length < 1e-3f) return;
    writeFloat(memory, defender + root, ax + dx / length * teleport_distance);
    writeFloat(memory, defender + root + 8u, az + dz / length * teleport_distance);
}

void updateFighter(uint8_t *memory, int index, uint32_t player) {
    Fighter &fighter = fighters[index];
    if (!fighting(memory, player)) {
        fighter = Fighter{fighter.held, 0u, ~0u, false};
        return;
    }
    const uint16_t pressed = fighter.pressed;
    fighter.pressed = 0;
    fighter.guardAge = pressed & button_guard ? 0u : std::min(fighter.guardAge + 1u, ~0u - 1u);
    float energy = readFloat(memory, player + ki);
    if (!fighter.hyper && pressed & button_l1 && energy >= hyper_entry) {
        fighter.hyper = true;
        std::cout << "[budokai1.5] player " << index + 1 << " enters Hyper Mode" << std::endl;
    }
    if (fighter.hyper) {
        energy = std::max(0.0f, energy - hyper_drain);
        writeFloat(memory, player + ki, energy);
        if (energy <= 0.0f) {
            fighter.hyper = false;
            std::cout << "[budokai1.5] player " << index + 1 << " leaves Hyper Mode" << std::endl;
        }
    }
    int16_t hit = 0;
    std::memcpy(&hit, memory + player + pending_hit, 2);
    const float cost = fighter.hyper ? hyper_teleport_cost : teleport_cost;
    if (hit && fighter.guardAge < counter_window && energy >= cost) {
        const int16_t none = 0;
        std::memcpy(memory + player + pending_hit, &none, 2);
        if (const uint32_t work = battle(memory)) teleportBehind(memory, player, work + first_player + (index ? 0u : player_stride));
        writeFloat(memory, player + ki, energy - cost);
        fighter.guardAge = ~0u - 1u;
        std::cout << "[budokai1.5] player " << index + 1 << " teleport counter" << std::endl;
    }
}

void applyHits(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const uint32_t player = getRegU32(context, 4) & 0x1ffffffu;
    if (const int index = playerIndex(memory, player); index >= 0) updateFighter(memory, index, player);
    originalApplyHits(memory, context, runtime);
}

void changeHealth(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const uint32_t player = getRegU32(context, 4) & 0x1ffffffu;
    const int32_t amount = int32_t(getRegU32(context, 5));
    if (const int index = playerIndex(memory, player); index >= 0 && amount > 0) {
        float scale = 1.0f;
        if (fighters[index ^ 1].hyper) scale *= hyper_attack;
        if (fighters[index].hyper) scale *= hyper_defence;
        if (scale != 1.0f) SET_GPR_U32(context, 5, uint32_t(std::max(1, int32_t(std::lround(amount * scale)))));
    }
    originalChangeHealth(memory, context, runtime);
}
}

void install_budokai15(PS2Runtime &runtime) {
    originalPadRead = runtime.lookupFunction(pad_read);
    originalApplyHits = runtime.lookupFunction(apply_hits);
    originalChangeHealth = runtime.lookupFunction(change_health);
    originalChooseAction = runtime.lookupFunction(choose_action);
    if (!originalPadRead || !originalApplyHits || !originalChangeHealth || !originalChooseAction || !runtime.replaceFunction(pad_read, readPad) ||
        !runtime.replaceFunction(apply_hits, applyHits) || !runtime.replaceFunction(change_health, changeHealth) ||
        !runtime.replaceFunction(choose_action, chooseAction))
        throw std::runtime_error("Cannot bind the Budokai 1.5 battle rules");
    std::cout << "[budokai1.5] ki charging, Hyper Mode and teleport counters enabled" << std::endl;
}

}
