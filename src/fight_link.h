// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "net_socket.h"
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace openkai2::fight_link {

inline constexpr unsigned max_skills = 7;

struct Side {
    int16_t character = 0;
    int16_t costume = 0;
    int16_t pad = -1;
    float health = 0.0f;
    std::vector<int16_t> skills;
};

struct Fight {
    uint32_t id = 0;
    int16_t stage = 0;
    std::array<Side, 2> sides;
};

struct Outcome {
    uint32_t id = 0;
    int winner = -1;
    std::array<float, 2> health{};
    std::array<float, 2> limit{};
};

std::string format(const Fight &fight);
std::string format(const Outcome &outcome);
std::optional<Fight> parse_fight(const std::string &line);
std::optional<Outcome> parse_outcome(const std::string &line);

class Channel {
  public:
    Channel() = default;
    ~Channel();
    Channel(const Channel &) = delete;
    Channel &operator=(const Channel &) = delete;
    void attach(net::Socket socket);
    bool connected() const { return open_.load(); }
    bool send(const std::string &line);
    std::optional<std::string> take();
    std::optional<std::string> wait(int timeout_ms);
    void close();

  private:
    void read();
    net::Socket socket_;
    std::thread reader_;
    std::mutex mutex_;
    std::condition_variable arrived_;
    std::deque<std::string> lines_;
    std::atomic<bool> open_{false};
};

bool connect_server(Channel &channel, uint16_t port, std::string &error);

}
