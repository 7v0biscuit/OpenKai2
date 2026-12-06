// SPDX-License-Identifier: GPL-3.0-only
#include "audio_stretch.h"
#include <cmath>
#include <iostream>
#include <memory>
#include <stdexcept>
using namespace openkai2;
namespace {
void require(bool good, const char *why) {
    if (!good)
        throw std::runtime_error(why);
}
struct Stream {
    StereoAudioQueue queue;
    StretchedPlayback playback;
    size_t position = 0;
    static float sample(size_t frame) {
        return float(int16_t(10000 * std::sin(frame * (2 * 3.141592653589793 * 440 / 48000)))) / 32768;
    }
    void feed(size_t count) {
        std::vector<int16_t> data(count * 2);
        for (size_t i = 0; i < count; ++i, ++position) {
            data[i * 2] = int16_t(sample(position) * 32768);
            data[i * 2 + 1] = -data[i * 2];
        }
        require(queue.push(data) == count, "Audio producer overflowed");
    }
};
void continuous(double rate, bool bursty) {
    auto s = std::make_unique<Stream>();
    double owed = 0, minTempo = 2;
    uint32_t random = 1;
    size_t gaps = 0, crossings = 0, measured = 0;
    float previous = 0;
    for (unsigned step = 0; step < 3000; ++step) {
        random = random * 1664525u + 1013904223u;
        owed += rate * 1024 * (bursty ? .6 + .8 * double(random >> 8) / (1u << 24) : 1.0);
        const auto count = size_t(owed / 512) * 512;
        owed -= count;
        s->feed(count);
        std::vector<float> out(2048);
        s->playback.render(s->queue, out);
        if (step <= 600)
            continue;
        minTempo = std::min(minTempo, s->playback.speed());
        for (size_t i = 0; i < 1024; ++i) {
            require(std::abs(out[i * 2] + out[i * 2 + 1]) < 1e-6, "Stereo phase changed");
            if (previous <= 0 && out[i * 2] > 0)
                ++crossings;
            previous = out[i * 2];
            ++measured;
        }
        for (size_t i = 0; i < 1024; i += 64)
            gaps += std::abs(out[i * 2]) + std::abs(out[(i + 16) * 2]) + std::abs(out[(i + 32) * 2]) < 1e-4;
    }
    const double pitch = double(crossings) * 48000 / measured;
    std::cout << "rate=" << rate << " bursty=" << bursty << " gaps=" << gaps << " min_tempo=" << minTempo
              << " pitch=" << pitch << '\n';
    require(gaps == 0, "Slow or bursty audio left silent gaps");
    require(std::abs(pitch - 440) < 5, "Time stretching changed pitch");
    require(minTempo > rate * .7, "Playback tempo collapsed");
}
void neverRepeats(double rate) {
    StereoAudioQueue queue;
    auto playback = std::make_unique<StretchedPlayback>();
    size_t position = 0, backwards = 0, pulls = 0, stretched = 0;
    uint32_t random = 7;
    double frame = 0, nextFrame = 0, nextPull = 0;
    float previous = 0;
    while (nextPull < 80.0) {
        if (nextFrame <= nextPull) {
            random = random * 1664525u + 1013904223u;
            frame += 1.0 / 60.0 / rate;
            nextFrame = frame + (double(random >> 8) / (1u << 24) - .5) * .016;
            std::vector<int16_t> data(800 * 2);
            for (size_t i = 0; i < 800; ++i, ++position)
                data[i * 2] = data[i * 2 + 1] = int16_t(position % 16384u);
            require(queue.push(data) == 800, "Audio producer overflowed");
            continue;
        }
        nextPull += .02;
        std::vector<float> out(960 * 2);
        playback->render(queue, out);
        if (++pulls <= 500)
            continue;
        stretched += playback->stretching();
        for (size_t i = 0; i < 960; ++i) {
            const float value = out[i * 2];
            if (value < previous - 1e-4f && previous < .45f && value > .05f)
                ++backwards;
            previous = value;
        }
    }
    std::cout << "rate=" << rate << " jittered backwards=" << backwards << " stretched=" << stretched
              << " underruns=" << playback->underruns() << '\n';
    require(stretched == 0, "A game running close to full speed was time-stretched, which doubles the music");
    require(backwards == 0, "Music played part of itself a second time");
    require(playback->underruns() == 0, "Steady game audio ran dry");
}
void recoversWithoutRepeating(double slow) {
    StereoAudioQueue queue;
    auto playback = std::make_unique<StretchedPlayback>();
    size_t position = 0, backwards = 0, recoveries = 0, pulls = 0;
    double frame = 0, nextPull = 0;
    float previous = 0;
    bool wasStretching = false;
    while (nextPull < 90.0) {
        const double rate = std::fmod(nextPull, 30.0) < 10.0 ? slow : 1.0;
        if (frame <= nextPull) {
            frame += 1.0 / 60.0 / rate;
            std::vector<int16_t> data(800 * 2);
            for (size_t i = 0; i < 800; ++i, ++position) {
                data[i * 2] = int16_t(12000 * std::sin(2 * 3.141592653589793 * double(position % 96u) / 96.0));
                data[i * 2 + 1] = int16_t((16383u - position % 16384u) / 8u);
            }
            require(queue.push(data) == 800, "Audio producer overflowed");
            continue;
        }
        nextPull += .02;
        std::vector<float> out(960 * 2);
        playback->render(queue, out);
        const bool stretching = playback->stretching();
        recoveries += wasStretching && !stretching;
        wasStretching = stretching;
        if (++pulls <= 200 || stretching) {
            previous = out[960 * 2 - 1];
            continue;
        }
        for (size_t i = 0; i < 960; ++i) {
            const float value = out[i * 2 + 1];
            if (value > previous + .002f && previous > .005f && value < .055f)
                ++backwards;
            previous = value;
        }
    }
    std::cout << "slow=" << slow << " recoveries=" << recoveries << " backwards=" << backwards << '\n';
    require(recoveries > 0, "Playback never left time stretching after the game recovered");
    require(backwards == 0, "Music repeated itself when the game returned to full speed");
}
void driftIsClean(double rate) {
    StereoAudioQueue queue;
    auto playback = std::make_unique<StretchedPlayback>();
    const double tone = 2 * 3.141592653589793 * 6000 / 48000;
    size_t position = 0, pulls = 0, glitches = 0, measured = 0;
    double owed = 0, worst = 0;
    float before = 0, previous = 0;
    std::vector<double> residuals;
    for (double time = 0; time < 120.0; time += .02) {
        owed += 960 * rate;
        const auto count = size_t(owed);
        owed -= double(count);
        std::vector<int16_t> data(count * 2);
        for (size_t i = 0; i < count; ++i, ++position)
            data[i * 2] = data[i * 2 + 1] = int16_t(9830 * std::sin(position * tone));
        require(queue.push(data) == count, "Audio producer overflowed");
        std::vector<float> out(960 * 2);
        playback->render(queue, out);
        if (++pulls <= 1500)
            continue;
        for (size_t i = 0; i < 960; ++i) {
            const float value = out[i * 2];
            const double residual = std::abs(double(value) - 2 * std::cos(tone) * previous + before);
            residuals.push_back(residual);
            before = previous;
            previous = value;
            ++measured;
        }
    }
    auto sorted = residuals;
    std::nth_element(sorted.begin(), sorted.begin() + sorted.size() / 2, sorted.end());
    const double typical = sorted[sorted.size() / 2], limit = std::max(typical * 6, 2.0e-3);
    for (size_t i = 2; i < residuals.size(); ++i) {
        worst = std::max(worst, residuals[i]);
        glitches += residuals[i] > limit;
    }
    std::cout << "rate=" << rate << " drift typical=" << typical << " worst=" << worst << " glitches=" << glitches
              << " underruns=" << playback->underruns() << " skips=" << playback->skips() << '\n';
    require(measured > 1000000, "Drift test did not play");
    require(playback->underruns() == 0 && playback->skips() == 0, "A small clock difference interrupted playback");
    require(glitches == 0, "A small clock difference between the game and the sound card clicked");
}
}
int main() {
    try {
        for (double rate : {.99993, .9995, 1.0005, 1.002})
            driftIsClean(rate);
        for (double rate : {.4, .7, .93, 1.0})
            continuous(rate, false);
        continuous(.93, true);
        for (double rate : {1.0, .99, .98, .97, .96})
            neverRepeats(rate);
        for (double slow : {.5, .7, .85})
            recoversWithoutRepeating(slow);
        auto s = std::make_unique<Stream>();
        s->feed(StretchedPlayback::prefill + 512);
        for (unsigned step = 0; step < 80; ++step) {
            std::vector<float> out(2048);
            s->playback.render(s->queue, out);
            for (size_t i = 0; i < 1024; ++i) {
                const auto frame = step * 1024 + i;
                if (frame < 512)
                    continue;
                require(out[i * 2] == Stream::sample(frame) && out[i * 2 + 1] == -Stream::sample(frame),
                        "Full-speed PCM was changed");
            }
            s->feed(1024);
        }
        s->queue.discardPending();
        std::vector<float> stop(2048);
        s->playback.render(s->queue, stop);
        std::fill(stop.begin(), stop.end(), 0);
        s->playback.render(s->queue, stop);
        require(std::all_of(stop.begin(), stop.end(), [](float f) { return f == 0; }),
                "Stopped audio continued");
        std::cout << "Audio playback checks passed.\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
