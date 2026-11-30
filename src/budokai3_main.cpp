// SPDX-License-Identifier: GPL-3.0-only
#include "disc_image.h"
#include "discord_presence.h"
#include "host_audio.h"
#include "host_session.h"
#include "input_bindings.h"
#include "openkai2_build_revision.h"
#include "display_settings.h"
#include "ee_disc_timing.h"
#include "graphics_settings.h"
#include "launcher/settings.h"
#include "render/gpu_backend.h"
#include "render/async_backend.h"
#include "ps2_runtime.h"
#include "runtime/ee_scheduler.h"
#include "vblank_rate.h"
#include <cmath>
#include <cstring>
#include <algorithm>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

namespace {
openkai2::EeDiscClock eeDisc;
PS2Runtime::RecompiledFunction originalCdRead = nullptr, originalCdSeek = nullptr, originalCdSync = nullptr;
constexpr uint32_t cd_read_entry = 0x119640u, cd_seek_entry = 0x119820u, cd_sync_entry = 0x118c08u;
constexpr unsigned stalled_poll_limit = 64;
uint64_t lastPollTick = 0;
unsigned stalledPolls = 0;
void timedCdRead(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const uint32_t lsn = getRegU32(context, 4), sectors = getRegU32(context, 5);
    originalCdRead(memory, context, runtime);
    if (getRegU32(context, 2) == 1u)
        eeDisc.read(runtime->eeScheduler().currentVSyncTick(), lsn, sectors);
}
void timedCdSeek(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const uint32_t lsn = getRegU32(context, 4);
    originalCdSeek(memory, context, runtime);
    if (getRegU32(context, 2) == 1u)
        eeDisc.seek(runtime->eeScheduler().currentVSyncTick(), lsn);
}
void timedCdSync(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const uint64_t tick = runtime->eeScheduler().currentVSyncTick();
    stalledPolls = tick == lastPollTick ? stalledPolls + 1u : 0u;
    lastPollTick = tick;
    if ((getRegU32(context, 4) & 1u) && eeDisc.busy(tick) && stalledPolls < stalled_poll_limit) {
        setReturnS32(context, 1);
        return;
    }
    originalCdSync(memory, context, runtime);
}

PS2Runtime::RecompiledFunction originalScheduler = nullptr;
constexpr uint32_t scheduler_entry = 0x144ec0u, task_head = 0x47e458u, task_sentinel = 0x47e470u;
constexpr uint32_t task_flags = 0x14u, task_function = 0x1cu, task_next = 0x28u;
constexpr uint32_t battle_pointer = 0x470570u, battle_bytes = 0x9000u;
constexpr uint32_t frame_step = 0x4703c0u, frame_unit = 0x4703bcu;
unsigned highFps = 1, highFpsPhase = 0;
uint64_t lastLogicTick = 0;
bool restorePending = false;
uint32_t battleBase = 0;
std::vector<uint8_t> battlePrevious, battleCurrent, battleHeld;
std::vector<std::pair<uint32_t, uint32_t>> heldTasks;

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
    const uint32_t base = guestWord(memory, battle_pointer) & 0x1ffffffu;
    return base >= 0x100000u && base <= PS2_RAM_SIZE - battle_bytes ? base : 0u;
}

bool interpolable(float value) {
    const float magnitude = std::fabs(value);
    return std::isfinite(value) && magnitude > 1e-6f && magnitude < 1e6f;
}

void blendBattle(uint8_t *memory, float weight) {
    float *target = reinterpret_cast<float *>(memory + battleBase);
    const float *before = reinterpret_cast<const float *>(battlePrevious.data());
    const float *after = reinterpret_cast<const float *>(battleCurrent.data());
    for (size_t i = 0; i < battle_bytes / 4; ++i) {
        const float a = before[i], b = after[i];
        if (a == b || target[i] != b || !interpolable(a) || !interpolable(b)) continue;
        if (std::fabs(b - a) > 64.0f + 0.5f * std::fabs(b)) continue;
        target[i] = a + (b - a) * weight;
    }
}

template <typename Visit>
void forEachTask(const uint8_t *memory, Visit visit) {
    uint32_t task = guestWord(memory, task_head);
    for (unsigned count = 0; task && (task & 0x1ffffffu) != task_sentinel && count < 1024; ++count) {
        visit(task);
        task = guestWord(memory, task + task_next);
    }
}

bool drawTask(const uint8_t *memory, uint32_t task) {
    if (guestWord(memory, task + task_flags) & 0xcu) return true;
    char name[17]{};
    std::memcpy(name, memory + (task & 0x1ffffffu), 16);
    return std::strstr(name, "DRAW") != nullptr;
}

bool battleRunning(const uint8_t *memory) {
    bool found = false;
    forEachTask(memory, [&](uint32_t task) {
        if (std::strncmp(reinterpret_cast<const char *>(memory + (task & 0x1ffffffu)), "[BTL] MAIN", 16) == 0) found = true;
    });
    return found;
}

void restoreDrawPass(uint8_t *memory) {
    if (!restorePending) return;
    restorePending = false;
    for (const auto &[task, function] : heldTasks)
        if (guestWord(memory, task + task_function) == 0u) setGuestWord(memory, task + task_function, function);
    heldTasks.clear();
    if (battleBase && battleHeld.size() == battle_bytes && battleBase == battleAddress(memory))
        std::memcpy(memory + battleBase, battleHeld.data(), battle_bytes);
}

void scheduleTasks(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const bool resumeFromDraw = restorePending;
    restoreDrawPass(memory);
    const bool battle = highFps > 1 && battleRunning(memory);
    const unsigned rate = battle ? highFps : 1u;
    if (ps2VBlankRate() != rate) {
        ps2SetVBlankRate(rate);
        highFpsPhase = 0;
        battleCurrent.clear();
        std::cout << "[highfps] " << (battle ? "battle" : "scene") << " presents " << 60u * rate << " frames per second with game logic at 60" << std::endl;
    }
    const uint64_t tick = runtime->eeScheduler().currentVSyncTick();
    if (!battle) {
        originalScheduler(memory, context, runtime);
        return;
    }
    const unsigned phase = highFpsPhase;
    highFpsPhase = (highFpsPhase + 1u) % rate;
    if (phase == 0u) {
        const uint64_t elapsed = lastLogicTick && tick > lastLogicTick ? tick - lastLogicTick : rate;
        lastLogicTick = tick;
        const float frames = float(std::clamp<uint64_t>((elapsed + rate / 2u) / rate, 1u, 4u));
        float unit = 0.0f;
        std::memcpy(&unit, memory + frame_unit, 4);
        if (std::isfinite(unit) && unit > 0.0f) {
            const float step = frames * unit;
            std::memcpy(memory + frame_step, &step, 4);
        }
        originalScheduler(memory, context, runtime);
        return;
    }
    const uint32_t base = battleAddress(memory);
    if (base && !resumeFromDraw) {
        if (base != battleBase || battleCurrent.size() != battle_bytes) battlePrevious.assign(memory + base, memory + base + battle_bytes);
        else battlePrevious.swap(battleCurrent);
        battleBase = base;
        battleCurrent.assign(memory + base, memory + base + battle_bytes);
    }
    forEachTask(memory, [&](uint32_t task) {
        const uint32_t function = guestWord(memory, task + task_function);
        if (!drawTask(memory, task) && int32_t(function) > 0) {
            heldTasks.emplace_back(task, function);
            setGuestWord(memory, task + task_function, 0u);
        }
    });
    if (base && base == battleBase && battleCurrent.size() == battle_bytes && battlePrevious.size() == battle_bytes) {
        battleHeld.assign(memory + base, memory + base + battle_bytes);
        blendBattle(memory, float(phase) / float(rate));
    } else {
        battleHeld.clear();
    }
    restorePending = true;
    originalScheduler(memory, context, runtime);
}

int usage() {
    std::cerr << "Usage: OpenKai2 [--renderer=auto|vulkan|opengl|cpu] [--fps-limit=N] <Budokai 3 USA ISO>\n";
    return 2;
}
}

int main(int argc, char* argv[]) {
    openkai2::StartupLog log;
    try {
        std::vector<std::string> positional;
        std::string renderer = "auto", fpsLimit;
        for (int i = 1; i < argc; ++i) {
            const std::string argument = argv[i];
            if (argument.rfind("--renderer=", 0u) == 0u) renderer = argument.substr(11u);
            else if (argument.rfind("--fps-limit=", 0u) == 0u) fpsLimit = argument.substr(12u);
            else positional.push_back(argument);
        }
        if (positional.size() != 1u || positional[0] == "--help" || positional[0] == "-h") return usage();
        const std::filesystem::path image = positional[0];
        openkai2::launcher::Settings preferences;
        try { preferences = openkai2::launcher::read_settings(openkai2::launcher::settings_path()); }
        catch (const std::exception& error) { std::cerr << "[settings] " << error.what() << "; using defaults\n"; }
        openkai2::set_host_audio_options({preferences.audio, preferences.volume});
        openkai2::input::set_active(preferences.controls);
        openkai2::input::set_keyboard_left_stick(true);
        if (fpsLimit.empty()) fpsLimit = std::to_string(preferences.fps);
        openkai2::set_window_fps_limit(openkai2::parse_window_fps_limit(fpsLimit));
        openkai2::GraphicsSettings display;
        display.width = preferences.width; display.height = preferences.height;
        display.textureFilter = preferences.textureFilter; display.upscaler = preferences.upscaler;
        display.antialiasing = preferences.antialiasing; display.aspect = preferences.aspect;
        display.internalScale = preferences.internalScale; display.automaticScale = display.internalScale == 0u;
        display.effect = std::min(preferences.imageEffect, 5u); display.brightness = std::min(preferences.brightness, 3u);
        if (display.internalScale == 0u)
            display.internalScale = openkai2::automatic_internal_scale(preferences.height, false);
        display.borderless = preferences.windowMode != 0; display.vsync = preferences.vsync;
        openkai2::set_graphics_settings(display);
        openkai2::set_renderer_preference(renderer);
        openkai2::set_asynchronous_raster(true);
        std::optional<openkai2::DiscordPresence> presence(std::in_place);
        presence->update(openkai2::discord::Scene::budokai3_start);
        presence->enable(preferences.discordPresence);
        presence->watch_enabled([]{ return openkai2::launcher::read_settings(openkai2::launcher::settings_path()).discordPresence; });
        log.open("budokai3.log");
        openkai2::use_full_host_performance();
        std::cout << "[build] source_revision=" OPENKAI2_SOURCE_REVISION " renderer=" << renderer << " presentation=async" << std::endl;
        std::cout << "[budokai3] Budokai 2.5 gameplay renderer=" << renderer << " size=" << display.width << 'x' << display.height
                  << " internal_scale=" << display.internalScale << " upscaler=" << display.upscaler << std::endl;
        openkai2::DiscOptions options;
        options.expected_executable_sha256 = openkai2::budokai3_elf_sha256;
        options.executable_name = "SLUS_209.98";
        options.game_name = "Budokai 3";
        size_t verified = 0;
        options.progress = [&verified](const std::string& message) {
            if (message.rfind("Verifying ", 0) == 0 && ++verified > 1 && verified % 128 != 0) return;
            std::cout << "[disc] " << message << std::endl;
        };
        const auto disc = openkai2::prepare_disc(image, openkai2::default_cache_directory(), options);
        std::cout << "[disc] Verified " << disc.files.size() << " files; ISO SHA-256: " << disc.image_sha256 << std::endl;
        PS2Runtime runtime;
        if (!runtime.initialize("OpenKai2 | Dragon Ball Z: Budokai 3"))
            throw std::runtime_error("Runtime initialization failed");
        if (!runtime.loadELF(disc.executable.string()))
            throw std::runtime_error("Cannot load the verified Budokai 3 executable");
        auto paths = PS2Runtime::getIoPaths();
        paths.cdImage = std::filesystem::absolute(image);
        PS2Runtime::setIoPaths(paths);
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
        const char* discMode = std::getenv("OPENKAI2_DISC_TIMING");
        eeDisc.enable(!(discMode && std::string(discMode) == "instant") && preferences.ps2LoadTimes);
        originalCdRead = runtime.lookupFunction(cd_read_entry);
        originalCdSeek = runtime.lookupFunction(cd_seek_entry);
        originalCdSync = runtime.lookupFunction(cd_sync_entry);
        if (!originalCdRead || !originalCdSeek || !originalCdSync || !runtime.replaceFunction(cd_read_entry, timedCdRead) ||
            !runtime.replaceFunction(cd_seek_entry, timedCdSeek) || !runtime.replaceFunction(cd_sync_entry, timedCdSync))
            throw std::runtime_error("Cannot bind the Budokai 3 disc reads");
        highFps = std::clamp(preferences.highFrameRate, 1u, 4u);
        if (const char *rate = std::getenv("OPENKAI2_HIGH_FPS"); rate && *rate)
            highFps = std::clamp(unsigned(std::strtoul(rate, nullptr, 10)), 1u, 4u);
        if (const unsigned cap = unsigned(std::strtoul(fpsLimit.c_str(), nullptr, 10)); cap)
            highFps = std::clamp(std::min(highFps, cap / 60u), 1u, 4u);
        if (highFps > 1u) std::cout << "[highfps] battles present " << 60u * highFps << " frames per second" << std::endl;
        originalScheduler = runtime.lookupFunction(scheduler_entry);
        if (!originalScheduler || !runtime.replaceFunction(scheduler_entry, scheduleTasks))
            throw std::runtime_error("Cannot bind the Budokai 3 task scheduler");
        std::cout << "[cdvd:timing] game reads " << (eeDisc.enabled() ? "take PS2 drive time (4x DVD CAV, 30/100 ms seeks)"
                                                                       : "are as fast as this PC allows") << std::endl;
        presence->update(openkai2::discord::Scene::budokai3);
        runtime.run();
        presence.reset();
        std::cout.flush();
        std::cerr.flush();
        std::_Exit(0);
    } catch (const std::exception& error) {
        std::cerr << "[budokai3] " << error.what() << std::endl;
    }
    std::cout.flush();
    std::cerr.flush();
    std::_Exit(1);
}
