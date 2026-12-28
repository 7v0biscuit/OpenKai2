// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "screenshot_folder.h"
#include <raylib.h>
#include "rlgl.h"
#include <ctime>
#include <functional>
#include <string>
#include <system_error>
#include <thread>

namespace openkai2 {
inline void take_game_screenshot(std::function<void(std::string)> told) {
    rlDrawRenderBatchActive();
    Image image = LoadImageFromScreen();
    if (!image.data) {
        if (told) told("Could not take a screenshot");
        return;
    }
    std::thread([image, told = std::move(told)]() mutable {
        const auto folder = screenshot_folder();
        std::error_code error;
        std::filesystem::create_directories(folder, error);
        const auto path = next_screenshot_path(folder, std::time(nullptr));
        const bool saved = !error && ExportImage(image, path.string().c_str());
        UnloadImage(image);
        if (told) told(saved ? "Screenshot saved. Find it on the launcher's Screenshots page" : "Could not save the screenshot");
    }).detach();
}
}
