// SPDX-License-Identifier: GPL-3.0-only
#include "disc_image.h"
#include "discord_presence.h"
#include "host_audio.h"
#include "host_session.h"
#include "input_bindings.h"
#include "openkai2_build_revision.h"
#include "display_settings.h"
#include "graphics_settings.h"
#include "launcher/settings.h"
#include "render/gpu_backend.h"
#include "render/async_backend.h"
#include "ps2_runtime.h"
#include "runtime/ee_scheduler.h"
#include <algorithm>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace {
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
        openkai2::DiscordPresence presence;
        presence.enable(preferences.discordPresence);
        presence.watch_enabled([]{ return openkai2::launcher::read_settings(openkai2::launcher::settings_path()).discordPresence; });
        presence.update("Starting Budokai 3", "Verifying game disc");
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
        std::cout << "[cdvd:timing] game reads are as fast as this PC allows; PS2 load times are not yet supported in Budokai 2.5" << std::endl;
        presence.update("Playing Budokai 3", "In game");
        runtime.run();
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
