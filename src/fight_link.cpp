// SPDX-License-Identifier: GPL-3.0-only
#include "fight_link.h"
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace openkai2::fight_link {
namespace {

bool number(const std::string &text, long &value) {
    if (text.empty()) return false;
    char *end = nullptr;
    value = std::strtol(text.c_str(), &end, 10);
    return end && *end == '\0';
}

std::vector<std::string> split(const std::string &text, char separator) {
    std::vector<std::string> parts;
    std::string part;
    std::istringstream stream(text);
    while (std::getline(stream, part, separator)) parts.push_back(part);
    if (!text.empty() && text.back() == separator) parts.emplace_back();
    return parts;
}

long whole(float value) {
    return std::isfinite(value) ? std::lround(value) : 0;
}

std::string side(const Side &fighter) {
    std::string text = std::to_string(fighter.character) + "/" + std::to_string(fighter.costume) + "/" + std::to_string(fighter.pad) + "/" +
                       std::to_string(whole(fighter.health)) + "/";
    if (fighter.skills.empty()) return text + "-";
    for (size_t i = 0; i < fighter.skills.size(); ++i) text += (i ? "." : "") + std::to_string(fighter.skills[i]);
    return text;
}

std::optional<Side> side(const std::string &text) {
    const auto parts = split(text, '/');
    if (parts.size() != 5u) return std::nullopt;
    long values[4]{};
    for (unsigned i = 0; i < 4u; ++i)
        if (!number(parts[i], values[i])) return std::nullopt;
    if (values[0] < 0 || values[0] > 255 || values[1] < 0 || values[1] > 15 || values[2] < -1 || values[2] > 1 || values[3] < 0 || values[3] > 100000)
        return std::nullopt;
    Side fighter;
    fighter.character = int16_t(values[0]);
    fighter.costume = int16_t(values[1]);
    fighter.pad = int16_t(values[2]);
    fighter.health = float(values[3]);
    if (parts[4] != "-") {
        for (const auto &skill : split(parts[4], '.')) {
            long id = 0;
            if (!number(skill, id) || id < 0 || id > 0x7fff || fighter.skills.size() >= max_skills) return std::nullopt;
            fighter.skills.push_back(int16_t(id));
        }
    }
    return fighter;
}

template <typename Apply> bool fields(const std::string &line, const char *kind, Apply apply) {
    std::istringstream stream(line);
    std::string word;
    if (!(stream >> word) || word != kind) return false;
    while (stream >> word) {
        const auto equals = word.find('=');
        if (equals == std::string::npos || !apply(word.substr(0, equals), word.substr(equals + 1u))) return false;
    }
    return true;
}

}

std::string format(const Fight &fight) {
    return "fight id=" + std::to_string(fight.id) + " stage=" + std::to_string(fight.stage) +
           " a=" + side(fight.sides[0]) + " b=" + side(fight.sides[1]) + "\n";
}

std::string format(const Outcome &outcome) {
    return "outcome id=" + std::to_string(outcome.id) + " winner=" + std::to_string(outcome.winner) + " health=" +
           std::to_string(whole(outcome.health[0])) + "/" + std::to_string(whole(outcome.health[1])) + " limit=" +
           std::to_string(whole(outcome.limit[0])) + "/" + std::to_string(whole(outcome.limit[1])) + "\n";
}

std::optional<Fight> parse_fight(const std::string &line) {
    Fight fight;
    unsigned seen = 0;
    const bool ok = fields(line, "fight", [&](const std::string &key, const std::string &value) {
        long n = 0;
        if (key == "id" && number(value, n) && n >= 0) { fight.id = uint32_t(n); seen |= 1u; return true; }
        if (key == "stage" && number(value, n) && n >= 0 && n < 64) { fight.stage = int16_t(n); seen |= 2u; return true; }
        if (key == "a" || key == "b") {
            const auto parsed = side(value);
            if (!parsed) return false;
            fight.sides[key == "b"] = *parsed;
            seen |= key == "a" ? 4u : 8u;
            return true;
        }
        return false;
    });
    if (!ok || seen != 15u) return std::nullopt;
    return fight;
}

std::optional<Outcome> parse_outcome(const std::string &line) {
    Outcome outcome;
    unsigned seen = 0;
    const bool ok = fields(line, "outcome", [&](const std::string &key, const std::string &value) {
        long n = 0;
        if (key == "id" && number(value, n) && n >= 0) { outcome.id = uint32_t(n); seen |= 1u; return true; }
        if (key == "winner" && number(value, n) && n >= -1 && n <= 1) { outcome.winner = int(n); seen |= 2u; return true; }
        if (key == "health" || key == "limit") {
            const auto parts = split(value, '/');
            long a = 0, b = 0;
            if (parts.size() != 2u || !number(parts[0], a) || !number(parts[1], b) || a < 0 || b < 0) return false;
            (key == "health" ? outcome.health : outcome.limit) = {float(a), float(b)};
            return true;
        }
        return false;
    });
    if (!ok || seen != 3u) return std::nullopt;
    return outcome;
}

Channel::~Channel() {
    close();
}

void Channel::attach(net::Socket socket) {
    close();
    socket_ = std::move(socket);
    open_ = socket_.valid();
    if (open_) reader_ = std::thread([this] { read(); });
}

void Channel::read() {
    std::string line;
    while (open_.load()) {
        if (!socket_.readable(200)) continue;
        if (!socket_.receive_line(line, 4096u, 1000)) break;
        std::lock_guard lock(mutex_);
        lines_.push_back(line);
        arrived_.notify_all();
    }
    open_ = false;
    arrived_.notify_all();
}

bool Channel::send(const std::string &line) {
    if (!open_.load()) return false;
    std::lock_guard lock(mutex_);
    return socket_.send_text(line);
}

std::optional<std::string> Channel::take() {
    std::lock_guard lock(mutex_);
    if (lines_.empty()) return std::nullopt;
    auto line = std::move(lines_.front());
    lines_.pop_front();
    return line;
}

std::optional<std::string> Channel::wait(int timeout_ms) {
    std::unique_lock lock(mutex_);
    arrived_.wait_for(lock, std::chrono::milliseconds(timeout_ms), [this] { return !lines_.empty() || !open_.load(); });
    if (lines_.empty()) return std::nullopt;
    auto line = std::move(lines_.front());
    lines_.pop_front();
    return line;
}

void Channel::close() {
    const bool wasOpen = open_.exchange(false);
    if (wasOpen) socket_.shutdown();
    if (reader_.joinable()) reader_.join();
    socket_.close();
}

bool connect_server(Channel &channel, uint16_t port, std::string &error) {
    auto socket = net::Socket::connect("127.0.0.1", port, error, 5000);
    if (!socket.valid()) return false;
    if (socket.local_port() == port) {
        error = "nothing is listening on that port";
        return false;
    }
    channel.attach(std::move(socket));
    return true;
}

}
