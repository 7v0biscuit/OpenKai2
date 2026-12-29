// SPDX-License-Identifier: GPL-3.0-only
#include "story_host.h"
#include "fight_screen.h"
#include "input_bindings.h"
#include "speedrun.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace openkai2::story_host {
namespace {
constexpr int parked_frame_ms = 30;
}
void Host::start(const fight_bridge::Engine &engine, std::function<void()> ready) {
    ready_ = std::move(ready);
    stopping_ = false;
    state_ = 0;
    listener_ = net::Socket::listen(0, true);
    std::vector<std::string> arguments{engine.program.string(), "--story-host=" + std::to_string(listener_.local_port())};
    arguments.insert(arguments.end(), engine.arguments.begin(), engine.arguments.end());
    if (const auto screen = fight_screen::host_argument(fight_screen::Role::story); !screen.empty()) arguments.push_back(screen);
    arguments.push_back(engine.disc.string());
    process_ = fight_bridge::launch_process(engine.program, std::move(arguments));
    if (!process_) {
        listener_.close();
        throw std::runtime_error("Cannot start the Budokai 3 main game");
    }
    stage_ = Stage::booting;
    frames_ = 0;
    hidden_ = true;
    linker_ = std::thread([this] { link(); });
    std::cout << "[story-host] starting Budokai 3 as the main game" << std::endl;
}

void Host::link() {
    while (!stopping_.load()) {
        auto socket = listener_.accept(500);
        if (socket.valid()) {
            std::lock_guard lock(pendingMutex_);
            pending_.emplace(std::move(socket));
            state_ = 1;
            break;
        }
        if (!fight_bridge::process_running(process_)) {
            state_ = -1;
            break;
        }
    }
    listener_.close();
}

void Host::fallBack(const char *reason) {
    std::cout << "[story-host] " << reason << "; Budokai 2 shows its own menus" << std::endl;
    stage_ = Stage::off;
    hidden_ = false;
    parked_ = false;
    input::inject(0);
    if (auto ready = std::exchange(ready_, nullptr)) ready();
}

bool Host::frame(const uint8_t *memory, size_t bytes) {
    if (stage_ == Stage::off) return true;
    if (!linked_) {
        const int state = state_.load();
        if (state == 1) {
            std::lock_guard lock(pendingMutex_);
            if (pending_) {
                channel_.attach(std::move(*pending_));
                pending_.reset();
                linked_ = true;
                std::cout << "[story-host] Budokai 3 main game linked" << std::endl;
                if (auto ready = std::exchange(ready_, nullptr)) ready();
            }
        } else if (state == -1) {
            if (linker_.joinable()) linker_.join();
            fallBack("the Budokai 3 main game stopped while starting");
            return true;
        }
    }
    if (closed_) return false;
    if (linked_ && !channel_.connected()) {
        std::cout << "[story-host] the Budokai 3 main game closed; closing Budokai 2" << std::endl;
        closed_ = true;
        input::inject(0);
        return false;
    }
    while (linked_) {
        auto line = channel_.take();
        if (!line) break;
        if (auto trays = parse_trays(*line)) {
            std::lock_guard lock(traysMutex_);
            trays_ = std::move(*trays);
            std::cout << "[story-host] " << trays_.size() << " Budokai 3 custom skill trays" << std::endl;
        } else if (*line == "story") {
            wanted_ = true;
            std::cout << "[story-host] opening Dragon World" << std::endl;
        } else {
            std::cerr << "[story-host] ignored: " << *line << std::endl;
        }
    }
    const auto guest = speedrun::read_guest(memory, bytes);
    const View view{guest.title_menu, guest.main_menu, guest.dragon_world, guest.press_start};
    const auto step = advance(stage_, view, frames_, wanted_);
    ++frames_;
    if (step.stage != stage_) {
        if (step.stage == Stage::opening) wanted_ = false;
        stage_ = step.stage;
        frames_ = 0;
        hidden_ = stage_ == Stage::booting || stage_ == Stage::parked;
        if (step.stage == Stage::story) std::cout << "[story-host] Dragon World is open" << std::endl;
    }
    if (step.announce) {
        channel_.send("menu\n");
        std::cout << "[story-host] back to the Budokai 3 menu" << std::endl;
    }
    input::inject(step.press);
    parked_ = stage_ == Stage::parked;
    if (parked_) std::this_thread::sleep_for(std::chrono::milliseconds(parked_frame_ms));
    return !parked_;
}

std::vector<int16_t> Host::tray(int16_t character) const {
    std::lock_guard lock(traysMutex_);
    const auto found = trays_.find(character);
    return found == trays_.end() ? std::vector<int16_t>{} : found->second;
}

void Host::stop() {
    stopping_ = true;
    if (linker_.joinable()) linker_.join();
    channel_.close();
    linked_ = false;
    stage_ = Stage::off;
#ifdef _WIN32
    if (process_) CloseHandle(reinterpret_cast<HANDLE>(process_));
#endif
    process_ = 0;
}

Host::~Host() {
    stop();
}

Host &active() {
    static Host host;
    return host;
}

}
