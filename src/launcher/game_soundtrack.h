// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "home_music.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

namespace openkai2::launcher {

struct AdxHeader {
    unsigned channels = 0, rate = 0;
    uint32_t frames = 0, dataOffset = 0, loopStart = 0, loopEnd = 0;
    int coefficient1 = 0, coefficient2 = 0;
    bool loops = false;
};

std::optional<AdxHeader> parse_adx(const uint8_t *data, size_t size);
std::vector<int16_t> decode_adx(const uint8_t *data, size_t size, const AdxHeader &header, uint32_t frames);

struct SoundtrackTrack {
    std::filesystem::path image;
    uint64_t offset = 0;
    uint32_t size = 0;
    unsigned game = 0, number = 0;
    double seconds = 0;
};

std::vector<SoundtrackTrack> list_soundtrack(const std::filesystem::path &image, unsigned game);
HomeMusicTrack load_soundtrack_track(const SoundtrackTrack &track);

}
