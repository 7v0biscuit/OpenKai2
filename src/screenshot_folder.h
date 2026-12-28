// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <ctime>
#include <filesystem>
#include <string>

namespace openkai2 {
std::filesystem::path screenshot_folder();
std::filesystem::path next_screenshot_path(const std::filesystem::path &folder, std::time_t when);
std::filesystem::path next_capture_path(const std::filesystem::path &folder, std::time_t when, const std::string &kind,
                                        const std::string &extension);
}
