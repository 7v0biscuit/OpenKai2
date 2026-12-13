// SPDX-License-Identifier: GPL-3.0-only
#include "launcher/home_music.h"

#include <algorithm>
#include <array>
#include <cwctype>

#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_STDIO
#include "../../third_party/minimp3/minimp3_ex.h"

namespace openkai2::launcher {
bool home_music_is_mp3(const std::filesystem::path &path) {
    auto extension = path.extension().wstring();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](wchar_t c) {
        return wchar_t(std::towlower(c));
    });
    return extension == L".mp3";
}

HomeMusicTrack load_launcher_music(const std::filesystem::path &path) {
    if (!home_music_is_mp3(path))
        return load_home_music(path);

    constexpr std::streamoff fileLimit = 32 * 1024 * 1024;
    constexpr size_t sampleLimit = 64 * 1024 * 1024 / sizeof(int16_t);
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const auto size = std::streamoff(file.tellg());
    if (size <= 0 || size > fileLimit)
        throw std::runtime_error("Choose a readable MP3 file up to 32 MB");
    std::vector<uint8_t> compressed(static_cast<size_t>(size));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(compressed.data()), size))
        throw std::runtime_error("Cannot read the MP3 file");

    struct Decoder {
        mp3dec_ex_t value{};
        ~Decoder() { mp3dec_ex_close(&value); }
    } decoder;
    auto &mp3 = decoder.value;
    if (mp3dec_ex_open_buf(&mp3, compressed.data(), compressed.size(), MP3D_DO_NOT_SCAN) ||
        (mp3.info.channels != 1 && mp3.info.channels != 2) || mp3.info.hz < 8000 || mp3.info.hz > 48000)
        throw std::runtime_error("The MP3 has no supported mono or stereo audio");

    HomeMusicTrack track{unsigned(mp3.info.hz), unsigned(mp3.info.channels), {}};
    std::array<mp3d_sample_t, 8192> chunk;
    while (const size_t count = mp3dec_ex_read(&mp3, chunk.data(), chunk.size())) {
        if (count > sampleLimit - track.samples.size())
            throw std::runtime_error("Choose a shorter MP3 track");
        track.samples.insert(track.samples.end(), chunk.begin(), chunk.begin() + count);
    }
    if (mp3.last_error || track.samples.empty() || track.samples.size() % track.channels)
        throw std::runtime_error("The MP3 track is damaged or changes audio format");
    return track;
}
}
