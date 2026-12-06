// SPDX-License-Identifier: GPL-3.0-only
#include "companion_game.h"
#include "cpu_difficulty.h"
#include "disc_image.h"
#include "high_frame_rate.h"
#include "ps2_runtime.h"
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace {
constexpr uint32_t task_scheduler = 0x144ec0u, battle_pointer = 0x470570u, fighter_stride = 0x2020u;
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
    game.prepare = [](PS2Runtime &runtime) {
        originalScheduler = runtime.lookupFunction(task_scheduler);
        if (!originalScheduler || !runtime.replaceFunction(task_scheduler, runTasks))
            throw std::runtime_error("Cannot bind the Budokai 3 task scheduler");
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
    auto &frames = game.highFrameRate;
    frames.scheduler = 0x144ec0u;
    frames.taskHead = 0x47e458u;
    frames.taskSentinel = 0x47e470u;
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
