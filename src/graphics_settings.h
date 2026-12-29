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
void set_widescreen_scene_override(int value) noexcept;
void set_widescreen_hud(uint32_t firstDepth, uint32_t secondDepth, bool anySprite) noexcept;
bool widescreen_hud_wanted(double depth, bool sprite) noexcept;
bool widescreen_hud_sprites() noexcept;
void note_widescreen_hud_scene() noexcept;
inline bool fit_widescreen_hud(float *x, const float *y, unsigned count, float left, float width, float height) noexcept {
    if (count == 0u || width <= 0.0f || height <= 0.0f) return false;
    float low = x[0], high = x[0], above = y[0], below = y[0];
    for (unsigned i = 1; i < count; ++i) {
        low = std::min(low, x[i]); high = std::max(high, x[i]);
        above = std::min(above, y[i]); below = std::max(below, y[i]);
    }
    if (high - low >= width * 0.9f || below - above >= height * 0.9f) return false;
    const float centre = left + width * 0.5f;
    for (unsigned i = 0; i < count; ++i) x[i] = centre + (x[i] - centre) * 0.75f;
    return true;
}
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
