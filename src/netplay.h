// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>
#include "net_socket.h"

namespace openkai2::netplay {

inline constexpr uint32_t protocol_version = 7;
inline constexpr uint16_t default_port = 7350;
inline constexpr unsigned max_delay = 8;
inline constexpr uint64_t hash_interval = 120;
inline constexpr uint8_t probe_message = 12;
inline constexpr unsigned max_prediction = 10;
inline constexpr unsigned rollback_delay = 2;
inline constexpr unsigned sync_interval = 10;
inline constexpr unsigned max_sync_wait = 3;
inline constexpr unsigned rollback_display_frames = 120;
inline constexpr unsigned max_resyncs = 3;
inline constexpr unsigned default_spectators = 4;

using Input = std::array<uint8_t, 6>;
Input neutral_input();
unsigned auto_delay(double rtt_ms);
std::optional<unsigned> probe_room(const std::string &address, uint16_t port, int timeout_ms);

std::vector<uint8_t> compress(const std::vector<uint8_t> &data);
bool decompress(const std::vector<uint8_t> &data, std::vector<uint8_t> &out);

struct CardFile {
    std::string path;
    std::vector<uint8_t> data;
};
std::vector<CardFile> read_card_files(const std::filesystem::path &root);
void write_card_files(const std::filesystem::path &root, const std::vector<CardFile> &files);
std::vector<uint8_t> pack_snapshot(const std::vector<CardFile> &files, const std::vector<uint8_t> &state);
bool unpack_snapshot(const std::vector<uint8_t> &packed, std::vector<CardFile> &files, std::vector<uint8_t> &state);

struct Options {
    bool host = true;
    std::string address;
    uint16_t port = default_port;
    unsigned delay = 0;
    std::string name = "Player";
    uint32_t name_color = 0;
    unsigned name_effect = 0;
    std::string identity;
    std::string password;
    std::string lobby, room, room_id, version;
    bool listed = false, hidden = false, upnp = true;
    bool rollback = true;
    unsigned lag_ms = 0;
    std::string invite_token;
    bool spectate = false;
    unsigned spectators = default_spectators;
    std::optional<std::string> watch_password;
};

struct Machine {
    std::function<uint64_t()> tick;
    std::function<std::vector<uint8_t>()> save;
    std::function<void(const std::vector<uint8_t> &)> load;
    std::function<uint64_t()> hash;
    std::function<Input()> local_input;
    std::function<std::vector<CardFile>()> read_cards;
    std::function<void(const std::vector<CardFile> &)> write_cards;
    std::function<bool()> stopping;
    std::function<void(uint64_t)> capture;
    std::function<bool(uint64_t)> restore;
    std::function<void(bool)> replaying;
    std::function<void()> forget;
};

struct RollbackStats {
    uint64_t predicted = 0, mispredicted = 0, rollbacks = 0, replayed = 0, longest = 0, stalls = 0, waits = 0, waited = 0, resyncs = 0;
    uint64_t watched = 0, checks = 0;
};

enum class Phase { connecting, syncing, playing, ended };

struct Status {
    Phase phase = Phase::connecting;
    std::string opponent, message;
    uint32_t opponent_color = 0;
    unsigned opponent_effect = 0;
    unsigned delay = 0, ping_ms = 0;
    uint64_t rollback_frames = 0;
    bool waiting = false, desynced = false;
    uint64_t desync_tick = 0;
    bool watching = false;
    unsigned spectators = 0;
};

class Session {
  public:
    Session(Options options, Machine machine);
    ~Session();
    Session(const Session &) = delete;
    Session &operator=(const Session &) = delete;

    void start();
    void stop();
    bool inputs(Input &port0, Input &port1);
    void state_point();
    Status status() const;
    uint16_t listening_port() const { return listeningPort_.load(); }
    RollbackStats rollback_stats() const;
    bool rolling_back() const;

  private:
    void run();
    int handshake();
    void read_loop();
    void write_loop();
    void send(uint8_t type, std::vector<uint8_t> payload);
    void end(const std::string &message);
    bool wait_remote(uint64_t tick, Input &out);
    bool remote_or_predict(uint64_t tick, Input &out);
    void accept_remote(uint64_t tick, const Input &value);
    void deliver_delayed();
    void rollback_point();
    bool resync_point(uint64_t tick);
    void mark_desync(uint64_t tick, uint64_t start);
    std::chrono::microseconds time_sync(uint64_t tick, uint64_t start, unsigned delay);
    int64_t pacingDebt_ = 0;

    struct Watcher {
        net::Socket socket;
        std::deque<std::vector<uint8_t>> queue;
        size_t bytes = 0;
        bool wants_state = true, ready = false, gone = false, closing = false, finished = false;
        std::condition_variable wake;
        std::thread thread;
    };
    void watch_loop();
    void admit_watcher(net::Socket socket);
    void watcher_loop(Watcher &watcher);
    void serve_watchers();
    void forward_to_watchers(uint64_t start, unsigned delay);
    void to_watchers(uint8_t type, const std::vector<uint8_t> &payload);
    void close_watchers();
    void count_watchers();
    int spectate_handshake();
    bool spectate_inputs(Input &port0, Input &port1);
    void spectate_point();
    std::mutex watchMutex_;
    std::vector<std::unique_ptr<Watcher>> watchers_;
    std::thread watchAccept_;
    std::atomic<bool> watcherWantsState_{false};
    std::deque<std::pair<uint64_t, std::array<uint8_t, 12>>> watchInputs_;
    uint64_t watchForwarded_ = 0;
    std::map<uint64_t, std::pair<Input, Input>> watched_;
    uint64_t watchedNewest_ = 0, watchFrom_ = 0;
    bool watchTurbo_ = false, watchStateReady_ = false, watchResyncAsked_ = false;
    unsigned watchResyncs_ = 0;
    std::vector<uint8_t> watchState_;

    Options options_;
    Machine machine_;
    net::Socket listener_, socket_;
    std::thread worker_, writer_;
    std::atomic<bool> stopping_{false};
    std::atomic<uint16_t> listeningPort_{0};

    mutable std::mutex mutex_;
    std::mutex socketMutex_;
    std::condition_variable changed_;
    Status status_;
    std::deque<std::vector<uint8_t>> outgoing_;
    std::condition_variable outgoingReady_;
    std::map<uint64_t, Input> remote_, local_;
    std::map<uint64_t, uint64_t> remoteHashes_, localHashes_, provisionalHashes_;
    std::vector<uint8_t> snapshot_;
    bool snapshotReady_ = false, wantSnapshot_ = false, locked_ = false;
    uint64_t startTick_ = 0, lastSent_ = 0, cachedTick_ = ~0ull;
    Input cached0_{}, cached1_{};
    std::chrono::steady_clock::time_point pingSent_{};
    std::map<uint64_t, Input> predicted_;
    struct Delayed {
        std::chrono::steady_clock::time_point due;
        uint64_t tick;
        Input value;
    };
    std::deque<Delayed> delayed_;
    uint64_t confirmed_ = 0, rollbackTo_ = ~0ull, frontier_ = 0, captured_ = ~0ull, newestRemote_ = 0;
    bool heardRemote_ = false;
    int64_t remoteAdvantage_ = 0;
    uint64_t recentRollback_ = 0, recentRollbackAt_ = 0;
    bool resyncWanted_ = false, resyncReady_ = false;
    uint32_t generation_ = 0, resyncGeneration_ = 0;
    std::vector<uint8_t> resyncData_;
    bool remoteAdvantageFresh_ = false;
    bool replaying_ = false;
    RollbackStats rollbackStats_;
};

Session *active();
void set_active(Session *session);

}
