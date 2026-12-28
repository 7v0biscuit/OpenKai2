// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "screenshot_folder.h"
#include "render/presentation_filter.h"
#include <raylib.h>
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <ctime>
#include <functional>
#include <string>
#include <system_error>
#include <thread>

namespace openkai2 {
inline Rectangle game_capture_area(int imageWidth, int imageHeight) {
    const Rectangle area = last_game_area();
    const float scale = GetScreenWidth() > 0 ? float(imageWidth) / float(GetScreenWidth()) : 1.0f;
    const float left = std::max(0.0f, area.x * scale), top = std::max(0.0f, area.y * scale);
    const float right = std::min(float(imageWidth), (area.x + area.width) * scale);
    const float bottom = std::min(float(imageHeight), (area.y + area.height) * scale);
    if (area.width <= 0 || area.height <= 0 || right - left < 16 || bottom - top < 16)
        return {0, 0, float(imageWidth), float(imageHeight)};
    return {std::round(left), std::round(top), std::round(right - left), std::round(bottom - top)};
}

inline void take_game_screenshot(std::function<void(std::string)> told) {
    rlDrawRenderBatchActive();
    Image image = LoadImageFromScreen();
    if (!image.data) {
        if (told) told("Could not take a screenshot");
        return;
    }
    const Rectangle area = game_capture_area(image.width, image.height);
    std::thread([image, area, told = std::move(told)]() mutable {
        if (area.width != float(image.width) || area.height != float(image.height))
            ImageCrop(&image, area);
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
