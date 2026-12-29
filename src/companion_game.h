// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "discord_presence.h"
#include "high_frame_rate.h"
#include <cstdint>
#include <functional>
#include <string>

class StateArchive;

class PS2Runtime;

namespace openkai2 {

struct CompanionGame {
    std::string name;
    std::string tag;
    std::string mode;
    std::string windowTitle;
    std::string executableName;
    std::string executableSha256;
    discord::Scene starting = discord::Scene::launcher;
    discord::Scene playing = discord::Scene::launcher;
    uint32_t cdRead = 0;
    uint32_t cdSeek = 0;
    uint32_t cdSync = 0;
    std::function<void(PS2Runtime &)> prepare;
    std::string variantFlag;
    std::string variantMode;
    std::function<void(PS2Runtime &)> prepareVariant;
    std::function<void()> variantOverlay;
    std::function<void(StateArchive &)> variantState;
    std::function<void(StateArchive &)> hostState;
    std::function<void(unsigned)> cpuDifficulty;
    std::function<void(bool)> randomizer;
    std::string randomizerModes;
    std::function<std::string()> takeNotice;
    std::function<bool(const std::string &)> option;
    std::function<bool()> serving;
    std::function<bool()> serverWindow;
    std::function<bool()> linked;
    std::function<bool(const uint8_t *)> battleActive;
    std::function<float(const uint8_t *)> opponentHealth;
    std::function<bool(bool)> fightHost;
    std::function<void(const std::string &, const std::string &)> fightStart;
    std::function<void()> fightPresent;
    std::function<void()> fightStop;
    HighFrameRateGame highFrameRate;
};

int run_companion_game(int argc, char *argv[], CompanionGame game);

}
