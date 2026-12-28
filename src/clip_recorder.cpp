// SPDX-License-Identifier: GPL-3.0-only
#include "clip_recorder.h"
#include "machine_state.h"
#include "screenshot_folder.h"
#include "game_screenshot.h"
#include <raylib.h>
#include "rlgl.h"
#define MSF_GIF_IMPL
#include "external/msf_gif.h"
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <ctime>
#include <deque>
#include <mutex>
#include <thread>

namespace openkai2::clip {
namespace {
constexpr int height_limit = 360;
constexpr uint64_t frame_step = 2;
constexpr size_t backlog = 6;

struct Frame {
    Image image{};
    Rectangle area{};
    int centiseconds = 0;
};

struct Encoder {
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<Frame> frames;
    bool closing = false;
    std::function<void(std::string)> told;

    void run() {
        MsfGifState gif{};
        int width = 0, height = 0;
        bool begun = false, failed = false;
        size_t written = 0;
        for (;;) {
            Frame next;
            {
                std::unique_lock lock(mutex);
                wake.wait(lock, [&] { return closing || !frames.empty(); });
                if (frames.empty())
                    break;
                next = frames.front();
                frames.pop_front();
            }
            if (next.area.width != float(next.image.width) || next.area.height != float(next.image.height))
                ImageCrop(&next.image, next.area);
            if (!begun && !failed) {
                height = std::min(height_limit, next.image.height) & ~1;
                width = std::max(2, int(double(next.image.width) * height / next.image.height + 0.5) & ~1);
                begun = msf_gif_begin(&gif, width, height) != 0;
                failed = !begun;
            }
            if (begun) {
                if (next.image.width != width || next.image.height != height)
                    ImageResize(&next.image, width, height);
                if (next.image.data && msf_gif_frame(&gif, static_cast<uint8_t *>(next.image.data), next.centiseconds, 15, width * 4))
                    ++written;
            }
            UnloadImage(next.image);
        }
        std::string message = "Could not save the clip";
        if (begun) {
            MsfGifResult result = msf_gif_end(&gif);
            if (result.data && written) {
                const auto folder = screenshot_folder();
                std::error_code error;
                std::filesystem::create_directories(folder, error);
                const auto path = next_capture_path(folder, std::time(nullptr), "clip", ".gif");
                if (FILE *file = std::fopen(path.string().c_str(), "wb")) {
                    bool saved = std::fwrite(result.data, 1, result.dataSize, file) == result.dataSize;
                    saved = std::fclose(file) == 0 && saved;
                    if (saved)
                        message = "Clip saved. Find it on the launcher's Screenshots page";
                }
            }
            msf_gif_free(result);
        }
        if (told)
            told(message);
    }
};

std::atomic<bool> wanted{false};
bool active = false, starting = false, fresh = false;
double startedAt = 0;
uint64_t lastTick = 0;
double owed = 0.0;
std::shared_ptr<Encoder> encoder;

void finish() {
    if (encoder) {
        {
            std::lock_guard lock(encoder->mutex);
            encoder->closing = true;
        }
        encoder->wake.notify_all();
        encoder.reset();
    }
    active = false;
}

void begin(const std::function<void(std::string)> &told, uint64_t tick) {
    encoder = std::make_shared<Encoder>();
    encoder->told = told;
    std::thread([held = encoder] { held->run(); }).detach();
    active = true;
    fresh = true;
    lastTick = tick;
    owed = 0.0;
}

void capture(uint64_t tick) {
    owed += double(tick - lastTick) * 100.0 / 60.0;
    lastTick = tick;
    {
        std::lock_guard lock(encoder->mutex);
        if (encoder->frames.size() >= backlog)
            return;
    }
    rlDrawRenderBatchActive();
    Image image = LoadImageFromScreen();
    if (!image.data)
        return;
    const int centiseconds = std::max(2, int(owed));
    owed = std::max(0.0, owed - centiseconds);
    {
        std::lock_guard lock(encoder->mutex);
        encoder->frames.push_back({image, game_capture_area(image.width, image.height), centiseconds});
    }
    encoder->wake.notify_one();
}
}

void request() { wanted = true; }

bool recording() { return active || starting; }

void frame(uint64_t tick, const std::function<void(std::string)> &told) {
    const bool playing = instant_replay_playing(), ready = playing && instant_replay_seconds_left() > 0.0;
    if (wanted.exchange(false)) {
        if (active)
            told("Already saving this replay as a clip");
        else if (ready)
            begin(told, tick);
        else {
            starting = true;
            startedAt = GetTime();
            request_instant_replay(told);
        }
    }
    if (starting) {
        if (ready) {
            starting = false;
            begin(told, tick);
        } else if (GetTime() - startedAt > 3.0) {
            starting = false;
        }
        return;
    }
    if (!active)
        return;
    if (!playing) {
        finish();
        return;
    }
    if (fresh || tick < lastTick) {
        fresh = false;
        lastTick = tick;
        owed = 0.0;
        capture(tick);
    } else if (tick >= lastTick + frame_step) {
        capture(tick);
    }
}
}
