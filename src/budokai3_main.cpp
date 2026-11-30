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
#include "high_frame_rate.h"
#include "frame_presenter.h"
#include <raylib.h>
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

struct FpsCounter {
    uint64_t counted = 0;
    unsigned frames = 0, shown = 0;
    double window = 0.0;
    bool hidden = false;
} fpsCounter;

void drawFpsCounter(PS2Runtime &, void *) {
    if (IsKeyPressed(KEY_F7)) fpsCounter.hidden = !fpsCounter.hidden;
    const double now = GetTime();
    if (const uint64_t frame = openkai2::latest_presented_frame(); frame != fpsCounter.counted) {
        fpsCounter.counted = frame;
        ++fpsCounter.frames;
    }
    if (fpsCounter.window == 0.0) fpsCounter.window = now;
    if (now - fpsCounter.window >= 0.5) {
        fpsCounter.shown = unsigned(fpsCounter.frames / (now - fpsCounter.window) + 0.5);
        fpsCounter.frames = 0;
        fpsCounter.window = now;
    }
    if (fpsCounter.hidden) return;
    const float scale = std::max(0.75f, float(GetScreenHeight()) / 1080.0f);
    const std::string value = std::to_string(fpsCounter.shown) + " FPS";
    const int size = int(20.0f * scale + 0.5f);
    const float width = float(MeasureText(value.c_str(), size)), padX = 9.0f * scale, padY = 4.0f * scale;
    const float x = float(GetScreenWidth()) - width - 14.0f * scale - padX * 2.0f, y = 10.0f * scale;
    DrawRectangleRounded({x, y, width + padX * 2.0f, float(size) + padY * 2.0f}, 0.35f, 6, Color{10, 12, 18, 150});
    DrawText(value.c_str(), int(x + padX), int(y + padY), size, Color{245, 245, 240, 230});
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
        if (preferences.fpsCounter)
            runtime.setDebugUiCallbacks([](PS2Runtime &, void *) {}, drawFpsCounter, nullptr, nullptr);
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
        openkai2::HighFrameRateGame highFrameRate;
        highFrameRate.scheduler = 0x144ec0u;
        highFrameRate.taskHead = 0x47e458u;
        highFrameRate.taskSentinel = 0x47e470u;
        highFrameRate.battlePointer = 0x470570u;
        highFrameRate.battleBytes = 0x9000u;
        highFrameRate.frameStep = 0x4703c0u;
        highFrameRate.frameUnit = [](const uint8_t *memory) {
            float unit = 0.0f;
            std::memcpy(&unit, memory + 0x4703bcu, 4);
            return unit;
        };
        highFrameRate.drawTask = [](const char *name, uint32_t flags) {
            return (flags & 0xcu) != 0u || std::strstr(name, "DRAW") != nullptr;
        };
        openkai2::install_high_frame_rate(runtime, std::move(highFrameRate),
                                          openkai2::high_frame_rate_limit(preferences.highFrameRate, fpsLimit));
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
