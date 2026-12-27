// SPDX-License-Identifier: GPL-3.0-only
#include "game_soundtrack.h"

#include "disc_image.h"
#include "mods/afs.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>

namespace openkai2::launcher {
namespace {

uint16_t big16(const uint8_t *p) { return uint16_t(p[0] << 8 | p[1]); }
uint32_t big32(const uint8_t *p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }

constexpr unsigned adx_frame_bytes = 18u, adx_frame_samples = 32u;
constexpr size_t header_probe = 0x40u;
constexpr double shortest_track = 40.0, longest_loop_tail = 90.0;

}

std::optional<AdxHeader> parse_adx(const uint8_t *data, size_t size) {
    if (!data || size < header_probe || big16(data) != 0x8000u) return std::nullopt;
    AdxHeader header;
    header.dataOffset = uint32_t(big16(data + 2)) + 4u;
    const unsigned encoding = data[4], frameBytes = data[5], bits = data[6], version = data[0x12], flags = data[0x13];
    header.channels = data[7];
    header.rate = big32(data + 8);
    header.frames = big32(data + 12);
    const unsigned cutoff = big16(data + 0x10);
    if (encoding != 3u || frameBytes != adx_frame_bytes || bits != 4u || flags != 0u || (version != 3u && version != 4u) ||
        header.channels < 1u || header.channels > 2u || header.rate < 8000u || header.rate > 96000u || !header.frames ||
        header.dataOffset < 0x14u || header.dataOffset > size)
        return std::nullopt;
    const uint64_t frameGroups = (uint64_t(header.frames) + adx_frame_samples - 1u) / adx_frame_samples;
    if (frameGroups * adx_frame_bytes * header.channels > size - header.dataOffset) return std::nullopt;
    const size_t loopAt = version == 3u ? 0x18u : 0x24u;
    if (loopAt + 0x10u <= header.dataOffset && big32(data + loopAt)) {
        header.loopStart = big32(data + loopAt + 4u);
        header.loopEnd = big32(data + loopAt + 12u);
        header.loops = header.loopStart < header.loopEnd && header.loopEnd <= header.frames;
        if (!header.loops) header.loopStart = header.loopEnd = 0;
    }
    const double pi = 3.14159265358979323846, root2 = 1.41421356237309504880;
    const double a = root2 - std::cos(2.0 * pi * double(cutoff) / double(header.rate)), b = root2 - 1.0;
    const double c = (a - std::sqrt((a + b) * (a - b))) / b;
    header.coefficient1 = int(std::lround(c * 8192.0));
    header.coefficient2 = int(std::lround(c * c * -4096.0));
    return header;
}

std::vector<int16_t> decode_adx(const uint8_t *data, size_t size, const AdxHeader &header, uint32_t frames) {
    frames = std::min(frames, header.frames);
    const unsigned channels = header.channels;
    std::vector<int16_t> out(size_t(frames) * channels);
    for (unsigned channel = 0; channel < channels; ++channel) {
        int history1 = 0, history2 = 0;
        for (uint32_t first = 0; first < frames; first += adx_frame_samples) {
            const size_t at = header.dataOffset + (size_t(first / adx_frame_samples) * channels + channel) * adx_frame_bytes;
            if (at + adx_frame_bytes > size) throw std::runtime_error("The soundtrack track is incomplete");
            const int scale = int(big16(data + at) & 0x1fffu);
            const uint32_t count = std::min(adx_frame_samples, frames - first);
            for (uint32_t i = 0; i < count; ++i) {
                const uint8_t byte = data[at + 2u + i / 2u];
                int nibble = i & 1u ? byte & 0x0f : byte >> 4;
                if (nibble & 8) nibble -= 16;
                const int predicted = (header.coefficient1 * history1 + header.coefficient2 * history2) >> 12;
                const int sample = std::clamp(nibble * scale + predicted, -32768, 32767);
                out[(size_t(first) + i) * channels + channel] = int16_t(sample);
                history2 = history1;
                history1 = sample;
            }
        }
    }
    return out;
}

std::vector<SoundtrackTrack> list_soundtrack(const std::filesystem::path &image, unsigned game) {
    std::vector<SoundtrackTrack> tracks;
    std::error_code missing;
    if (image.empty() || !std::filesystem::is_regular_file(image, missing)) return tracks;
    const IsoIndex index(image);
    const IsoEntry *archive = index.find("USR/ADX_US.AFS");
    if (!archive) archive = index.find("USR/ADX_USA.AFS");
    if (!archive || archive->directory) return tracks;
    std::ifstream file(image, std::ios::binary);
    const uint64_t base = uint64_t(archive->sector) * 2048u;
    const mods::ReadFn read = [&](uint64_t offset, uint8_t *destination, size_t bytes) {
        if (offset > archive->size || bytes > archive->size - offset) throw std::runtime_error("The soundtrack archive is damaged");
        file.seekg(std::streamoff(base + offset));
        if (!file.read(reinterpret_cast<char *>(destination), std::streamsize(bytes)))
            throw std::runtime_error("Cannot read the soundtrack archive");
    };
    const auto afs = mods::parse_afs(read, archive->size);
    for (const auto &entry : afs.entries) {
        if (entry.size < header_probe) continue;
        uint8_t head[header_probe];
        read(entry.offset, head, sizeof head);
        const auto header = parse_adx(head, entry.size);
        if (!header || header->channels != 2u || !header->loops) continue;
        const double seconds = double(header->frames) / double(header->rate);
        if (seconds < shortest_track) continue;
        tracks.push_back({image, base + entry.offset, entry.size, game, unsigned(tracks.size() + 1u), seconds});
    }
    return tracks;
}

HomeMusicTrack load_soundtrack_track(const SoundtrackTrack &track) {
    std::ifstream file(track.image, std::ios::binary);
    std::vector<uint8_t> bytes(track.size);
    file.seekg(std::streamoff(track.offset));
    if (!file.read(reinterpret_cast<char *>(bytes.data()), std::streamsize(bytes.size())))
        throw std::runtime_error("Cannot read the soundtrack track from the disc");
    const auto header = parse_adx(bytes.data(), bytes.size());
    if (!header) throw std::runtime_error("The soundtrack track is not a supported ADX stream");
    HomeMusicTrack music;
    music.rate = header->rate;
    music.channels = header->channels;
    const uint32_t frames = header->loops ? header->loopEnd : header->frames;
    music.samples = decode_adx(bytes.data(), bytes.size(), *header, frames);
    if (header->loops) {
        music.loopStart = header->loopStart;
        const uint32_t body = header->loopEnd - header->loopStart;
        music.playFrames = size_t(header->loopEnd) + std::min<size_t>(body, size_t(longest_loop_tail * header->rate));
    } else {
        music.playFrames = frames;
    }
    return music;
}

}
