// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "fight_link.h"
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace openkai2::fight_bridge {

inline constexpr uint32_t request_bytes = 0xa0u, request_header_bytes = 16u, request_side_bytes = 64u, current_stage = 0x373c60u;
inline constexpr uint32_t side_character = 16u, side_costume = 17u, side_port = 19u, side_skill_count = 30u, side_skills = 32u;
inline constexpr uint32_t battle_pointer = 0x3a4cb4u, battle_over = 0x3a4d60u;
inline constexpr uint32_t fighter_base = 0x210u, fighter_health = 0x9ea4u, fighter_stride = 0x9f50u, battle_state = 0x14304u;
inline constexpr uint8_t battle_fighting = 2u, battle_knockout = 4u;
inline constexpr int strike_damage = 100, strike_retry_frames = 30, release_frames = 1200;
inline constexpr unsigned start_retries = 2, lost_restarts = 2;
inline constexpr uint32_t task_first = 0x3b5358u, task_end = 0x3b53b0u, task_next = 40u;

struct Host {
    const char *name = "";
    uint32_t request_bytes = 0, request_header = 0, request_side = 0, side_character = 0, side_costume = 0, side_port = 0;
    uint32_t current_stage = 0, battle_pointer = 0, battle_over = 0;
    uint32_t fighter_base = 0, fighter_health = 0, fighter_stride = 0, battle_state = 0;
    uint8_t fighting = 0, knockout = 0;
    uint32_t task_first = 0, task_end = 0, task_next = 0;
    const char *battle_task = "";
    const int16_t *fighters = nullptr;
    size_t fighter_count = 0;
    const int16_t *stages = nullptr;
    size_t stage_count = 0;
};

extern const Host budokai2_host;
extern const Host budokai1_host;

struct Engine {
    std::filesystem::path program;
    std::filesystem::path disc;
    std::vector<std::string> arguments;
};

int16_t budokai3_fighter(uint8_t budokai2);
int16_t budokai3_stage(uint8_t budokai2);
int16_t budokai3_fighter(const Host &host, uint8_t id);
int16_t budokai3_stage(const Host &host, uint8_t id);
bool computer_only(const uint8_t *request);
bool computer_only(const Host &host, const uint8_t *request);
fight_link::Fight fight_from_request(const uint8_t *request, uint32_t stage, uint32_t id);
fight_link::Fight fight_from_request(const Host &host, const uint8_t *request, uint32_t stage, uint32_t id);

struct Health {
    float health = 0.0f, limit = 0.0f;
};
std::array<float, 2> settled_health(const fight_link::Outcome &outcome, const std::array<Health, 2> &budokai2);
std::array<bool, 2> losers(const fight_link::Outcome &outcome);

enum class Phase { idle, sent, frozen, settling, orphaned };

class Bridge {
  public:
    ~Bridge();
    void set_host(const Host &host) { host_ = &host; }
    const Host &host() const { return *host_; }
    std::function<std::vector<int16_t>(int16_t)> tray;
    std::function<bool()> covered, parked;
    void start(const Engine &engine);
    bool linked() const { return linked_; }
    void request(uint8_t *memory, size_t bytes, uint32_t request);
    bool frame(uint8_t *memory, size_t bytes);
    bool hidden() const { return hidden_.load(); }
    void present();
    void stop();
    Phase phase() const { return phase_; }
    std::vector<uint32_t> take_strikes();

  private:
    void link();
    bool adopt();
    bool engineRunning();
    void receive();
    bool send(uint8_t *memory, size_t bytes);
    void settle(uint8_t *memory, size_t bytes);
    void release();
    void restart();
    void reap(long long process);
    void fallBack(const char *reason);
    void lost();
    void watchRematch(uint8_t *memory, size_t bytes);
    const Host *host_ = &budokai2_host;
    fight_link::Channel channel_;
    std::thread linker_;
    std::mutex pendingMutex_;
    std::optional<net::Socket> pending_;
    net::Socket listener_;
    std::atomic<int> engine_{0};
    std::atomic<long long> exitCode_{-1};
    std::atomic<bool> stopping_{false};
    long long process_ = 0, retired_ = 0;
    Engine engine_config_;
    bool linked_ = false, started_ = false;
    unsigned retries_ = 0, losses_ = 0;
    Phase phase_ = Phase::idle;
    uint32_t next_ = 1;
    uint32_t waiting_ = 0;
    std::array<uint8_t, 0x100> request_{};
    std::optional<fight_link::Outcome> outcome_;
    std::atomic<bool> hidden_{false};
    bool shown_ = true;
    bool knocked_ = false, used_ = false;
    int strikeWait_ = 0, knockedFrames_ = 0;
    std::vector<uint32_t> strikes_;
};

Bridge &active();
void start_hidden();
std::string quote_argument(const std::string &argument);
long long launch_process(const std::filesystem::path &program, std::vector<std::string> arguments);
bool process_running(long long process, long long *exit_code = nullptr);

}
