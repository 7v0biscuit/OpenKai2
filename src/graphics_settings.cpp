// SPDX-License-Identifier: GPL-3.0-only
#include "graphics_settings.h"
#include <atomic>
#include <chrono>
#include <stdexcept>
namespace openkai2 {
namespace {
GraphicsSettings options;
std::atomic<int64_t> widescreenScene{0};
std::atomic<int> widescreenOverride{-1};
std::atomic<uint32_t> hudDepth{0}, hudFrameDepth{0};
std::atomic<bool> hudSprites{false};
std::atomic<int64_t> hudScene{0};
int64_t nowMilliseconds() noexcept {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count() + 1;
}
}
void note_widescreen_scene() noexcept { widescreenScene.store(nowMilliseconds(), std::memory_order_relaxed); }
void set_widescreen_scene_override(int value) noexcept { widescreenOverride.store(value, std::memory_order_relaxed); }
bool widescreen_scene_active() noexcept {
    if (const int forced = widescreenOverride.load(std::memory_order_relaxed); forced >= 0) return forced != 0;
    const int64_t last = widescreenScene.load(std::memory_order_relaxed);
    return last && nowMilliseconds() - last < 500;
}
bool widescreen_hud_sprites() noexcept { return hudSprites.load(std::memory_order_relaxed); }
void note_widescreen_hud_scene() noexcept { hudScene.store(nowMilliseconds(), std::memory_order_relaxed); }
void set_widescreen_hud(uint32_t firstDepth, uint32_t secondDepth, bool anySprite) noexcept {
    hudDepth.store(firstDepth, std::memory_order_relaxed);
    hudFrameDepth.store(secondDepth, std::memory_order_relaxed);
    hudSprites.store(anySprite, std::memory_order_relaxed);
}
bool widescreen_hud_wanted(double depth, bool sprite) noexcept {
    const uint32_t first = hudDepth.load(std::memory_order_relaxed), second = hudFrameDepth.load(std::memory_order_relaxed);
    const int64_t battle = hudScene.load(std::memory_order_relaxed);
    const bool spriteHud = sprite && hudSprites.load(std::memory_order_relaxed) && battle && nowMilliseconds() - battle < 500;
    const bool hud = spriteHud || (first && depth == double(first)) || (second && depth == double(second));
    return hud && options.aspect == 1 && widescreen_scene_active();
}
void set_graphics_settings(const GraphicsSettings &s) {
    if (s.width < 640 || s.width > 7680 || s.height < 448 || s.height > 4320 ||
        s.textureFilter > 2 || s.upscaler > 7 || s.antialiasing > 5 || s.aspect > 3 || s.internalScale < 1 || s.internalScale > 4 || s.hdTextures > 4 || s.effect > 6 || s.color > 5 || s.brightness > 3 || s.hud > 1)
        throw std::runtime_error("Invalid display settings");
    options = s;
}
const GraphicsSettings &graphics_settings() noexcept { return options; }
bool texture_filter_enabled(bool original, bool sprite) noexcept {
    if (options.textureFilter == 2 && sprite)
        return original;
    return options.textureFilter == 0 ? original : options.textureFilter == 2;
}
}
