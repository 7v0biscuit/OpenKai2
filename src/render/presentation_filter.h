// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "raylib.h"
#include <array>
#include <cstdint>
namespace openkai2 {
class PresentationFilter {
  public:
    ~PresentationFilter() { close(); }
    void draw(Texture2D frame, Rectangle source, Rectangle destination, uint64_t generation = 0);
    void close();

  private:
    void drawImage(Texture2D frame, Rectangle source, Rectangle destination, bool cacheOutput);
    void drawFsr(Texture2D frame, Rectangle source, Rectangle destination, bool cacheOutput);
    void drawCached(Rectangle destination);
    bool sharpenAfterDownsample(Texture2D frame, Rectangle source, Rectangle destination);
    void applyEffect(unsigned effect, int w, int h, float gameRows);
    std::array<uint64_t,12> cacheKey_{};
    bool cacheValid_ = false;
    uint64_t processed_ = 0, reused_ = 0;
    Shader edge_{}, cubic_{}, linear_{}, easu_{}, rcas_{}, lanczos_{}, sharp_{}, downsample_{}, fxaaHigh_{}, fxaaUltra_{};
    Shader sharpenFx_{}, vibranceFx_{}, scanlineFx_{}, glowFx_{}, gradeFx_{}, lightingFx_{}, colorFx_{}, nfaa_{}, dlaa_{}, mitchell_{};
    RenderTexture2D target_{}, fsrTarget_{}, output_{}, effectTarget_{};
};
int test_presentation_filters();
Rectangle last_game_area();
}
