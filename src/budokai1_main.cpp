// SPDX-License-Identifier: GPL-3.0-only
#include "companion_game.h"
#include "disc_image.h"
#include "ps2_runtime.h"

int main(int argc, char *argv[]) {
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
    return openkai2::run_companion_game(argc, argv, std::move(game));
}
