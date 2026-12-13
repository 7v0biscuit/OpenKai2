// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace openkai2::launcher {
struct HomeMusicTrack {
    unsigned rate = 24000, channels = 1;
    std::vector<int16_t> samples;
};

bool home_music_is_mp3(const std::filesystem::path &path);
HomeMusicTrack load_launcher_music(const std::filesystem::path &path);

inline HomeMusicTrack load_home_music(const std::filesystem::path &path) {
    constexpr std::streamoff limit = 32 * 1024 * 1024;
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const std::streamoff size = file.tellg();
    if (size < 12 || size > limit) throw std::runtime_error("Choose a WAV file smaller than 32 MB");
    std::vector<unsigned char> bytes(static_cast<size_t>(size));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(bytes.data()),size))
        throw std::runtime_error("Cannot read the WAV file");
    const auto tag = [&](size_t pos) {
        return std::string_view(reinterpret_cast<const char*>(bytes.data()+pos),4);
    };
    const auto word = [&](size_t pos) -> unsigned {return unsigned(bytes[pos]) | unsigned(bytes[pos+1])<<8;};
    const auto dword = [&](size_t pos) -> uint32_t {return word(pos) | uint32_t(word(pos+2))<<16;};
    if (tag(0)!="RIFF" || tag(8)!="WAVE" || dword(4)!=bytes.size()-8)
        throw std::runtime_error("The file is not a valid RIFF WAV");
    HomeMusicTrack track;
    unsigned bytesPerSample=0;
    bool floatingPoint=false;
    size_t start=0,length=0;
    size_t pos=12;
    for (; pos+8<=bytes.size();) {
        const size_t chunk=dword(pos+4), begin=pos+8;
        if (chunk>bytes.size()-begin || (chunk&1)>bytes.size()-begin-chunk)
            throw std::runtime_error("The WAV file is incomplete");
        if (tag(pos)=="fmt ") {
            if (bytesPerSample || chunk<16)
                throw std::runtime_error("The WAV has an invalid format header");
            auto encoding=word(begin);
            const auto bits=word(begin+14);
            if (encoding==0xfffeu && chunk>=40 && word(begin+16)>=22) {
                constexpr std::array<unsigned char,12> waveSubtype{0,0,0x10,0,0x80,0,0,0xaa,0,0x38,0x9b,0x71};
                if (std::equal(waveSubtype.begin(),waveSubtype.end(),bytes.begin()+begin+28))
                    encoding=dword(begin+24);
            }
            floatingPoint=encoding==3u;
            if (!((encoding==1u && (bits==8u || bits==16u || bits==24u || bits==32u)) ||
                  (floatingPoint && bits==32u)))
                throw std::runtime_error("Choose an uncompressed PCM or 32-bit float WAV");
            bytesPerSample=bits/8;
            track.channels=word(begin+2);
            track.rate=dword(begin+4);
            const unsigned frameSize=bytesPerSample*track.channels;
            if ((track.channels!=1 && track.channels!=2) || track.rate<8000 || track.rate>96000 ||
                word(begin+12)!=frameSize || dword(begin+8)!=frameSize*track.rate)
                throw std::runtime_error("Choose a mono or stereo WAV file at 8–96 kHz");
        } else if (tag(pos)=="data" && !start) {
            start=begin;
            length=chunk;
        }
        pos=begin+chunk+(chunk&1);
    }
    if (pos!=bytes.size()) throw std::runtime_error("The WAV file has an incomplete chunk header");
    if (!bytesPerSample || !length || length%(bytesPerSample*track.channels))
        throw std::runtime_error("The WAV file has no complete audio samples");
    track.samples.reserve(length/bytesPerSample);
    for (size_t pos=start;pos<start+length;pos+=bytesPerSample) {
        if (floatingPoint) {
            const auto raw=dword(pos);
            float sample;
            std::memcpy(&sample,&raw,sizeof(sample));
            track.samples.push_back(std::isfinite(sample) ?
                int16_t(std::lround(std::clamp(sample,-1.f,1.f)*32767.f)) : 0);
        } else if (bytesPerSample==1) {
            track.samples.push_back(int16_t((int(bytes[pos])-128)*256));
        } else {
            const int sample=int(word(pos+bytesPerSample-2));
            track.samples.push_back(int16_t(sample<32768 ? sample : sample-65536));
        }
    }
    return track;
}

inline HomeMusicTrack make_home_music() {
    HomeMusicTrack track;
    constexpr int seconds=8;
    constexpr double tau=6.283185307179586;
    const size_t length=track.rate*seconds;
    track.samples.resize(length);
    for (size_t i=0;i<length;++i) {
        const double phase=tau*double(i)/length;
        const double breath=0.65+0.20*std::sin(phase)+0.15*std::sin(2*phase);
        const double chord=0.49*std::sin(528*phase)+0.28*std::sin(792*phase)+0.14*std::sin(1056*phase)
                          +0.09*std::sin(1320*phase);
        track.samples[i]=int16_t(3800*breath*chord);
    }
    return track;
}
}
