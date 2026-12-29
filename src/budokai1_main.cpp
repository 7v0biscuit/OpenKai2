// SPDX-License-Identifier: GPL-3.0-only
#include "fight_bridge.h"
#include "fight_screen.h"
#include "companion_game.h"
#include "cpu_difficulty.h"
#include "disc_image.h"
#include "graphics_settings.h"
#include "ps2_runtime.h"
#include "replay_camera.h"
#include "state_archive.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <utility>
#include <cstring>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
constexpr uint32_t set_view = 0x13df50u;
constexpr uint32_t set_double_buffers = 0x101248u, double_buffer_bytes = 0x330u, display_bytes = 0x50u;
constexpr uint64_t frame_1 = 0x4cu, frame_2 = 0x4du, zbuf_1 = 0x4eu, zbuf_2 = 0x4fu, page_mask = 0x1ffu;
PS2Runtime::RecompiledFunction originalSetDoubleBuffers = nullptr;

uint64_t guestDoubleword(const uint8_t *memory, uint32_t address) {
    uint64_t value = 0;
    std::memcpy(&value, memory + address, sizeof value);
    return value;
}

void setPage(uint8_t *memory, uint32_t address, uint64_t page) {
    const uint64_t value = (guestDoubleword(memory, address) & ~page_mask) | page;
    std::memcpy(memory + address, &value, sizeof value);
}

void setFieldDoubleBuffers(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const uint32_t buffers = getRegU32(context, 4) & 0x1ffffffu;
    originalSetDoubleBuffers(memory, context, runtime);
    const uint32_t height = getRegU32(context, 7) & 0xffffu;
    if (buffers > PS2_RAM_SIZE - double_buffer_bytes || (guestDoubleword(memory, buffers + 8u) & 3u) != 3u) return;
    uint64_t depthPage = 0;
    for (uint32_t offset = display_bytes; offset + 16u <= double_buffer_bytes; offset += 16u) {
        const uint64_t reg = guestDoubleword(memory, buffers + offset + 8u);
        if (reg == zbuf_1 || reg == zbuf_2) depthPage = guestDoubleword(memory, buffers + offset) & page_mask;
    }
    if (!depthPage || depthPage & 1u) return;
    const uint64_t colourPage = depthPage / 2u;
    for (uint32_t offset = 0x10u; offset < display_bytes; offset += 0x28u) {
        if ((guestDoubleword(memory, buffers + offset) & page_mask) == depthPage) setPage(memory, buffers + offset, colourPage);
        uint64_t display = guestDoubleword(memory, buffers + offset + 8u);
        if (((display >> 44u) & 0x7ffu) + 1u != height) continue;
        display = (display & ~(0x7ffull << 44u)) | (uint64_t(height * 2u - 1u) << 44u);
        std::memcpy(memory + buffers + offset + 8u, &display, sizeof display);
    }
    for (uint32_t offset = display_bytes; offset + 16u <= double_buffer_bytes; offset += 16u) {
        const uint64_t reg = guestDoubleword(memory, buffers + offset + 8u);
        if ((reg == frame_1 || reg == frame_2) && (guestDoubleword(memory, buffers + offset) & page_mask) == depthPage)
            setPage(memory, buffers + offset, colourPage);
    }
}

constexpr uint32_t apply_hits = 0x19e510u, battle_pointer = 0x35e154u, first_player = 0x230u, player_stride = 0x6600u;
constexpr float watch_jump = 40.0f, watch_limit = 2000.0f;
PS2Runtime::RecompiledFunction originalApplyHits = nullptr;
float lastPosition[2][3]{};
bool positionKnown[2]{};
unsigned watchReports = 0;

float guestFloat(const uint8_t *memory, uint32_t address) {
    float value = 0.0f;
    std::memcpy(&value, memory + address, sizeof value);
    return value;
}

constexpr uint32_t choose_action = 0x1a7520u, choose_computer_action = 0x1d0560u, fighter_vitals = 0x4f50u, battle_phase = 0xd03cu;
constexpr unsigned computer_streak = 1800u;
PS2Runtime::RecompiledFunction originalChooseAction = nullptr, originalChooseComputerAction = nullptr;
bool humanSide[2]{}, computerSide[2]{};
unsigned computerRuns[2]{};
std::atomic<unsigned> cpuLevel{0};
openkai2::cpu::Tracker cpuTracker;

int fighterIndex(const uint8_t *memory, uint32_t player) {
    uint32_t work = 0;
    std::memcpy(&work, memory + battle_pointer, sizeof work);
    work &= 0x1ffffffu;
    if (!work || work + first_player + 2u * player_stride > PS2_RAM_SIZE) return -1;
    return player == work + first_player ? 0 : player == work + first_player + player_stride ? 1 : -1;
}

void chooseHumanAction(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const int index = fighterIndex(memory, getRegU32(context, 4) & 0x1ffffffu);
    originalChooseAction(memory, context, runtime);
    if (index < 0) return;
    humanSide[index] = true;
    computerRuns[index] = 0u;
}

void chooseCpuAction(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const int index = fighterIndex(memory, getRegU32(context, 4) & 0x1ffffffu);
    originalChooseComputerAction(memory, context, runtime);
    if (index < 0) return;
    computerSide[index] = true;
    if (++computerRuns[index] >= computer_streak) humanSide[index] = false;
}

bool usable(const openkai2::cpu::Fighter &f) {
    return std::isfinite(f.health) && std::isfinite(f.ki) && f.max_health > 0.0f && f.max_health <= 100000.0f &&
           f.health <= f.max_health && f.max_ki > 0.0f && f.max_ki <= 10000.0f && f.ki >= 0.0f && f.ki <= f.max_ki;
}

void applyCpuDifficulty(uint8_t *memory, uint32_t work) {
    const unsigned level = cpuLevel.load(std::memory_order_relaxed);
    if (!level || memory[work + battle_phase] != 2u) {
        cpuTracker.reset();
        return;
    }
    std::array<openkai2::cpu::Fighter, 2> fighters;
    for (unsigned side = 0; side < 2u; ++side) {
        std::memcpy(&fighters[side], memory + work + first_player + side * player_stride + fighter_vitals, sizeof fighters[side]);
        if (!usable(fighters[side])) {
            cpuTracker.reset();
            return;
        }
    }
    const std::array<bool, 2> cpu{computerSide[0] && !humanSide[0], computerSide[1] && !humanSide[1]};
    const uint64_t key = uint64_t(work) | (uint64_t(level) << 28) | (uint64_t(cpu[0]) << 32) | (uint64_t(cpu[1]) << 33);
    if (cpuTracker.observe(key))
        std::cout << "[cpu:battle] difficulty=" << openkai2::cpu::level_name(level) << " cpu_left=" << cpu[0] << " cpu_right=" << cpu[1] << std::endl;
    const auto before = fighters;
    cpuTracker.step(fighters, cpu, openkai2::cpu::edge(level));
    for (unsigned side = 0; side < 2u; ++side) {
        uint8_t *at = memory + work + first_player + side * player_stride + fighter_vitals;
        if (fighters[side].health != before[side].health) std::memcpy(at, &fighters[side].health, 4);
        if (fighters[side].ki != before[side].ki) std::memcpy(at + 8, &fighters[side].ki, 4);
    }
}

constexpr uint32_t start_battle = 0x1965d0u, roster = 0x355820u, roster_bytes = 0x234u, roster_skill_count = 0x224u, roster_skills = 0x226u;
constexpr uint32_t request_first_block = 0x10u, request_block_bytes = 0x30u, block_character = 0x10u, block_costume = 0x11u, block_control = 0x13u;
constexpr uint32_t block_skill_count = 0x1eu, block_skills = 0x20u, block_skill_slots = 7u;
constexpr uint8_t story_battle = 2u, versus_battle = 0u;
constexpr uint32_t tournament_match = 0x227de0u, tournament = 0x5e88c0u, tournament_player = 0x72u, tournament_entrants = 0x78u;
constexpr uint32_t entrant_bytes = 12u, entrant_count = 8u, match_first = 1u, match_second = 2u, match_setup_state = 7u;
constexpr uint32_t match_left = 8u, match_right = 12u, match_bytes = 16u, bracket_depth = 4u;
constexpr std::array<uint8_t, 23> random_pool{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 24};
constexpr std::array<const char *, 25> fighter_names{"Goku", "Kid Gohan", "Teen Gohan", "Vegeta", "Krillin", "Trunks", "Piccolo", "Tien", "Yamcha",
                                                      "Raditz", "Nappa", "Ginyu", "Recoome", "Zarbon", "Dodoria", "Frieza", "Android 16",
                                                      "Android 17", "Android 18", "Android 19", "Cell", "Hercule", "Saibaman", "Cell Jr.", "Great Saiyaman"};
PS2Runtime::RecompiledFunction originalStartBattle = nullptr;
openkai2::fight_bridge::Engine fightEngine;
bool fightBridge = false;
PS2Runtime *activeRuntime = nullptr;
PS2Runtime::RecompiledFunction originalTournamentMatch = nullptr;
std::atomic<bool> randomizing{false};
std::atomic<bool> tournamentPicked{false};
uint64_t randomState = 0x9e3779b97f4a7c15ull;
uint8_t lastRandom = 0xffu;
std::mutex noticeMutex;
std::string notice;

uint8_t pickFighter(uint8_t original, uint8_t opponent) {
    for (;;) {
        randomState ^= randomState << 13;
        randomState ^= randomState >> 7;
        randomState ^= randomState << 17;
        const uint8_t id = random_pool[size_t(randomState % random_pool.size())];
        if (id != lastRandom && id != original && id != opponent) return lastRandom = id;
    }
}

void announce(uint8_t id) {
    std::cout << "[randomizer] player is " << fighter_names[id] << std::endl;
    std::lock_guard lock(noticeMutex);
    notice = std::string("Randomizer: you are ") + fighter_names[id];
}

void giveDefaultSkills(uint8_t *memory, uint8_t *block, uint8_t id) {
    const uint8_t *record = memory + roster + uint32_t(id) * roster_bytes;
    uint16_t count = 0;
    std::memcpy(&count, record + roster_skill_count, 2);
    if (count > block_skill_slots) count = 0;
    block[block_character] = id;
    block[block_costume] = 0;
    std::memset(block + block_skills, 0, block_skill_slots * 2u);
    std::memcpy(block + block_skill_count, &count, 2);
    std::memcpy(block + block_skills, record + roster_skills, size_t(count) * 2u);
}

uint32_t findPlayerMatch(const uint8_t *memory, uint32_t match, int8_t player, unsigned depth) {
    if (match < 0x100000u || match + match_bytes > PS2_RAM_SIZE || depth > bracket_depth) return 0;
    if (int8_t(memory[match + match_first]) == player || int8_t(memory[match + match_second]) == player) return match;
    for (uint32_t child : {match_left, match_right}) {
        uint32_t next = 0;
        std::memcpy(&next, memory + match + child, 4);
        next &= 0x1ffffffu;
        if (!next) continue;
        if (const uint32_t found = findPlayerMatch(memory, next, player, depth + 1u)) return found;
    }
    return 0;
}

void setupTournamentMatch(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const int8_t player = int8_t(memory[tournament + tournament_player]);
    const uint32_t match = randomizing.load(std::memory_order_relaxed) && (getRegU32(context, 5) & 0xffu) == match_setup_state && player >= 0 &&
                                   uint32_t(player) < entrant_count
                               ? findPlayerMatch(memory, getRegU32(context, 4) & 0x1ffffffu, player, 0)
                               : 0;
    if (match) {
        const int8_t first = int8_t(memory[match + match_first]), second = int8_t(memory[match + match_second]);
        if (first >= 0 && second >= 0 && uint32_t(first) < entrant_count && uint32_t(second) < entrant_count) {
            const int8_t other = player == first ? second : first;
            uint8_t *entrant = memory + tournament + tournament_entrants + uint32_t(player) * entrant_bytes;
            int32_t original = 0, opponent = 0;
            std::memcpy(&original, entrant, 4);
            std::memcpy(&opponent, memory + tournament + tournament_entrants + uint32_t(other) * entrant_bytes, 4);
            if (original >= 0 && size_t(original) < fighter_names.size() && opponent >= 0 && size_t(opponent) < fighter_names.size()) {
                const int32_t id = pickFighter(uint8_t(original), uint8_t(opponent));
                std::memcpy(entrant, &id, 4);
                tournamentPicked.store(true, std::memory_order_relaxed);
                announce(uint8_t(id));
            }
        }
    }
    originalTournamentMatch(memory, context, runtime);
}

constexpr uint32_t hud_bottom_left = 0x335550u, hud_bottom_right = 0x335b10u, hud_bottom_rows = 19u, hud_row_bytes = 16u;
constexpr float hud_bottom_line = 399.0f, hud_right_edge = 639.0f, hud_inset_x = 36.0f, hud_inset_y = 27.0f;
std::array<std::array<float, 2>, 2u * hud_bottom_rows> hudOriginal{};
bool hudKnown = false;

void readHud(const uint8_t *memory) {
    for (unsigned side = 0; side < 2u; ++side)
        for (unsigned row = 0; row < hud_bottom_rows; ++row)
            std::memcpy(hudOriginal[side * hud_bottom_rows + row].data(),
                        memory + (side ? hud_bottom_right : hud_bottom_left) + row * hud_row_bytes, 8);
    hudKnown = true;
}

void placeHud(uint8_t *memory) {
    if (!hudKnown) return;
    const bool inside = openkai2::graphics_settings().hud == 1u;
    for (unsigned side = 0; side < 2u; ++side)
        for (unsigned row = 0; row < hud_bottom_rows; ++row) {
            auto [x, y] = hudOriginal[side * hud_bottom_rows + row];
            if (inside && y >= hud_bottom_line) {
                if (x > 0.0f && x < hud_right_edge) x += side ? -hud_inset_x : hud_inset_x;
                y -= hud_inset_y;
            }
            const float place[2]{x, y};
            std::memcpy(memory + (side ? hud_bottom_right : hud_bottom_left) + row * hud_row_bytes, place, sizeof place);
        }
}

void startRandomBattle(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    placeHud(memory);
    const uint32_t request = getRegU32(context, 4) & 0x1ffffffu;
    const uint8_t kind = uint8_t(getRegU32(context, 5));
    const bool tournament = kind == versus_battle && tournamentPicked.exchange(false, std::memory_order_relaxed);
    if (randomizing.load(std::memory_order_relaxed) && (kind == story_battle || tournament) && request >= 0x100000u &&
        request + request_first_block + 2u * request_block_bytes <= PS2_RAM_SIZE) {
        for (unsigned side = 0; side < 2u; ++side) {
            uint8_t *block = memory + request + request_first_block + side * request_block_bytes;
            if (int8_t(block[block_control]) < 0 || block[block_character] >= fighter_names.size()) continue;
            if (tournament) {
                giveDefaultSkills(memory, block, block[block_character]);
                continue;
            }
            const uint8_t id = pickFighter(block[block_character], memory[request + request_first_block + (side ^ 1u) * request_block_bytes + block_character]);
            giveDefaultSkills(memory, block, id);
            announce(id);
        }
    }
    if (fightBridge) openkai2::fight_bridge::active().request(memory, PS2_RAM_SIZE, request);
    originalStartBattle(memory, context, runtime);
}

void watchFighter(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const uint32_t player = getRegU32(context, 4) & 0x1ffffffu;
    originalApplyHits(memory, context, runtime);
    uint32_t work = 0;
    std::memcpy(&work, memory + battle_pointer, sizeof work);
    work &= 0x1ffffffu;
    if (!work || work + first_player + 2u * player_stride > PS2_RAM_SIZE) return;
    const int index = player == work + first_player ? 0 : player == work + first_player + player_stride ? 1 : -1;
    if (index < 0) return;
    const float now[3]{guestFloat(memory, player), guestFloat(memory, player + 4u), guestFloat(memory, player + 8u)};
    const bool finite = std::isfinite(now[0]) && std::isfinite(now[1]) && std::isfinite(now[2]);
    const float jump = positionKnown[index] ? std::hypot(now[0] - lastPosition[index][0], now[2] - lastPosition[index][2]) : 0.0f;
    if (memory[work + 0xd03cu] == 2u && (!finite || std::fabs(now[0]) > watch_limit || std::fabs(now[2]) > watch_limit || jump > watch_jump) && watchReports < 40u) {
        ++watchReports;
        const uint32_t other = work + first_player + uint32_t(index ^ 1) * player_stride;
        std::cout << "[budokai1:watch] player=" << index + 1 << " x=" << now[0] << " y=" << now[1] << " z=" << now[2]
                  << " jump=" << jump << " action=" << int(int8_t(memory[player + 0x65bfu])) << " health=" << guestFloat(memory, player + 0x4f50u)
                  << " other_x=" << guestFloat(memory, other) << " other_z=" << guestFloat(memory, other + 8u)
                  << " phase=" << int(memory[work + 0xd03cu]) << std::endl;
    }
    for (int axis = 0; axis < 3; ++axis) lastPosition[index][axis] = now[axis];
    positionKnown[index] = finite;
    if (index == 1) applyCpuDifficulty(memory, work);
}

constexpr uint32_t battle_camera = 0x191080u, camera_work = 0x761cu, camera_eye = 0x110u, camera_target = 0x120u, camera_fov = 0x144u;
constexpr float fighter_half_height = 9.0f, fighter_radius = 6.0f, view_room_x = 0.9f, view_room_y = 0.8f, camera_reach = 400.0f;
PS2Runtime::RecompiledFunction originalBattleCamera = nullptr;

struct Vec3 {
    float x, y, z;
};

Vec3 guestVec(const uint8_t *memory, uint32_t address) {
    return {guestFloat(memory, address), guestFloat(memory, address + 4u), guestFloat(memory, address + 8u)};
}

float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

bool sane(Vec3 v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) && std::fabs(v.x) < watch_limit && std::fabs(v.y) < watch_limit &&
           std::fabs(v.z) < watch_limit;
}

void keepFightersInView(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const uint32_t pointer = (getRegU32(context, 28) - camera_work) & 0x1ffffffu;
    originalBattleCamera(memory, context, runtime);
    if (pointer + 4u > PS2_RAM_SIZE) return;
    uint32_t work = 0;
    std::memcpy(&work, memory + pointer, sizeof work);
    work &= 0x1ffffffu;
    if (work < 0x100000u || work + first_player + 2u * player_stride > PS2_RAM_SIZE) return;
    const Vec3 eye = guestVec(memory, work + camera_eye), target = guestVec(memory, work + camera_target);
    const float fov = guestFloat(memory, work + camera_fov);
    if (!sane(eye) || !sane(target) || !std::isfinite(fov) || fov < 0.1f || fov > 2.5f) return;
    Vec3 forward{target.x - eye.x, target.y - eye.y, target.z - eye.z};
    const float distance = std::sqrt(dot(forward, forward));
    const float flat = std::hypot(forward.x, forward.z);
    if (distance < 1.0f || flat < 0.05f * distance) return;
    forward = {forward.x / distance, forward.y / distance, forward.z / distance};
    const Vec3 right{-forward.z * distance / flat, 0.0f, forward.x * distance / flat};
    const Vec3 up{-right.z * forward.y, right.z * forward.x - right.x * forward.z, right.x * forward.y};
    const float tall = std::tan(fov * 0.5f) * view_room_y, wide = std::tan(fov * 0.5f) * 4.0f / 3.0f * view_room_x;
    float needed = distance;
    for (unsigned side = 0; side < 2u; ++side) {
        const Vec3 fighter = guestVec(memory, work + first_player + side * player_stride);
        if (!sane(fighter)) return;
        for (const float lift : {-fighter_half_height, fighter_half_height}) {
            const Vec3 point{fighter.x - target.x, fighter.y + lift - target.y, fighter.z - target.z};
            const float depth = dot(point, forward);
            needed = std::max({needed, (std::fabs(dot(point, right)) + fighter_radius) / wide - depth, std::fabs(dot(point, up)) / tall - depth});
        }
    }
    needed = std::min(needed, camera_reach);
    if (needed <= distance) return;
    const float placed[3]{target.x - forward.x * needed, std::max(eye.y, target.y - forward.y * needed), target.z - forward.z * needed};
    std::memcpy(memory + work + camera_eye, placed, sizeof placed);
}

void prepareBudokai1(PS2Runtime &runtime) {
    activeRuntime = &runtime;
    originalApplyHits = runtime.lookupFunction(apply_hits);
    if (!originalApplyHits || !runtime.replaceFunction(apply_hits, watchFighter))
        throw std::runtime_error("Cannot bind the Budokai fight watch");
    originalChooseAction = runtime.lookupFunction(choose_action);
    originalChooseComputerAction = runtime.lookupFunction(choose_computer_action);
    if (!originalChooseAction || !originalChooseComputerAction || !runtime.replaceFunction(choose_action, chooseHumanAction) ||
        !runtime.replaceFunction(choose_computer_action, chooseCpuAction))
        throw std::runtime_error("Cannot bind the Budokai fighter controls");
    originalTournamentMatch = runtime.lookupFunction(tournament_match);
    if (!originalTournamentMatch || !runtime.replaceFunction(tournament_match, setupTournamentMatch))
        throw std::runtime_error("Cannot bind the Budokai tournament match");
    originalStartBattle = runtime.lookupFunction(start_battle);
    if (!originalStartBattle || !runtime.replaceFunction(start_battle, startRandomBattle))
        throw std::runtime_error("Cannot bind the Budokai battle start");
    originalSetDoubleBuffers = runtime.lookupFunction(set_double_buffers);
    if (!originalSetDoubleBuffers || !runtime.replaceFunction(set_double_buffers, setFieldDoubleBuffers))
        throw std::runtime_error("Cannot bind the Budokai display buffers");
    originalBattleCamera = runtime.lookupFunction(battle_camera);
    if (!originalBattleCamera || !runtime.replaceFunction(battle_camera, keepFightersInView))
        throw std::runtime_error("Cannot bind the Budokai battle camera");
    openkai2::install_replay_camera(runtime, set_view, 0x60u, openkai2::CameraLayout::eye_then_target);
    readHud(runtime.memory().getRDRAM());
    placeHud(runtime.memory().getRDRAM());
}
}

constexpr uint32_t task_scheduler = 0x1533f0u, task_head = 0x4e8fd8u, task_sentinel = 0x4e9030u;
constexpr uint32_t change_health = 0x1acda0u, lethal_hit = 0u;
PS2Runtime::RecompiledFunction originalScheduler = nullptr;

void strikeFighter(uint8_t *memory, R5900Context *context, PS2Runtime *runtime, uint32_t fighter) {
    const R5900Context saved = *context;
    context->r[4] = _mm_set_epi64x(0, int64_t(fighter));
    context->r[5] = _mm_set_epi64x(0, openkai2::fight_bridge::strike_damage);
    context->r[6] = _mm_set_epi64x(0, lethal_hit);
    context->r[31] = _mm_set_epi64x(0, task_scheduler);
    context->pc = change_health;
    for (unsigned step = 0; step < 256u && context->pc != task_scheduler && runtime->hasFunction(context->pc); ++step)
        runtime->lookupFunction(context->pc)(memory, context, runtime);
    *context = saved;
}

void scheduleWithFightEngine(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    auto &bridge = openkai2::fight_bridge::active();
    const bool run = bridge.frame(memory, PS2_RAM_SIZE);
    for (const uint32_t fighter : bridge.take_strikes()) strikeFighter(memory, context, runtime, fighter);
    if (run) originalScheduler(memory, context, runtime);
}

openkai2::HighFrameRateGame taskLayout(const char *name) {
    openkai2::HighFrameRateGame layout;
    layout.taskHead = task_head;
    layout.taskSentinel = task_sentinel;
    layout.battleTask = name;
    return layout;
}

bool playerBattle(const uint8_t *memory) {
    static const auto battle = taskLayout("BTL MAIN"), demo = taskLayout("FIX DEMO DRAW");
    return openkai2::has_battle_task(memory, battle) && !openkai2::has_battle_task(memory, demo);
}

int main(int argc, char *argv[]) {
    openkai2::set_widescreen_hud(0u, 0u, true);
    openkai2::CompanionGame game;
    game.name = "Budokai";
    game.tag = "budokai1";
    game.mode = "Budokai 1 gameplay";
    game.windowTitle = "OpenKai2 | Dragon Ball Z: Budokai";
    game.executableName = "SLUS_205.91";
    game.executableSha256 = openkai2::budokai1_elf_sha256;
    game.starting = openkai2::discord::Scene::budokai1_start;
    game.playing = openkai2::discord::Scene::budokai1;
    game.cdRead = 0x10d2f0u;
    game.cdSync = 0x10cad0u;
    game.prepare = prepareBudokai1;
    game.battleActive = [](const uint8_t *memory) {
        uint32_t work = 0;
        std::memcpy(&work, memory + battle_pointer, sizeof(work));
        work &= 0x1ffffffu;
        return work >= 0x100000u && work < PS2_RAM_SIZE - 0xd03cu && memory[work + 0xd03cu] == 2u && playerBattle(memory);
    };
    game.opponentHealth=[](const uint8_t *memory) {
        uint32_t work=0;
        std::memcpy(&work,memory+battle_pointer,4);
        work &= 0x1ffffffu;
        if (work<0x100000u || work>=PS2_RAM_SIZE-0xd03cu) return -1.f;
        return guestFloat(memory,work+first_player+player_stride+0x4f50u);
    };
    game.variantFlag = "--budokai1.5";
    game.variantMode = "Budokai 1.5 gameplay";
    game.option = [](const std::string &argument) {
        if (argument.rfind("--fight-engine=", 0u) == 0u) fightEngine.program = std::filesystem::u8path(argument.substr(15u));
        else if (argument.rfind("--fight-disc=", 0u) == 0u) fightEngine.disc = std::filesystem::u8path(argument.substr(13u));
        else return false;
        return true;
    };
    game.fightHost = [](bool variant) {
        if (!variant) return false;
        if (fightEngine.program.empty() || fightEngine.disc.empty()) {
            std::cout << "[budokai1.5] Budokai 3 fights need the Budokai 3 ISO; Budokai 1 plays its own fights" << std::endl;
            return false;
        }
        openkai2::fight_bridge::active().set_host(openkai2::fight_bridge::budokai1_host);
        openkai2::fight_screen::host_start();
        return true;
    };
    game.fightStart = [](const std::string &renderer, const std::string &fps) {
        PS2Runtime &runtime = *activeRuntime;
        originalScheduler = runtime.lookupFunction(task_scheduler);
        if (!originalScheduler || !runtime.replaceFunction(task_scheduler, scheduleWithFightEngine)) {
            std::cout << "[fight-bridge] cannot hook the Budokai 1 task scheduler; Budokai 1 plays its own fights" << std::endl;
            return;
        }
        fightEngine.arguments = {"--fps-limit=" + fps, "--renderer=" + renderer};
        try {
            openkai2::fight_bridge::active().start(fightEngine);
            fightBridge = true;
            std::cout << "[fight-bridge] Budokai 1.5: every fight plays on the Budokai 3 engine" << std::endl;
        } catch (const std::exception &error) {
            std::cout << "[fight-bridge] " << error.what() << "; Budokai 1 plays its own fights" << std::endl;
        }
    };
    game.fightPresent = [] { openkai2::fight_bridge::active().present(); };
    game.fightStop = [] {
        fightBridge = false;
        openkai2::fight_bridge::active().stop();
        openkai2::fight_screen::host_stop();
    };
    game.hostState = [](StateArchive &archive) {
        archive(humanSide, computerSide, computerRuns, cpuTracker, tournamentPicked, randomState, lastRandom);
    };
    game.randomizer = [](bool on) {
        randomState ^= uint64_t(std::chrono::steady_clock::now().time_since_epoch().count()) | 1u;
        randomizing.store(on, std::memory_order_relaxed);
    };
    game.randomizerModes = "Story Mode and World Tournament";
    game.takeNotice = [] {
        std::lock_guard lock(noticeMutex);
        return std::exchange(notice, std::string());
    };
    game.cpuDifficulty = [](unsigned level) {
        cpuLevel.store(level, std::memory_order_relaxed);
        cpuTracker.reset();
    };
    game.highFrameRate.scheduler = task_scheduler;
    game.highFrameRate.taskHead = task_head;
    game.highFrameRate.taskSentinel = task_sentinel;
    game.highFrameRate.battlePointer = 0x35e154u;
    game.highFrameRate.battleBytes = 0xe4e0u;
    game.highFrameRate.battleTask = "BTL MAIN";
    game.highFrameRate.drawTask = [](const char *name, uint32_t) {
        std::string lower(name);
        for (char &c : lower) c = char(std::tolower(static_cast<unsigned char>(c)));
        return lower.find("draw") != std::string::npos || lower.find("disp") != std::string::npos || lower == "btbaftscr" ||
               lower == "buf efct";
    };
    return openkai2::run_companion_game(argc, argv, std::move(game));
}
