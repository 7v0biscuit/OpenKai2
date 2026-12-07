// SPDX-License-Identifier: GPL-3.0-only
#include "companion_game.h"
#include "cpu_difficulty.h"
#include "disc_image.h"
#include "high_frame_rate.h"
#include "ps2_runtime.h"
#include "state_archive.h"
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
constexpr uint32_t task_scheduler = 0x144ec0u, battle_pointer = 0x470570u, fighter_stride = 0x2020u;
constexpr uint32_t task_head = 0x47e458u, task_sentinel = 0x47e470u;
constexpr uint32_t fighter_health = 0x1ff0u, fighter_max_health = 0x1ff4u, fighter_ki = 0x2000u, fighter_max_ki = 0x2004u, fighter_control = 0x14a4u;
PS2Runtime::RecompiledFunction originalScheduler = nullptr;
constexpr unsigned stable_frames = 600u;
std::atomic<unsigned> cpuLevel{0};
openkai2::cpu::Tracker cpuTracker;
std::array<bool, 2> lastSides{};
unsigned sidesStable = 0;

float readFloat(const uint8_t *memory, uint32_t address) {
    float value = 0.0f;
    std::memcpy(&value, memory + address, 4);
    return value;
}

bool usable(const openkai2::cpu::Fighter &f) {
    return std::isfinite(f.health) && std::isfinite(f.ki) && f.max_health > 0.0f && f.max_health <= 100000.0f &&
           f.health <= f.max_health && f.max_ki > 0.0f && f.max_ki <= 100000.0f && f.ki >= 0.0f && f.ki <= f.max_ki;
}

void applyCpuDifficulty(uint8_t *memory) {
    const unsigned level = cpuLevel.load(std::memory_order_relaxed);
    uint32_t work = 0;
    std::memcpy(&work, memory + battle_pointer, 4);
    work &= 0x1ffffffu;
    if (!level || work < 0x100000u || work + 2u * fighter_stride > PS2_RAM_SIZE) {
        cpuTracker.reset();
        sidesStable = 0;
        return;
    }
    std::array<openkai2::cpu::Fighter, 2> fighters;
    std::array<bool, 2> cpu{};
    for (unsigned side = 0; side < 2u; ++side) {
        const uint32_t at = work + side * fighter_stride;
        fighters[side] = {readFloat(memory, at + fighter_health), readFloat(memory, at + fighter_max_health),
                          readFloat(memory, at + fighter_ki), readFloat(memory, at + fighter_max_ki)};
        int32_t control = 0;
        std::memcpy(&control, memory + at + fighter_control, 4);
        cpu[side] = control < 0;
        if (!usable(fighters[side]) || control < -1 || control > 1) {
            cpuTracker.reset();
            return;
        }
    }
    if (cpu != lastSides) {
        lastSides = cpu;
        sidesStable = 0;
        cpuTracker.reset();
    }
    if (sidesStable < stable_frames) {
        ++sidesStable;
        return;
    }
    const uint64_t key = uint64_t(work) | (uint64_t(level) << 28) | (uint64_t(cpu[0]) << 32) | (uint64_t(cpu[1]) << 33);
    if (cpuTracker.observe(key))
        std::cout << "[cpu:battle] difficulty=" << openkai2::cpu::level_name(level) << " cpu_left=" << cpu[0] << " cpu_right=" << cpu[1] << std::endl;
    const auto before = fighters;
    cpuTracker.step(fighters, cpu, openkai2::cpu::edge(level));
    for (unsigned side = 0; side < 2u; ++side) {
        const uint32_t at = work + side * fighter_stride;
        if (fighters[side].health != before[side].health) std::memcpy(memory + at + fighter_health, &fighters[side].health, 4);
        if (fighters[side].ki != before[side].ki) std::memcpy(memory + at + fighter_ki, &fighters[side].ki, 4);
    }
}

void runTasks(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    originalScheduler(memory, context, runtime);
    if (!openkai2::high_frame_rate_drawing()) applyCpuDifficulty(memory);
}

constexpr uint32_t start_battle = 0x1b10d0u, unlocked_fighters = 0x4b4b48u, default_skills = 0x447440u, default_skills_bytes = 0x60u;
constexpr uint32_t default_skill_count = 0x50u, default_skill_list = 0x52u, request_bytes = 0x180u, request_side_bytes = 0x50u;
constexpr uint32_t side_character = 0x20u, side_costume = 0x22u, side_pad = 0x2au, side_skill_count = 0x44u, side_skills = 0x46u;
constexpr uint32_t skill_slots = (request_side_bytes - side_skills) / 2u, request_battle_mode = 0x152u;
constexpr uint32_t universe_request = 0x5ab490u;
constexpr int16_t tournament_battle = 2;
constexpr std::array<uint8_t, 38> random_pool{0,  1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 15, 16, 17, 18,
                                              19, 20, 21, 27, 28, 29, 30, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43};
const char *fighterName(uint8_t id) {
    static constexpr std::array<const char *, 44> names{
        "Goku",       "Kid Goku",   "Kid Gohan",   "Teen Gohan",  "Gohan",       "Great Saiyaman", "Goten",       "Vegeta",   "Trunks",
        "Kid Trunks", "Krillin",    "Piccolo",     "Tien",        "Yamcha",      "Hercule",        "Videl",       "Supreme Kai", "Uub",
        "Raditz",     "Nappa",      "Ginyu",       "Recoome",     "Guldo",       "Jeice",          "Burter",      "Zarbon",   "Dodoria",
        "Frieza",     "Android 16", "Android 17",  "Android 18",  "Android 19",  "Dr. Gero",       "Cell",        "Majin Buu", "Super Buu",
        "Kid Buu",    "Dabura",     "Cooler",      "Bardock",     "Broly",       "Omega Shenron",  "Saibaman",    "Cell Jr."};
    return id < names.size() ? names[id] : "a random fighter";
}
PS2Runtime::RecompiledFunction originalStartBattle = nullptr;
std::atomic<bool> randomizing{false};
uint64_t randomState = 0x9e3779b97f4a7c15ull;
uint8_t lastRandom = 0xffu;
std::mutex noticeMutex;
std::string notice;

int pickFighter(const uint8_t *memory, int16_t original, int16_t opponent) {
    uint64_t unlocked = 0;
    std::memcpy(&unlocked, memory + unlocked_fighters, 8);
    std::array<uint8_t, random_pool.size()> choices{};
    size_t count = 0;
    for (uint8_t id : random_pool)
        if ((unlocked >> id) & 1u && id != original && id != opponent && id != lastRandom) choices[count++] = id;
    if (!count) return -1;
    randomState ^= randomState << 13;
    randomState ^= randomState >> 7;
    randomState ^= randomState << 17;
    return lastRandom = choices[size_t(randomState % count)];
}

void startRandomBattle(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const uint32_t request = getRegU32(context, 4) & 0x1ffffffu;
    std::array<uint8_t, request_bytes> saved{};
    bool restore = false;
    if (randomizing.load(std::memory_order_relaxed) && request >= 0x100000u && request + request_bytes <= PS2_RAM_SIZE) {
        int16_t mode = 0;
        std::memcpy(&mode, memory + request + request_battle_mode, 2);
        const bool universe = request == universe_request;
        if (universe || mode == tournament_battle) {
            std::memcpy(saved.data(), memory + request, request_bytes);
            restore = universe;
        }
        const unsigned sides = universe ? 1u : mode == tournament_battle ? 2u : 0u;
        for (unsigned side = 0; side < sides; ++side) {
            uint8_t *block = memory + request + side * request_side_bytes;
            int16_t pad = -1, character = 0, opponent = 0;
            std::memcpy(&pad, block + side_pad, 2);
            std::memcpy(&character, block + side_character, 2);
            std::memcpy(&opponent, memory + request + (side ^ 1u) * request_side_bytes + side_character, 2);
            if (pad < 0) continue;
            const int id = pickFighter(memory, character, opponent);
            if (id < 0) continue;
            const uint8_t *defaults = memory + default_skills + uint32_t(id) * default_skills_bytes;
            int16_t count = 0;
            std::memcpy(&count, defaults + default_skill_count, 2);
            if (count < 0 || count > int16_t(skill_slots)) count = 0;
            const int16_t chosen = int16_t(id), costume = 0;
            std::memcpy(block + side_character, &chosen, 2);
            std::memcpy(block + side_costume, &costume, 2);
            std::memcpy(block + side_skill_count, &count, 2);
            std::memset(block + side_skills, 0, skill_slots * 2u);
            std::memcpy(block + side_skills, defaults + default_skill_list, size_t(count) * 2u);
            std::cout << "[randomizer] player is " << fighterName(uint8_t(id)) << std::endl;
            std::lock_guard lock(noticeMutex);
            notice = std::string("Randomizer: you are ") + fighterName(uint8_t(id));
        }
    }
    originalStartBattle(memory, context, runtime);
    if (restore) std::memcpy(memory + request, saved.data(), request_bytes);
}

openkai2::HighFrameRateGame taskLayout(const char *name) {
    openkai2::HighFrameRateGame layout;
    layout.taskHead = task_head;
    layout.taskSentinel = task_sentinel;
    layout.battleTask = name;
    return layout;
}

bool playerBattle(const uint8_t *memory) {
    static const auto battle = taskLayout("[BTL] MAIN"), demo = taskLayout("FIX MAIN[DEMO]");
    return openkai2::has_battle_task(memory, battle) && !openkai2::has_battle_task(memory, demo);
}
}

int main(int argc, char *argv[]) {
    openkai2::CompanionGame game;
    game.name = "Budokai 3";
    game.tag = "budokai3";
    game.mode = "Budokai 2.5 gameplay";
    game.windowTitle = "OpenKai2 | Dragon Ball Z: Budokai 3";
    game.executableName = "SLUS_209.98";
    game.executableSha256 = openkai2::budokai3_elf_sha256;
    game.starting = openkai2::discord::Scene::budokai3_start;
    game.playing = openkai2::discord::Scene::budokai3;
    game.cdRead = 0x119640u;
    game.cdSeek = 0x119820u;
    game.cdSync = 0x118c08u;
    game.cpuDifficulty = [](unsigned level) {
        cpuLevel.store(level, std::memory_order_relaxed);
        cpuTracker.reset();
    };
    game.randomizer = [](bool on) {
        randomState ^= uint64_t(std::chrono::steady_clock::now().time_since_epoch().count()) | 1u;
        randomizing.store(on, std::memory_order_relaxed);
    };
    game.randomizerModes = "Dragon Universe and World Tournament";
    game.hostState = [](StateArchive &archive) { archive(cpuTracker, lastSides, sidesStable, randomState, lastRandom); };
    game.takeNotice = [] {
        std::lock_guard lock(noticeMutex);
        return std::exchange(notice, std::string());
    };
    game.prepare = [](PS2Runtime &runtime) {
        originalScheduler = runtime.lookupFunction(task_scheduler);
        if (!originalScheduler || !runtime.replaceFunction(task_scheduler, runTasks))
            throw std::runtime_error("Cannot bind the Budokai 3 task scheduler");
        originalStartBattle = runtime.lookupFunction(start_battle);
        if (!originalStartBattle || !runtime.replaceFunction(start_battle, startRandomBattle))
            throw std::runtime_error("Cannot bind the Budokai 3 battle start");
        Ps2MpegSdkLayout mpeg;
        mpeg.refillDispatcher = 0x00107e58u;
        mpeg.backPointer = 0x868u;
        mpeg.decodeFlag = 0xc4u;
        mpeg.image = 0xecu;
        mpeg.imageX = 0xf0u;
        mpeg.imageY = 0xf4u;
        mpeg.imageSize = 0xf8u;
        mpeg.picturesServed = 0x128u;
        ps2SetMpegSdkLayout(mpeg);
    };
    game.battleActive = playerBattle;
    auto &frames = game.highFrameRate;
    frames.scheduler = task_scheduler;
    frames.taskHead = task_head;
    frames.taskSentinel = task_sentinel;
    frames.battlePointer = 0x470570u;
    frames.battleBytes = 0x9000u;
    frames.frameStep = 0x4703c0u;
    frames.frameUnit = [](const uint8_t *memory) {
        float unit = 0.0f;
        std::memcpy(&unit, memory + 0x4703bcu, 4);
        return unit;
    };
    frames.drawTask = [](const char *name, uint32_t flags) {
        return (flags & 0xcu) != 0u || std::strstr(name, "DRAW") != nullptr;
    };
    return openkai2::run_companion_game(argc, argv, std::move(game));
}
