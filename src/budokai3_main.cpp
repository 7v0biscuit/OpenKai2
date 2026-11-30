// SPDX-License-Identifier: GPL-3.0-only
#include "companion_game.h"
#include "disc_image.h"
#include "ps2_runtime.h"
#include <cstring>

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
    game.prepare = [](PS2Runtime &) {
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
