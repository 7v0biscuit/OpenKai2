// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cstdint>
#include <filesystem>
namespace openkai2 {
struct GraphicsSettings {
    unsigned width = 1280, height = 720;
    unsigned textureFilter = 0, upscaler = 1, antialiasing = 0;
    unsigned aspect = 0, internalScale = 1, hdTextures = 0, effect = 0, color = 0, brightness = 1, hud = 0;
    std::filesystem::path textureFolder;
    bool borderless = false, vsync = true, automaticScale = false;
};
constexpr unsigned automatic_internal_scale(unsigned displayHeight, bool hdTextures) {
    const unsigned scale = std::clamp((displayHeight + 447u) / 448u, 1u, 4u);
    return hdTextures && scale < 2u ? 2u : scale;
}
void set_graphics_settings(const GraphicsSettings &settings);
const GraphicsSettings &graphics_settings() noexcept;
bool texture_filter_enabled(bool gameFilter, bool sprite = false) noexcept;
void note_widescreen_scene() noexcept;
bool widescreen_scene_active() noexcept;
int test_presentation_filters();
struct DisplayRectangle {
    float x, y, width, height;
};
inline DisplayRectangle display_rectangle(float screenWidth, float screenHeight, float sourceWidth,
                                          float sourceHeight, unsigned aspect, bool widescreenScene = false) {
    if (screenWidth <= 0 || screenHeight <= 0 || sourceWidth <= 0 || sourceHeight <= 0)
        return {};
    const bool originalVideo = aspect == 1 && sourceWidth == 640 && sourceHeight == 448 && !widescreenScene;
    const float ratio = aspect == 0 || originalVideo ? 4.0f / 3.0f
                        : aspect == 1 ? 16.0f / 9.0f
                        : aspect == 2 ? screenWidth / screenHeight
                                      : sourceWidth / sourceHeight;
    const float height = std::min(screenHeight, screenWidth / ratio), width = height * ratio;
    return {(screenWidth - width) * 0.5f, (screenHeight - height) * 0.5f, width, height};
}
}
