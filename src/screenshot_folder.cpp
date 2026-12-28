// SPDX-License-Identifier: GPL-3.0-only
#include "screenshot_folder.h"
#include "disc_image.h"
#include <cstdio>
#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#endif

namespace openkai2 {
std::filesystem::path screenshot_folder() {
#ifdef _WIN32
    PWSTR pictures = nullptr;
    std::filesystem::path folder;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Pictures, 0, nullptr, &pictures)) && pictures)
        folder = std::filesystem::path(pictures) / L"OpenKai2";
    CoTaskMemFree(pictures);
    if (!folder.empty())
        return folder;
#endif
    return data_directory() / "screenshots";
}

std::filesystem::path next_capture_path(const std::filesystem::path &folder, std::time_t when, const std::string &kind,
                                        const std::string &extension) {
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &when);
#else
    localtime_r(&when, &local);
#endif
    char stamp[64];
    std::snprintf(stamp, sizeof stamp, "%04d-%02d-%02d %02d-%02d-%02d", local.tm_year + 1900, local.tm_mon + 1, local.tm_mday,
                  local.tm_hour, local.tm_min, local.tm_sec);
    const std::string base = "OpenKai2 " + kind + " " + stamp;
    std::error_code error;
    auto path = folder / (base + extension);
    for (int number = 2; std::filesystem::exists(path, error) && number < 1000; ++number)
        path = folder / (base + " (" + std::to_string(number) + ")" + extension);
    return path;
}

std::filesystem::path next_screenshot_path(const std::filesystem::path &folder, std::time_t when) {
    return next_capture_path(folder, when, "game", ".png");
}
}
