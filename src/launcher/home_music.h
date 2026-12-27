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
    size_t loopStart = 0, playFrames = 0;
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
    track.rate=32000;
    track.channels=2;
    constexpr double tau=6.283185307179586,pi=3.141592653589793;
    constexpr int chords=4,notes=5,voices=3;
    constexpr double span=12.0,fade=4.0;
    constexpr int voicing[chords][notes]={{50,57,61,64,69},{47,54,57,62,66},{43,50,54,59,64},{45,52,55,59,62}};
    const double rate=double(track.rate);
    const size_t frames=size_t(span*chords*rate);
    std::vector<float> left(frames),right(frames);
    constexpr size_t tableSize=4096;
    std::array<float,tableSize+1> pad{},pure{};
    for (size_t i=0;i<=tableSize;++i) {
        const double phase=tau*double(i)/double(tableSize);
        pad[i]=float(std::sin(phase)+.22*std::sin(2*phase)+.07*std::sin(3*phase));
        pure[i]=float(std::sin(phase));
    }
    const auto lookup=[&](const std::array<float,tableSize+1>& table,double cycles) {
        const double position=(cycles-std::floor(cycles))*double(tableSize);
        const size_t index=size_t(position);
        const float part=float(position-double(index));
        return table[index]+(table[index+1]-table[index])*part;
    };
    const auto hz=[](double note){return 440.0*std::pow(2.0,(note-69.0)/12.0);};
    const auto wrap=[&](double seconds){
        const double total=double(frames);
        double index=std::fmod(seconds*rate,total);
        if (index<0) index+=total;
        return size_t(index)%frames;
    };
    for (int chord=0;chord<chords;++chord) {
        const double begin=double(chord)*span-fade/2,length=span+fade;
        const size_t count=size_t(length*rate);
        const size_t first=wrap(begin);
        struct Voice { double frequency,offset; float left,right,level; };
        std::vector<Voice> voiceList;
        for (int note=0;note<notes;++note)
            for (int voice=0;voice<voices;++voice) {
                const double pan=std::clamp(-.45+.9*double(note)/double(notes-1)+.22*double(voice-1),-.8,.8);
                const double angle=(pan+1.0)*pi/4.0;
                voiceList.push_back({hz(voicing[chord][note])*(1.0+.0021*double(voice-1)),.13*double(note*voices+voice+chord*7),
                                     float(std::cos(angle)),float(std::sin(angle)),note==0 ? .1f : .075f});
            }
        const double bass=hz(voicing[chord][0]-12);
        for (size_t i=0;i<count;++i) {
            const double t=double(i)/rate;
            const double envelope=t<fade ? .5-.5*std::cos(pi*t/fade) : t>length-fade ? .5-.5*std::cos(pi*(length-t)/fade) : 1.0;
            float l=0,r=0;
            for (size_t v=0;v<voiceList.size();++v) {
                const auto& voice=voiceList[v];
                const float swell=1.f+.25f*lookup(pure,t*(.07+.013*double(v%notes))+voice.offset);
                const float value=lookup(pad,voice.frequency*t+voice.offset)*voice.level*swell;
                l+=value*voice.left;
                r+=value*voice.right;
            }
            const float low=lookup(pure,bass*t)*.16f;
            const size_t at=(first+i)%frames;
            left[at]+=float(envelope)*(l+low);
            right[at]+=float(envelope)*(r+low);
        }
    }
    uint32_t seed=0x2b7e1516u;
    const auto random=[&]{seed=seed*1664525u+1013904223u;return double(seed>>8)/double(1u<<24);};
    for (int chord=0;chord<chords;++chord)
        for (int hit=0;hit<7;++hit) {
            if (random()<.25) continue;
            const double when=double(chord)*span+double(hit)*1.7+random()*.5;
            const int note=voicing[chord][1+int(random()*double(notes-1))]+(random()<.6 ? 12 : 24);
            const double frequency=hz(note);
            const double pan=random()*1.2-.6;
            const float level=float(.05+.035*random());
            const size_t count=size_t(4.0*rate);
            const size_t first=wrap(when);
            for (int echo=0;echo<4;++echo) {
                const float gain=level*(echo==0 ? 1.f : echo==1 ? .38f : echo==2 ? .18f : .08f);
                const double side=echo%2 ? -pan : pan;
                const float toLeft=float(std::cos((side+1.0)*pi/4.0)),toRight=float(std::sin((side+1.0)*pi/4.0));
                const size_t shift=size_t(double(echo)*.42*rate);
                for (size_t i=0;i<count;++i) {
                    const double t=double(i)/rate;
                    const double attack=std::min(1.0,t/.004);
                    const double value=attack*std::exp(-t/1.1)*(lookup(pure,frequency*t)+.35*std::exp(-t/.4)*lookup(pure,2.0*frequency*t)+
                                                               .18*std::exp(-t/.25)*lookup(pure,3.01*frequency*t));
                    const size_t at=(first+shift+i)%frames;
                    left[at]+=gain*float(value)*toLeft;
                    right[at]+=gain*float(value)*toRight;
                }
            }
        }
    float peak=0;
    for (size_t i=0;i<frames;++i) peak=std::max({peak,std::abs(left[i]),std::abs(right[i])});
    const float scale=peak>0 ? .6f*32767.f/peak : 0.f;
    track.samples.resize(frames*2);
    for (size_t i=0;i<frames;++i) {
        track.samples[i*2]=int16_t(std::lround(left[i]*scale));
        track.samples[i*2+1]=int16_t(std::lround(right[i]*scale));
    }
    return track;
}
}
