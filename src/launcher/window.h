// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <filesystem>
#include <optional>
namespace openkai2::launcher {
struct LaunchDiscs {
    std::filesystem::path budokai2, budokai1, budokai3;
    std::optional<unsigned> gameplay;
};
int run_window(const LaunchDiscs &discs = {}, unsigned guideProcess = 0);
}
