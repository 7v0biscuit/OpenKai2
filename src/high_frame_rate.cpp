// SPDX-License-Identifier: GPL-3.0-only
#include "high_frame_rate.h"
#include "ps2_runtime.h"
#include "runtime/ee_scheduler.h"
#include "vblank_rate.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <utility>
#include <vector>

namespace openkai2 {
namespace {
constexpr uint32_t task_flags = 0x14u, task_function = 0x1cu, task_next = 0x28u;
HighFrameRateGame game;
PS2Runtime::RecompiledFunction originalScheduler = nullptr;
unsigned highFps = 1, phaseCounter = 0;
uint64_t lastLogicTick = 0;
std::atomic<bool> restorePending{false};
uint32_t battleBase = 0;
std::vector<uint8_t> battlePrevious, battleCurrent, battleHeld;
std::vector<std::pair<uint32_t, uint32_t>> heldTasks;
constexpr unsigned speed_window = 120u, slow_windows_to_lower = 2u;
constexpr double full_speed_seconds = speed_window / 60.0, slow_ratio = 1.06, pause_seconds = 1.0;
std::chrono::steady_clock::time_point lastLogicFrame{};
double windowSeconds = 0.0;
unsigned windowFrames = 0, slowWindows = 0;

void resetSpeedWindow() {
    lastLogicFrame = {};
    windowSeconds = 0.0;
    windowFrames = 0;
    slowWindows = 0;
}

void checkBattleSpeed() {
    const auto now = std::chrono::steady_clock::now();
    const bool first = lastLogicFrame == std::chrono::steady_clock::time_point{};
    const double gap = first ? 0.0 : std::chrono::duration<double>(now - lastLogicFrame).count();
    lastLogicFrame = now;
    if (first || gap > pause_seconds) return;
    windowSeconds += gap;
    if (++windowFrames < speed_window && windowSeconds < full_speed_seconds) return;
    const double logicRate = windowFrames / windowSeconds, presented = logicRate * highFps;
    windowSeconds = 0.0;
    windowFrames = 0;
    slowWindows = logicRate * slow_ratio < 60.0 ? slowWindows + 1u : 0u;
    if (slowWindows < slow_windows_to_lower || highFps <= 1u) return;
    slowWindows = 0;
    highFps = std::clamp(unsigned(presented / 60.0 + 0.25), 1u, highFps - 1u);
    std::cout << "[highfps] lowered to " << 60u * highFps << " frames per second to keep battles at full speed (game logic ran at "
              << unsigned(logicRate + 0.5) << " frames per second)" << std::endl;
}

uint32_t guestWord(const uint8_t *memory, uint32_t address) {
    uint32_t value = 0;
    address &= 0x1ffffffu;
    if (address <= PS2_RAM_SIZE - 4u) std::memcpy(&value, memory + address, 4);
    return value;
}

void setGuestWord(uint8_t *memory, uint32_t address, uint32_t value) {
    address &= 0x1ffffffu;
    if (address <= PS2_RAM_SIZE - 4u) std::memcpy(memory + address, &value, 4);
}

uint32_t battleAddress(const uint8_t *memory) {
    const uint32_t base = guestWord(memory, game.battlePointer) & 0x1ffffffu;
    return base >= 0x100000u && base <= PS2_RAM_SIZE - game.battleBytes ? base : 0u;
}


void blendBattle(uint8_t *memory, float weight) {
    float *target = reinterpret_cast<float *>(memory + battleBase);
    const float *before = reinterpret_cast<const float *>(battlePrevious.data());
    const float *after = reinterpret_cast<const float *>(battleCurrent.data());
    for (size_t i = 0; i < game.battleBytes / 4u; ++i) {
        const float a = before[i], b = after[i];
        if (a == b || target[i] != b || !high_frame_rate_blends(a, b)) continue;
        target[i] = a + (b - a) * weight;
    }
}

template <typename Visit>
void forEachTask(const uint8_t *memory, Visit visit) {
    uint32_t task = guestWord(memory, game.taskHead);
    for (unsigned count = 0; task && (task & 0x1ffffffu) != game.taskSentinel && count < 1024u; ++count) {
        visit(task);
        task = guestWord(memory, task + task_next);
    }
}

bool drawTask(const uint8_t *memory, uint32_t task) {
    char name[17]{};
    std::memcpy(name, memory + (task & 0x1ffffffu), 16);
    return game.drawTask && game.drawTask(name, guestWord(memory, task + task_flags));
}

void restoreDrawPass(uint8_t *memory) {
    if (!restorePending.load(std::memory_order_relaxed)) return;
    for (const auto &[task, function] : heldTasks)
        if (guestWord(memory, task + task_function) == 0u) setGuestWord(memory, task + task_function, function);
    heldTasks.clear();
    if (battleBase && battleHeld.size() == game.battleBytes && battleBase == battleAddress(memory))
        std::memcpy(memory + battleBase, battleHeld.data(), game.battleBytes);
    restorePending.store(false, std::memory_order_relaxed);
}

void setFrameStep(uint8_t *memory, uint64_t tick, unsigned rate) {
    if (!game.frameStep) return;
    const uint64_t elapsed = lastLogicTick && tick > lastLogicTick ? tick - lastLogicTick : rate;
    lastLogicTick = tick;
    const float frames = float(std::clamp<uint64_t>((elapsed + rate / 2u) / rate, 1u, 4u));
    const float unit = game.frameUnit ? game.frameUnit(memory) : 0.0f;
    if (!std::isfinite(unit) || unit <= 0.0f) return;
    const float step = frames * unit;
    std::memcpy(memory + game.frameStep, &step, 4);
}

void drawPass(uint8_t *memory, unsigned phase, unsigned rate, bool resumeFromDraw) {
    const uint32_t base = battleAddress(memory);
    if (base && !resumeFromDraw) {
        if (base != battleBase || battleCurrent.size() != game.battleBytes) battlePrevious.assign(memory + base, memory + base + game.battleBytes);
        else battlePrevious.swap(battleCurrent);
        battleBase = base;
        battleCurrent.assign(memory + base, memory + base + game.battleBytes);
    }
    forEachTask(memory, [&](uint32_t task) {
        const uint32_t function = guestWord(memory, task + task_function);
        if (!drawTask(memory, task) && int32_t(function) > 0) {
            heldTasks.emplace_back(task, function);
            setGuestWord(memory, task + task_function, 0u);
        }
    });
    if (base && base == battleBase && battleCurrent.size() == game.battleBytes && battlePrevious.size() == game.battleBytes) {
        battleHeld.assign(memory + base, memory + base + game.battleBytes);
        blendBattle(memory, float(phase) / float(rate));
    } else {
        battleHeld.clear();
    }
    restorePending.store(true, std::memory_order_relaxed);
}

void scheduleTasks(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const bool resumeFromDraw = restorePending.load(std::memory_order_relaxed);
    restoreDrawPass(memory);
    const bool battle = highFps > 1u && has_battle_task(memory, game);
    const unsigned rate = battle ? highFps : 1u;
    if (ps2VBlankRate() != rate) {
        ps2SetVBlankRate(rate);
        phaseCounter = 0;
        battleCurrent.clear();
        lastLogicTick = 0;
        resetSpeedWindow();
        std::cout << "[highfps] " << (battle ? "battle" : "scene") << " presents " << 60u * rate
                  << " frames per second with game logic at 60" << std::endl;
        if (battle)
            forEachTask(memory, [&](uint32_t task) {
                char name[17]{};
                std::memcpy(name, memory + (task & 0x1ffffffu), 16);
                std::cout << "[highfps:task] " << name << " flags=0x" << std::hex << guestWord(memory, task + task_flags)
                          << (drawTask(memory, task) ? " draw" : " logic") << std::dec << std::endl;
            });
    }
    if (battle) {
        const unsigned phase = phaseCounter;
        phaseCounter = (phaseCounter + 1u) % rate;
        if (phase == 0u) {
            setFrameStep(memory, runtime->eeScheduler().currentVSyncTick(), rate);
            checkBattleSpeed();
        }
        else drawPass(memory, phase, rate, resumeFromDraw);
    }
    originalScheduler(memory, context, runtime);
}
}

bool has_battle_task(const uint8_t *memory, const HighFrameRateGame &layout) {
    if (!memory || !layout.taskHead || layout.battleTask.empty()) return false;
    uint32_t task = guestWord(memory, layout.taskHead) & 0x1ffffffu;
    for (unsigned count = 0; count < 1024u && task && task != layout.taskSentinel && task <= PS2_RAM_SIZE - task_next - 4u; ++count) {
        if (std::strncmp(reinterpret_cast<const char *>(memory + task), layout.battleTask.c_str(), 16) == 0)
            return true;
        task = guestWord(memory, task + task_next) & 0x1ffffffu;
    }
    return false;
}

bool high_frame_rate_blends(float before, float after) {
    const auto interpolable = [](float value) {
        const float magnitude = std::fabs(value);
        return std::isfinite(value) && magnitude > 1e-6f && magnitude < 1e6f;
    };
    if (!interpolable(before) || !interpolable(after) || std::signbit(before) != std::signbit(after)) return false;
    return std::fabs(after - before) <= 64.0f + 0.5f * std::fabs(after);
}

unsigned high_frame_rate_limit(unsigned requested, const std::string &fpsLimit) {
    unsigned rate = std::clamp(requested, 1u, 4u);
    if (const char *forced = std::getenv("OPENKAI2_HIGH_FPS"); forced && *forced)
        rate = std::clamp(unsigned(std::strtoul(forced, nullptr, 10)), 1u, 4u);
    if (const unsigned cap = unsigned(std::strtoul(fpsLimit.c_str(), nullptr, 10)); cap)
        rate = std::clamp(std::min(rate, cap / 60u), 1u, 4u);
    return rate;
}

void install_high_frame_rate(PS2Runtime &runtime, HighFrameRateGame layout, unsigned rate) {
    game = std::move(layout);
    highFps = std::clamp(rate, 1u, 4u);
    if (highFps < 2u || !game.scheduler) return;
    originalScheduler = runtime.lookupFunction(game.scheduler);
    if (!originalScheduler || !runtime.replaceFunction(game.scheduler, scheduleTasks))
        throw std::runtime_error("Cannot bind the game task scheduler");
    if (highFps > 1u) std::cout << "[highfps] battles present " << 60u * highFps << " frames per second" << std::endl;
}

bool high_frame_rate_drawing() { return restorePending.load(std::memory_order_relaxed); }

void reset_high_frame_rate() {
    battleCurrent.clear();
    battlePrevious.clear();
    heldTasks.clear();
    restorePending.store(false, std::memory_order_relaxed);
    phaseCounter = 0;
    lastLogicTick = 0;
    resetSpeedWindow();
}

}
