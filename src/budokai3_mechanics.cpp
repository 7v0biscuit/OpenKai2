// SPDX-License-Identifier: GPL-3.0-only
#include "budokai3_mechanics.h"
#include "ps2_runtime.h"
#include "state_archive.h"
#include <raylib.h>
#include <array>
#include <atomic>
#include <string>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace openkai2 {
namespace {
struct Layout {
    const char *tag = "";
    uint32_t pad_read = 0, per_frame = 0, change_health = 0, choose_action = 0, choose_computer_action = 0, charge_aura = 0, receive_hit = 0;
    uint32_t battle_pointer = 0, first_player = 0, player_stride = 0, battle_phase = 0;
    uint32_t root = 0, pending_hit = 0, health = 0, health_max = 0, ki = 0, ki_max = 0, action = 0;
    int8_t strike = 0, follow_up = 0, special = 0;
    bool ends_dash = false;
    uint32_t incoming_hit = 0;
    int8_t down_first = 0, down_last = -1;
};
constexpr uint8_t phase_fighting = 2u;
constexpr Layout budokai1_layout{"budokai1.5", 0x10afd8u, 0x19e510u, 0x1acda0u, 0x1a7520u, 0x1d0560u, 0x1621b0u, 0u,
                                 0x35e154u, 0x230u, 0x6600u, 0xd03cu, 0x0u, 0x648cu, 0x4f50u, 0x4f54u, 0x4f58u, 0x4f5cu, 0x65bfu, 13, 14, 22, false};
constexpr Layout budokai2_layout{"budokai2.5", 0x115400u, 0x1f2060u, 0x1f0ed0u, 0x1d7db0u, 0x1d1db0u, 0u, 0x1e1020u,
                                 0x3a4cb4u, 0x210u, 0x9f50u, 0x14304u, 0x40u, 0u, 0x9c94u, 0x9c98u, 0x9c9cu, 0x9ca0u, 0xa04u, 13, 13, 13, true, 0x9d70u, 17, 21};
Layout layout;
constexpr uint16_t button_square = 0x8000u, button_triangle = 0x1000u, button_circle = 0x2000u, button_l2 = 0x0100u, button_r2 = 0x0200u, button_l1 = 0x0400u, button_guard = 0x4000u;
constexpr float ki_bar = 100.0f, hyper_entry = 3.0f * ki_bar, hyper_drain = ki_bar / 120.0f;
constexpr float teleport_cost = ki_bar, hyper_teleport_cost = 0.5f * ki_bar, teleport_distance = 12.0f;
constexpr float teleport_turn_cos = 0.5f, teleport_turn_sin = 0.8660254f;
constexpr float hyper_attack = 1.25f, hyper_defence = 0.8f;
constexpr unsigned counter_window = 8u, computer_streak = 1800u;
constexpr int8_t action_idle = 0, action_guard = 1, action_charge = 4, action_dash = 5;
constexpr float dash_speed = 3.0f, dash_stop = 14.0f, dash_cost = ki_bar / 200.0f;
constexpr float rush_range = 18.0f, rush_spacing = 10.0f;
constexpr float computer_charge_range = 40.0f, computer_hyper_at = 4.0f * ki_bar, computer_charge_until = computer_hyper_at;
constexpr unsigned computer_counter_chance = 6u, computer_rush_chance = 30u;
constexpr unsigned rush_rounds = 3u, rush_choice_frames = 120u, rush_result_frames = 50u, rush_hold_frames = 8u;
constexpr std::array<float, rush_rounds> rush_damage{150.0f, 200.0f, 300.0f};
constexpr std::array<uint16_t, 3> rush_buttons{button_square, button_triangle, button_circle};

std::atomic<bool> hyperShown[2]{};

struct Fighter {
    uint16_t held = 0, pressed = 0;
    unsigned guardAge = ~0u;
    bool hyper = false, incoming = false;
};

Fighter fighters[2];

struct Rush {
    std::atomic<bool> active{false};
    std::atomic<int> attacker{0}, round{0}, attack{-1}, guess{-1}, landed{0};
    std::atomic<unsigned> timer{0}, hold{0};
    std::atomic<bool> showing{false}, strike{false};
    float x[2]{}, z[2]{}, before = 0.0f;
} rush;
uint32_t randomState = 0x2468aceu;

int32_t rushAction(int index) {
    if (!rush.showing) return action_idle;
    if (index == rush.attacker) {
        if (!rush.strike) return action_idle;
        rush.strike = false;
        return layout.strike;
    }
    return rush.attack == rush.guess ? action_guard : action_idle;
}

uint32_t randomNumber() {
    randomState = randomState * 1664525u + 1013904223u;
    return randomState >> 16;
}

int randomChoice() { return int(randomNumber() % 3u); }

bool chance(unsigned odds) { return randomNumber() % odds == 0u; }
PS2Runtime::RecompiledFunction originalPadRead = nullptr, originalApplyHits = nullptr, originalChangeHealth = nullptr;
PS2Runtime::RecompiledFunction originalChooseAction = nullptr, originalChooseComputerAction = nullptr, originalChargeAura = nullptr, originalReceiveHit = nullptr;
bool computerPlayer[2]{}, humanPlayer[2]{};
unsigned computerStreak[2]{};

uint32_t battle(const uint8_t *memory) {
    uint32_t work = 0;
    std::memcpy(&work, memory + layout.battle_pointer, 4);
    work &= 0x1ffffffu;
    return work >= 0x100000u && work + layout.first_player + 2u * layout.player_stride <= PS2_RAM_SIZE ? work : 0u;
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
    if (player == work + layout.first_player) return 0;
    if (player == work + layout.first_player + layout.player_stride) return 1;
    return -1;
}

bool fighting(const uint8_t *memory, uint32_t player) {
    const uint32_t work = battle(memory);
    if (!work || memory[work + layout.battle_phase] != phase_fighting) return false;
    const float max = readFloat(memory, player + layout.health_max);
    return std::isfinite(max) && max > 0.0f && readFloat(memory, player + layout.health) > 0.0f;
}

void readPad(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const uint32_t port = getRegU32(context, 4), data = getRegU32(context, 6) & 0x1ffffffu;
    originalPadRead(memory, context, runtime);
    if (port > 1u || getRegU32(context, 2) != 1u || data > PS2_RAM_SIZE - 4u) return;
    uint16_t raw = 0;
    std::memcpy(&raw, memory + data + 2u, 2);
    const uint16_t held = uint16_t(~raw);
    uint16_t hidden = rush.active ? uint16_t(0xffffu) : uint16_t(raw | button_r2);
    if (rush.active && rush.showing && int(port) == rush.attacker && rush.attack >= 0 && rush.hold) {
        hidden = uint16_t(hidden & ~rush_buttons[size_t(rush.attack)]);
        rush.hold = rush.hold - 1u;
    }
    std::memcpy(memory + data + 2u, &hidden, 2);
    Fighter &fighter = fighters[port];
    fighter.pressed |= uint16_t(held & ~fighter.held);
    fighter.held = held;
}

float distanceToOpponent(const uint8_t *memory, int index, uint32_t player) {
    const uint32_t work = battle(memory);
    const uint32_t opponent = work + layout.first_player + (index ? 0u : layout.player_stride);
    return std::hypot(readFloat(memory, opponent + layout.root) - readFloat(memory, player + layout.root),
                      readFloat(memory, opponent + layout.root + 8u) - readFloat(memory, player + layout.root + 8u));
}

bool computer(int index);

bool dashing(const uint8_t *memory, int index, uint32_t player) {
    const bool wanted = fighters[index].held & button_r2 || (computer(index) && fighters[index].hyper && !rush.active);
    return wanted && readFloat(memory, player + layout.ki) >= dash_cost && distanceToOpponent(memory, index, player) > dash_stop;
}

void chooseAction(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const uint32_t player = getRegU32(context, 4) & 0x1ffffffu;
    originalChooseAction(memory, context, runtime);
    const int index = playerIndex(memory, player);
    if (index >= 0) {
        humanPlayer[index] = true;
        computerStreak[index] = 0u;
    }
    if (index < 0 || !fighting(memory, player)) return;
    if (rush.active) {
        setReturnS32(context, rushAction(index));
        return;
    }
    const int32_t wish = int32_t(getRegU32(context, 2));
    const int8_t state = int8_t(memory[player + layout.action]);
    if (dashing(memory, index, player) && (state == action_idle || state == action_dash || wish < 0 || wish == action_idle)) {
        setReturnS32(context, action_dash);
        return;
    }
    if (layout.ends_dash && state == action_dash && !dashing(memory, index, player) && (wish < 0 || wish == action_dash)) {
        setReturnS32(context, action_idle);
        return;
    }
    const bool wanted = fighters[index].held & button_l2;
    if (wanted && (wish < 0 || wish == action_idle) && (state == action_idle || state == action_charge) &&
        readFloat(memory, player + layout.ki) < readFloat(memory, player + layout.ki_max))
        setReturnS32(context, action_charge);
    else if (!wanted && state == action_charge && wish < 0)
        setReturnS32(context, action_idle);
}

bool computer(int index) { return computerPlayer[index] && !humanPlayer[index]; }

void chooseComputerAction(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const uint32_t player = getRegU32(context, 4) & 0x1ffffffu;
    const int index = playerIndex(memory, player);
    if (index >= 0) {
        computerPlayer[index] = true;
        if (++computerStreak[index] >= computer_streak) humanPlayer[index] = false;
    }
    originalChooseComputerAction(memory, context, runtime);
    if (rush.active) {
        setReturnS32(context, rushAction(index));
        return;
    }
    if (index < 0 || !fighting(memory, player)) return;
    const int32_t wish = int32_t(getRegU32(context, 2));
    const int8_t state = int8_t(memory[player + layout.action]);
    const float energy = readFloat(memory, player + layout.ki), distance = distanceToOpponent(memory, index, player);
    if (fighters[index].hyper) {
        if (dashing(memory, index, player) && (state == action_idle || state == action_guard || state == action_charge || state == action_dash ||
                                               wish < 0 || wish == action_idle || wish == action_charge))
            setReturnS32(context, action_dash);
        else if (layout.ends_dash && state == action_dash && (wish < 0 || wish == action_dash))
            setReturnS32(context, action_idle);
        else if (wish == action_charge)
            setReturnS32(context, action_idle);
        else if (state == action_charge && wish < 0)
            setReturnS32(context, action_idle);
        return;
    }
    if ((wish < 0 || wish == action_idle) && (state == action_idle || state == action_charge) && distance > computer_charge_range &&
        energy < computer_charge_until && readFloat(memory, player + layout.ki) < readFloat(memory, player + layout.ki_max))
        setReturnS32(context, action_charge);
    else if (state == action_charge && (distance < computer_charge_range * 0.6f || energy >= computer_charge_until) && wish < 0)
        setReturnS32(context, action_idle);
}

uint32_t playerAddress(const uint8_t *memory, int index) { return battle(memory) + layout.first_player + uint32_t(index) * layout.player_stride; }

void startRush(uint8_t *memory, int attacker) {
    for (int i = 0; i < 2; ++i) {
        const uint32_t player = playerAddress(memory, i);
        rush.x[i] = readFloat(memory, player + layout.root);
        rush.z[i] = readFloat(memory, player + layout.root + 8u);
    }
    const float dx = rush.x[attacker ^ 1] - rush.x[attacker], dz = rush.z[attacker ^ 1] - rush.z[attacker];
    const float length = std::max(1e-3f, std::hypot(dx, dz));
    rush.x[attacker ^ 1] = rush.x[attacker] + dx / length * rush_spacing;
    rush.z[attacker ^ 1] = rush.z[attacker] + dz / length * rush_spacing;
    rush.attacker = attacker;
    rush.round = 0;
    rush.attack = -1;
    rush.guess = -1;
    rush.landed = 0;
    rush.timer = rush_choice_frames;
    rush.showing = false;
    rush.active = true;
    fighters[attacker].pressed = 0;
    fighters[attacker ^ 1].pressed = 0;
    std::cout << "[" << layout.tag << "] player " << attacker + 1 << " starts a Dragon Rush" << std::endl;
}

int pressedChoice(uint16_t pressed) {
    for (size_t i = 0; i < rush_buttons.size(); ++i)
        if (pressed & rush_buttons[i]) return int(i);
    return -1;
}

void endRush(int attacker) {
    rush.active = false;
    fighters[attacker].hyper = false;
    std::cout << "[" << layout.tag << "] Dragon Rush ends after " << rush.landed << " hits" << std::endl;
}

void updateRush(uint8_t *memory) {
    for (int i = 0; i < 2; ++i) {
        const uint32_t player = playerAddress(memory, i);
        writeFloat(memory, player + layout.root, rush.x[i]);
        writeFloat(memory, player + layout.root + 8u, rush.z[i]);
    }
    const int attacker = rush.attacker, defender = attacker ^ 1;
    if (rush.showing) {
        if (--rush.timer) return;
        const uint32_t target = playerAddress(memory, defender);
        if (rush.attack != rush.guess)
            writeFloat(memory, target + layout.health, std::max(1.0f, rush.before - rush_damage[size_t(rush.round)]));
        if (rush.attack == rush.guess || rush.round + 1 >= int(rush_rounds)) {
            endRush(attacker);
            return;
        }
        rush.round = rush.round + 1;
        rush.attack = -1;
        rush.guess = -1;
        rush.showing = false;
        rush.timer = rush_choice_frames;
        fighters[attacker].pressed = 0;
        fighters[defender].pressed = 0;
        return;
    }
    const uint16_t attackPress = fighters[attacker].pressed, guessPress = fighters[defender].pressed;
    fighters[attacker].pressed = 0;
    fighters[defender].pressed = 0;
    if (rush.attack < 0) rush.attack = computer(attacker) ? randomChoice() : pressedChoice(attackPress);
    if (rush.guess < 0) rush.guess = computer(defender) ? randomChoice() : pressedChoice(guessPress);
    if (--rush.timer == 0) {
        if (rush.attack < 0) rush.attack = randomChoice();
        if (rush.guess < 0) rush.guess = randomChoice();
    }
    if (rush.attack < 0 || rush.guess < 0) return;
    if (rush.attack != rush.guess) rush.landed = rush.landed + 1;
    rush.before = readFloat(memory, playerAddress(memory, defender) + layout.health);
    rush.strike = true;
    rush.hold = rush_hold_frames;
    rush.showing = true;
    rush.timer = rush_result_frames;
}

void teleportAside(uint8_t *memory, uint32_t defender, uint32_t attacker) {
    const float ax = readFloat(memory, attacker + layout.root), az = readFloat(memory, attacker + layout.root + 8u);
    const float px = readFloat(memory, defender + layout.root), pz = readFloat(memory, defender + layout.root + 8u);
    const float dx = px - ax, dz = pz - az;
    const float length = std::sqrt(dx * dx + dz * dz);
    if (!std::isfinite(length) || length < 1e-3f) return;
    const float ux = dx / length, uz = dz / length, c = teleport_turn_cos, t = teleport_turn_sin;
    const float limit = std::max(std::hypot(ax, az), std::hypot(px, pz));
    const std::array<std::array<float, 2>, 4> spots{{{ax + (ux * c - uz * t) * teleport_distance, az + (uz * c + ux * t) * teleport_distance},
                                                     {ax + (ux * c + uz * t) * teleport_distance, az + (uz * c - ux * t) * teleport_distance},
                                                     {ax + ux * teleport_distance, az + uz * teleport_distance},
                                                     {px, pz}}};
    auto chosen = spots.back();
    for (const auto &spot : spots)
        if (std::hypot(spot[0], spot[1]) <= limit) {
            chosen = spot;
            break;
        }
    writeFloat(memory, defender + layout.root, chosen[0]);
    writeFloat(memory, defender + layout.root + 8u, chosen[1]);
}

bool down(const uint8_t *memory, uint32_t player) {
    const int8_t state = int8_t(memory[player + layout.action]);
    return state >= layout.down_first && state <= layout.down_last;
}

bool counter(uint8_t *memory, int index, uint32_t player) {
    Fighter &fighter = fighters[index];
    const float energy = readFloat(memory, player + layout.ki);
    const float cost = fighter.hyper ? hyper_teleport_cost : teleport_cost;
    if (down(memory, player)) return false;
    if (fighter.guardAge >= counter_window || energy < cost) return false;
    if (const uint32_t work = battle(memory)) teleportAside(memory, player, work + layout.first_player + (index ? 0u : layout.player_stride));
    writeFloat(memory, player + layout.ki, energy - cost);
    fighter.guardAge = ~0u - 1u;
    std::cout << "[" << layout.tag << "] player " << index + 1 << " teleport counter" << std::endl;
    return true;
}

void updateFighter(uint8_t *memory, int index, uint32_t player) {
    Fighter &fighter = fighters[index];
    if (!fighting(memory, player)) {
        fighter = Fighter{fighter.held, 0u, ~0u, false};
        rush.active = false;
        return;
    }
    uint16_t pressed = fighter.pressed;
    fighter.pressed = 0;
    if (computer(index)) {
        pressed = 0;
        const float energy = readFloat(memory, player + layout.ki);
        int16_t incoming = 0;
        if (layout.pending_hit) std::memcpy(&incoming, memory + player + layout.pending_hit, 2);
        const float ready = std::max(hyper_entry, std::min(computer_hyper_at, readFloat(memory, player + layout.ki_max)));
        if (!fighter.hyper && energy >= ready) pressed |= button_l1;
        if (fighter.hyper && distanceToOpponent(memory, index, player) < rush_range && chance(computer_rush_chance)) pressed |= button_l1;
        if (incoming && !fighter.incoming && chance(computer_counter_chance)) pressed |= button_guard;
        fighter.incoming = incoming != 0;
    }
    fighter.guardAge = pressed & button_guard ? 0u : std::min(fighter.guardAge + 1u, ~0u - 1u);
    float energy = readFloat(memory, player + layout.ki);
    if (rush.active) {
        fighter.pressed = pressed;
        if (index == rush.attacker) {
            const int16_t none = 0;
            if (layout.pending_hit) std::memcpy(memory + player + layout.pending_hit, &none, 2);
        } else {
            const int8_t state = int8_t(memory[player + layout.action]);
            const bool attacking = state == action_charge || state == action_dash || state == layout.strike ||
                                   state == layout.follow_up || state == layout.special;
            if (rush.showing ? attacking : state != action_idle && state != action_guard)
                memory[player + layout.action] = uint8_t(action_idle);
        }
        if (index == 1) updateRush(memory);
        return;
    }
    const int8_t state = int8_t(memory[player + layout.action]);
    const bool ready = state == action_idle || state == action_guard || state == action_charge || state == action_dash;
    const uint32_t defender = playerAddress(memory, index ^ 1);
    if (ready && fighter.hyper && pressed & button_l1 && distanceToOpponent(memory, index, player) < rush_range &&
        fighting(memory, defender) && !down(memory, defender)) {
        startRush(memory, index);
        return;
    }
    if (ready && !fighter.hyper && pressed & button_l1 && energy >= hyper_entry) {
        fighter.hyper = true;
        std::cout << "[" << layout.tag << "] player " << index + 1 << " enters Hyper Mode" << std::endl;
    }
    if (fighter.hyper) {
        energy = std::max(0.0f, energy - hyper_drain);
        writeFloat(memory, player + layout.ki, energy);
        if (energy <= 0.0f) {
            fighter.hyper = false;
            std::cout << "[" << layout.tag << "] player " << index + 1 << " leaves Hyper Mode" << std::endl;
        }
    }
    if (state == action_dash && dashing(memory, index, player)) {
        const uint32_t work = battle(memory);
        const uint32_t opponent = work + layout.first_player + (index ? 0u : layout.player_stride);
        const float dx = readFloat(memory, opponent + layout.root) - readFloat(memory, player + layout.root);
        const float dz = readFloat(memory, opponent + layout.root + 8u) - readFloat(memory, player + layout.root + 8u);
        const float length = std::hypot(dx, dz);
        const float step = std::min(dash_speed, length - dash_stop);
        if (std::isfinite(length) && length > 1e-3f && step > 0.0f) {
            writeFloat(memory, player + layout.root, readFloat(memory, player + layout.root) + dx / length * step);
            writeFloat(memory, player + layout.root + 8u, readFloat(memory, player + layout.root + 8u) + dz / length * step);
            energy = std::max(0.0f, energy - dash_cost);
            writeFloat(memory, player + layout.ki, energy);
        }
    }
    if (!layout.pending_hit) return;
    int16_t hit = 0;
    std::memcpy(&hit, memory + player + layout.pending_hit, 2);
    if (hit && counter(memory, index, player)) {
        const int16_t none = 0;
        std::memcpy(memory + player + layout.pending_hit, &none, 2);
    }
}

void receiveHit(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const uint32_t player = getRegU32(context, 4) & 0x1ffffffu;
    const int index = playerIndex(memory, player);
    int16_t hit = 0;
    if (index >= 0) std::memcpy(&hit, memory + player + layout.incoming_hit, 2);
    if (hit && fighting(memory, player)) {
        if (!rush.active && computer(index) && chance(computer_counter_chance)) fighters[index].guardAge = 0u;
        if ((rush.active && index == rush.attacker) || (!rush.active && counter(memory, index, player))) {
            const int16_t none = 0;
            std::memcpy(memory + player + layout.incoming_hit, &none, 2);
        }
    }
    originalReceiveHit(memory, context, runtime);
}

void applyHits(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const uint32_t player = getRegU32(context, 4) & 0x1ffffffu;
    if (const int index = playerIndex(memory, player); index >= 0) {
        updateFighter(memory, index, player);
        hyperShown[index] = fighters[index].hyper && fighting(memory, player);
    }
    originalApplyHits(memory, context, runtime);
}

void chargeAura(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const uint32_t control = getRegU32(context, 4) & 0x1ffffffu;
    uint32_t player = 0;
    if (control <= PS2_RAM_SIZE - 8u) std::memcpy(&player, memory + control + 4u, 4);
    player &= 0x1ffffffu;
    const int index = playerIndex(memory, player);
    const bool glow = index >= 0 && fighters[index].hyper && !rush.active && fighting(memory, player);
    const uint8_t state = glow ? memory[player + layout.action] : 0u;
    if (glow) memory[player + layout.action] = uint8_t(action_charge);
    originalChargeAura(memory, context, runtime);
    if (glow) memory[player + layout.action] = state;
}

void changeHealth(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const uint32_t player = getRegU32(context, 4) & 0x1ffffffu;
    const int32_t amount = int32_t(getRegU32(context, 5));
    if (const int index = playerIndex(memory, player); index >= 0 && amount > 0) {
        float scale = 1.0f;
        if (fighters[index ^ 1].hyper) scale *= hyper_attack;
        if (fighters[index].hyper) scale *= hyper_defence;
        if (scale != 1.0f) SET_GPR_U32(context, 5, uint32_t(std::max(1, int32_t(std::lround(amount * scale)))));
        if (rush.active) {
            const float before = readFloat(memory, player + layout.health);
            originalChangeHealth(memory, context, runtime);
            writeFloat(memory, player + layout.health, before);
            return;
        }
    }
    originalChangeHealth(memory, context, runtime);
}

void install(PS2Runtime &runtime, const Layout &chosen) {
    layout = chosen;
    originalPadRead = runtime.lookupFunction(layout.pad_read);
    originalApplyHits = runtime.lookupFunction(layout.per_frame);
    originalChangeHealth = runtime.lookupFunction(layout.change_health);
    originalChooseAction = runtime.lookupFunction(layout.choose_action);
    originalChooseComputerAction = runtime.lookupFunction(layout.choose_computer_action);
    originalChargeAura = layout.charge_aura ? runtime.lookupFunction(layout.charge_aura) : nullptr;
    originalReceiveHit = layout.receive_hit ? runtime.lookupFunction(layout.receive_hit) : nullptr;
    if (!originalPadRead || !originalApplyHits || !originalChangeHealth || !originalChooseAction || !originalChooseComputerAction ||
        (layout.charge_aura && !originalChargeAura) || (layout.receive_hit && !originalReceiveHit) ||
        !runtime.replaceFunction(layout.pad_read, readPad) || !runtime.replaceFunction(layout.per_frame, applyHits) ||
        !runtime.replaceFunction(layout.change_health, changeHealth) || !runtime.replaceFunction(layout.choose_action, chooseAction) ||
        !runtime.replaceFunction(layout.choose_computer_action, chooseComputerAction) ||
        (layout.charge_aura && !runtime.replaceFunction(layout.charge_aura, chargeAura)) ||
        (layout.receive_hit && !runtime.replaceFunction(layout.receive_hit, receiveHit)))
        throw std::runtime_error(std::string("Cannot bind the ") + layout.tag + " battle rules");
    std::cout << "[" << layout.tag << "] ki charging, Dragon Dash, Hyper Mode, Dragon Rush and teleport counters enabled" << std::endl;
}
}

void install_budokai15(PS2Runtime &runtime) { install(runtime, budokai1_layout); }

void install_budokai25(PS2Runtime &runtime) { install(runtime, budokai2_layout); }

void serialize_budokai3_mechanics(StateArchive &archive) {
    archive(fighters, computerPlayer, humanPlayer, computerStreak, randomState);
    archive(rush.active, rush.attacker, rush.round, rush.attack, rush.guess, rush.landed, rush.timer, rush.hold, rush.showing, rush.strike);
    archive(rush.x, rush.z, rush.before);
}

void draw_budokai3_mechanics() {
    const float scale = std::max(0.75f, float(GetScreenHeight()) / 1080.0f);
    if (!layout.charge_aura && !rush.active) {
        const float screenWidth = float(GetScreenWidth()), screenHeight = float(GetScreenHeight());
        const float hudHeight = std::min(screenHeight, screenWidth * 0.75f), hudWidth = hudHeight * 4.0f / 3.0f;
        const float hudLeft = (screenWidth - hudWidth) * 0.5f, hudTop = (screenHeight - hudHeight) * 0.5f;
        const int size = int(hudHeight * 0.035f), top = int(hudTop + hudHeight * 0.235f);
        for (int index = 0; index < 2; ++index) {
            if (!hyperShown[index]) continue;
            const char *label = "HYPER MODE";
            const int text = MeasureText(label, size);
            const int left = index ? int(hudLeft + hudWidth * 0.8f) - text : int(hudLeft + hudWidth * 0.2f);
            DrawText(label, left + 2, top + 2, size, Color{0, 0, 0, 160});
            DrawText(label, left, top, size, Color{255, 140, 40, 240});
        }
    }
    if (!rush.active) return;
    static constexpr const char *names[3] = {"Square", "Triangle", "Circle"};
    const int title = int(56.0f * scale), body = int(30.0f * scale);
    const int width = GetScreenWidth(), top = int(float(GetScreenHeight()) * 0.18f);
    const std::string heading = "DRAGON RUSH " + std::to_string(rush.round + 1) + "/" + std::to_string(rush_rounds);
    DrawText(heading.c_str(), (width - MeasureText(heading.c_str(), title)) / 2, top, title, Color{255, 214, 64, 240});
    std::string line;
    if (!rush.showing) line = "Player " + std::to_string(rush.attacker + 1) + " attacks, player " + std::to_string((rush.attacker ^ 1) + 1) + " guesses: Square, Triangle or Circle";
    else if (rush.attack == rush.guess) line = std::string("Read it! Both chose ") + names[rush.attack];
    else line = std::string(names[rush.attack]) + " lands against " + names[rush.guess] + "!";
    DrawText(line.c_str(), (width - MeasureText(line.c_str(), body)) / 2, top + title + int(12.0f * scale), body, Color{245, 245, 240, 235});
}

}
