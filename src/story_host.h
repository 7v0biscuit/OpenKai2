// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "fight_bridge.h"
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace openkai2::story_host {

enum class Stage { off, booting, parked, opening, story };

struct View {
    bool title = false, menu = false, dragon_world = false, press_start = false;
};

struct Step {
    Stage stage = Stage::off;
    uint16_t press = 0;
    bool announce = false;
};

Step advance(Stage stage, const View &view, unsigned frames, bool wanted);

using Trays = std::map<int16_t, std::vector<int16_t>>;
inline constexpr uint32_t tray_cells = 0x46b560u, tray_cell_count = 38u, tray_skills = 0x4dfd82u, tray_skill_slots = 7u;
Trays read_trays(const uint8_t *memory, size_t bytes);
std::string format_trays(const Trays &trays);
std::optional<Trays> parse_trays(const std::string &line);

class Host {
  public:
    ~Host();
    void start(const fight_bridge::Engine &engine, std::function<void()> ready);
    bool running() const { return stage_ != Stage::off; }
    bool frame(const uint8_t *memory, size_t bytes);
    bool hidden() const { return hidden_.load(); }
    bool parked() const { return parked_.load(); }
    bool closed() const { return closed_; }
    std::vector<int16_t> tray(int16_t character) const;
    void stop();

  private:
    void link();
    void fallBack(const char *reason);
    fight_link::Channel channel_;
    std::thread linker_;
    std::mutex pendingMutex_;
    std::optional<net::Socket> pending_;
    net::Socket listener_;
    std::atomic<int> state_{0};
    std::atomic<bool> stopping_{false};
    std::atomic<bool> hidden_{false};
    std::atomic<bool> parked_{false};
    long long process_ = 0;
    bool linked_ = false, wanted_ = false, closed_ = false;
    std::function<void()> ready_;
    mutable std::mutex traysMutex_;
    Trays trays_;
    unsigned frames_ = 0;
    Stage stage_ = Stage::off;
};

Host &active();

}
