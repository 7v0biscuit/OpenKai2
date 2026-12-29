// SPDX-License-Identifier: GPL-3.0-only
#include "fight_bridge.h"
#include "fight_screen.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <utility>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <spawn.h>
#include <sys/types.h>
#include <sys/wait.h>
extern char **environ;
#endif

namespace openkai2::fight_bridge {
namespace {

uint32_t read32(const uint8_t *memory, size_t bytes, uint32_t address) {
    address &= 0x1ffffffu;
    if (size_t(address) + 4u > bytes) return 0;
    uint32_t value = 0;
    std::memcpy(&value, memory + address, 4);
    return value;
}

bool battleRunning(const Host &host, const uint8_t *memory, size_t bytes) {
    uint32_t task = read32(memory, bytes, host.task_first);
    bool found = false;
    for (unsigned count = 0; task && (task & 0x1ffffffu) != host.task_end && count < 1024u; ++count) {
        const uint32_t at = task & 0x1ffffffu;
        if (size_t(at) + 48u > bytes) return false;
        if (std::strncmp(reinterpret_cast<const char *>(memory + at), host.battle_task, 16) == 0) found = true;
        task = read32(memory, bytes, at + host.task_next);
    }
    return found;
}

uint32_t battleWork(const Host &host, const uint8_t *memory, size_t bytes) {
    const uint32_t work = read32(memory, bytes, host.battle_pointer) & 0x1ffffffu;
    if (work < 0x100000u || size_t(work) + std::max(host.fighter_health + 2u * host.fighter_stride, host.battle_state + 1u) > bytes) return 0;
    return work;
}

bool fighting(const Host &host, const uint8_t *memory, size_t bytes) {
    const uint32_t work = battleWork(host, memory, bytes);
    return work && memory[work + host.battle_state] == host.fighting;
}

bool over(const Host &host, const uint8_t *memory, size_t bytes) {
    return host.battle_over && read32(memory, bytes, host.battle_over) == 1u;
}

std::optional<std::array<Health, 2>> fighterHealth(const Host &host, const uint8_t *memory, size_t bytes) {
    const uint32_t work = battleWork(host, memory, bytes);
    if (!work) return std::nullopt;
    std::array<Health, 2> sides{};
    for (unsigned side = 0; side < 2u; ++side) {
        std::memcpy(&sides[side], memory + work + host.fighter_health + side * host.fighter_stride, sizeof(Health));
        if (!std::isfinite(sides[side].health) || !std::isfinite(sides[side].limit) || sides[side].limit <= 0.0f || sides[side].limit > 100000.0f)
            return std::nullopt;
    }
    return sides;
}

}

long long launch_process(const std::filesystem::path &program, std::vector<std::string> arguments) {
#ifdef _WIN32
    std::string command;
    for (const auto &argument : arguments) command += (command.empty() ? "" : " ") + quote_argument(argument);
    std::wstring wide(size_t(MultiByteToWideChar(CP_UTF8, 0, command.c_str(), -1, nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, command.c_str(), -1, wide.data(), int(wide.size()));
    STARTUPINFOW startup{};
    startup.cb = sizeof startup;
    PROCESS_INFORMATION process{};
    const auto directory = program.parent_path();
    if (!CreateProcessW(program.wstring().c_str(), wide.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                        directory.empty() ? nullptr : directory.wstring().c_str(), &startup, &process))
        return 0;
    CloseHandle(process.hThread);
    return reinterpret_cast<long long>(process.hProcess);
#else
    std::vector<char *> argv;
    for (auto &argument : arguments) argv.push_back(argument.data());
    argv.push_back(nullptr);
    pid_t child = 0;
    if (posix_spawn(&child, program.c_str(), nullptr, nullptr, argv.data(), environ) != 0) return 0;
    return child;
#endif
}

bool process_running(long long process, long long *exit_code) {
    if (!process) return false;
#ifdef _WIN32
    const auto handle = reinterpret_cast<HANDLE>(process);
    if (WaitForSingleObject(handle, 0) == WAIT_TIMEOUT) return true;
    DWORD code = 0;
    if (exit_code && GetExitCodeProcess(handle, &code)) *exit_code = static_cast<long long>(code);
    return false;
#else
    int status = 0;
    const pid_t result = waitpid(pid_t(process), &status, WNOHANG);
    if (result == 0) return true;
    if (exit_code && result == pid_t(process)) *exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    return false;
#endif
}

void Bridge::start(const Engine &engine) {
    engine_config_ = engine;
    stopping_ = false;
    engine_ = 0;
    listener_ = net::Socket::listen(0, true);
    const uint16_t port = listener_.local_port();
    std::vector<std::string> arguments{engine.program.string(), "--fight-server=" + std::to_string(port)};
    arguments.insert(arguments.end(), engine.arguments.begin(), engine.arguments.end());
    if (const auto screen = fight_screen::host_argument(fight_screen::Role::fights); !screen.empty()) arguments.push_back(screen);
    arguments.push_back(engine.disc.string());
    process_ = launch_process(engine.program, std::move(arguments));
    if (!process_) throw std::runtime_error("Cannot start the Budokai 3 fight engine");
    started_ = true;
    linker_ = std::thread([this] { link(); });
    std::cout << "[fight-bridge] starting the Budokai 3 fight engine" << std::endl;
}

bool Bridge::engineRunning() {
    long long code = -1;
    if (process_running(process_, &code)) return true;
    if (code >= 0) exitCode_ = code;
    return false;
}

void Bridge::reap(long long process) {
    if (!process) return;
#ifdef _WIN32
    WaitForSingleObject(reinterpret_cast<HANDLE>(process), 10000);
    CloseHandle(reinterpret_cast<HANDLE>(process));
#else
    int status = 0;
    for (unsigned tries = 0; tries < 200u && waitpid(pid_t(process), &status, WNOHANG) == 0; ++tries)
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
#endif
}

void Bridge::link() {
    reap(std::exchange(retired_, 0));
    while (!stopping_.load()) {
        auto socket = listener_.accept(500);
        if (socket.valid()) {
            std::lock_guard lock(pendingMutex_);
            pending_.emplace(std::move(socket));
            engine_ = 1;
            break;
        }
        if (!engineRunning()) {
            engine_ = -1;
            break;
        }
    }
    listener_.close();
}

bool Bridge::adopt() {
    if (linked_) return true;
    const int state = engine_.load();
    if (state == 1) {
        std::lock_guard lock(pendingMutex_);
        if (pending_) {
            channel_.attach(std::move(*pending_));
            pending_.reset();
            linked_ = true;
            retries_ = 0;
            std::cout << "[fight-bridge] Budokai 3 fight engine linked" << std::endl;
        }
    } else if (state == -1 && started_) {
        started_ = false;
        if (linker_.joinable()) linker_.join();
        reap(std::exchange(process_, 0));
        if (const long long code = exitCode_.exchange(-1); code >= 0) {
            char text[32];
            std::snprintf(text, sizeof text, "0x%llx", static_cast<unsigned long long>(code));
            std::cout << "[fight-bridge] the Budokai 3 fight engine exited with code " << text << std::endl;
        }
        if (retries_++ < start_retries) {
            std::cout << "[fight-bridge] the Budokai 3 fight engine stopped while starting; starting it again" << std::endl;
            try {
                start(engine_config_);
            } catch (const std::exception &error) {
                fallBack(error.what());
            }
        } else {
            fallBack("the Budokai 3 fight engine stopped; see logs/budokai3-fights.log");
        }
    }
    return linked_;
}

void Bridge::fallBack(const char *reason) {
    std::cout << "[fight-bridge] " << reason << "; " << host_->name << " plays its own fights" << std::endl;
    linked_ = false;
    started_ = false;
    phase_ = Phase::idle;
    outcome_.reset();
    hidden_ = false;
}

void Bridge::lost() {
    phase_ = Phase::orphaned;
    outcome_.reset();
    waiting_ = 0;
    knocked_ = false;
    hidden_ = false;
    if (losses_++ >= lost_restarts) {
        fallBack("the fight engine closed");
        return;
    }
    std::cout << "[fight-bridge] the fight engine closed; " << host_->name << " plays this fight and a new engine starts for the next one" << std::endl;
    used_ = true;
    restart();
}

void Bridge::receive() {
    while (auto line = channel_.take()) {
        if (*line == "ready") {
            std::cout << "[fight-bridge] fight engine ready" << std::endl;
            continue;
        }
        if (auto outcome = fight_link::parse_outcome(*line); outcome && outcome->id == waiting_) {
            outcome_ = *outcome;
            std::cout << "[fight-bridge] fight " << outcome->id << " winner=" << outcome->winner << std::endl;
        }
    }
}

void Bridge::request(uint8_t *memory, size_t bytes, uint32_t request) {
    if (!started_ && !linked_) return;
    if (adopt() && !channel_.connected()) {
        lost();
        if (!started_) return;
    }
    request &= 0x1ffffffu;
    if (size_t(request) + host_->request_bytes > bytes || computer_only(*host_, memory + request)) return;
    std::memcpy(request_.data(), memory + request, host_->request_bytes);
    waiting_ = 0;
    outcome_.reset();
    knocked_ = false;
    phase_ = Phase::sent;
    hidden_ = linked_;
}

bool Bridge::send(uint8_t *memory, size_t bytes) {
    auto fight = fight_from_request(*host_, request_.data(), read32(memory, bytes, host_->current_stage), next_++);
    if (tray)
        for (auto &side : fight.sides)
            if (side.pad >= 0 && side.skills.empty()) side.skills = tray(side.character);
    if (!channel_.send(fight_link::format(fight))) {
        fallBack("the fight engine stopped answering");
        return false;
    }
    waiting_ = fight.id;
    used_ = true;
    hidden_ = true;
    std::cout << "[fight-bridge] fight " << fight.id << " sent to Budokai 3" << std::endl;
    return true;
}

bool Bridge::frame(uint8_t *memory, size_t bytes) {
    if (!adopt()) {
        if (phase_ == Phase::orphaned) watchRematch(memory, bytes);
        return !(started_ && phase_ == Phase::sent && battleRunning(*host_, memory, bytes) && fighterHealth(*host_, memory, bytes));
    }
    receive();
    if (phase_ != Phase::idle && phase_ != Phase::settling && phase_ != Phase::orphaned && !channel_.connected()) {
        lost();
        return true;
    }
    switch (phase_) {
    case Phase::idle:
        return true;
    case Phase::sent:
        if (!battleRunning(*host_, memory, bytes) || !fighterHealth(*host_, memory, bytes)) return true;
        if (!send(memory, bytes)) return true;
        phase_ = Phase::frozen;
        return false;
    case Phase::frozen:
        if (!outcome_) return !fighting(*host_, memory, bytes);
        phase_ = Phase::settling;
        knocked_ = false;
        strikeWait_ = 0;
        [[fallthrough]];
    case Phase::settling:
        settle(memory, bytes);
        return true;
    case Phase::orphaned:
        watchRematch(memory, bytes);
        return true;
    }
    return true;
}

void Bridge::release() {
    hidden_ = false;
    if (used_) restart();
}

void Bridge::restart() {
    if (!linked_) return;
    used_ = false;
    stopping_ = true;
    if (linker_.joinable()) linker_.join();
    if (channel_.connected()) channel_.send("quit\n");
    channel_.close();
    linked_ = false;
    retired_ = std::exchange(process_, 0);
    try {
        start(engine_config_);
    } catch (const std::exception &error) {
        fallBack(error.what());
    }
}

void Bridge::settle(uint8_t *memory, size_t bytes) {
    if (!battleRunning(*host_, memory, bytes)) {
        if (hidden_) release();
        phase_ = Phase::idle;
        outcome_.reset();
        return;
    }
    const uint32_t work = battleWork(*host_, memory, bytes);
    const auto health = fighterHealth(*host_, memory, bytes);
    if (!work || !health) return;
    const bool down = (*health)[0].health <= 0.0f || (*health)[1].health <= 0.0f;
    const uint8_t state = memory[work + host_->battle_state];
    if (knocked_) {
        if (!down && !over(*host_, memory, bytes) && state == host_->fighting) {
            release();
            outcome_.reset();
            waiting_ = 0;
            knocked_ = false;
            phase_ = Phase::sent;
            hidden_ = linked_;
            return;
        }
        if (hidden_ && ((state != host_->fighting && state != host_->knockout) || ++knockedFrames_ >= release_frames)) release();
        return;
    }
    if (down || over(*host_, memory, bytes)) {
        knocked_ = true;
        knockedFrames_ = 0;
        return;
    }
    const auto settled = settled_health(*outcome_, *health);
    const auto beaten = losers(*outcome_);
    for (unsigned side = 0; side < 2u; ++side) {
        const float value = beaten[side] ? 1.0f : settled[side];
        std::memcpy(memory + work + host_->fighter_health + side * host_->fighter_stride, &value, 4);
    }
    if (!fighting(*host_, memory, bytes) || strikeWait_-- > 0) return;
    strikeWait_ = strike_retry_frames;
    for (unsigned side = 0; side < 2u; ++side)
        if (beaten[side]) strikes_.push_back(work + host_->fighter_base + side * host_->fighter_stride);
}

void Bridge::watchRematch(uint8_t *memory, size_t bytes) {
    if (!battleRunning(*host_, memory, bytes)) {
        phase_ = Phase::idle;
        knocked_ = false;
        return;
    }
    const uint32_t work = battleWork(*host_, memory, bytes);
    const auto health = fighterHealth(*host_, memory, bytes);
    if (!work || !health) return;
    const bool down = (*health)[0].health <= 0.0f || (*health)[1].health <= 0.0f;
    if (!knocked_) {
        knocked_ = down || over(*host_, memory, bytes);
        return;
    }
    if (!down && !over(*host_, memory, bytes) && memory[work + host_->battle_state] == host_->fighting) {
        knocked_ = false;
        waiting_ = 0;
        phase_ = Phase::sent;
        hidden_ = linked_;
    }
}

std::vector<uint32_t> Bridge::take_strikes() {
    return std::exchange(strikes_, {});
}

void Bridge::stop() {
    stopping_ = true;
    if (linker_.joinable()) linker_.join();
    if (channel_.connected()) channel_.send("quit\n");
    channel_.close();
    linked_ = false;
    started_ = false;
    reap(std::exchange(retired_, 0));
#ifdef _WIN32
    if (process_) CloseHandle(reinterpret_cast<HANDLE>(process_));
#endif
    process_ = 0;
}

Bridge::~Bridge() {
    stop();
}

Bridge &active() {
    static Bridge bridge;
    return bridge;
}

}
