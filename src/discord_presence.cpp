// SPDX-License-Identifier: GPL-3.0-only
#include "discord_presence.h"
#include "speedrun.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <iostream>
#include <thread>
#include <utility>
#include <vector>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace openkai2 {
namespace {
std::string quoted(const std::string &text) {
    std::string result = "\"";
    constexpr char hex[] = "0123456789abcdef";
    for (unsigned char c : text) {
        if (c == '"' || c == '\\') {
            result += '\\';
            result += char(c);
        } else if (c < 32u) {
            result += "\\u00";
            result += hex[c >> 4u];
            result += hex[c & 15u];
        } else
            result += char(c);
    }
    return result + '"';
}

struct ActivityText {
    const char *title;
    std::string state;
    const char *guide;
};

ActivityText describe(const discord::Activity &activity) {
    constexpr auto quick_start = "#quick-start";
    constexpr auto online = "/blob/main/docs/online.md";
    constexpr auto speedrun = "/blob/main/docs/speedrun.md";
    constexpr auto mods = "/blob/main/docs/modding.md";
    constexpr auto windows = "/blob/main/docs/windows.md";
    constexpr auto budokai3_guide = "/blob/main/docs/budokai-3.md";
    constexpr auto budokai25_guide = "/blob/main/docs/budokai-2.5.md";
    constexpr auto budokai1_guide = "/blob/main/docs/budokai-1.md";
    constexpr auto budokai15_guide = "/blob/main/docs/budokai-1.5.md";
    using discord::Game;
    using discord::Scene;
    Game game=activity.game;
    if (game==Game::unspecified) {
        if (activity.scene==Scene::budokai1_start || activity.scene==Scene::budokai1) game=Game::budokai1;
        else if (activity.scene==Scene::budokai3_start || activity.scene==Scene::budokai3) game=Game::budokai3;
        else game=Game::budokai2;
    }
    const char *title="Dragon Ball Z: Budokai 2";
    const char *guide=quick_start;
    switch (game) {
    case Game::budokai1: title="Dragon Ball Z: Budokai"; guide=budokai1_guide; break;
    case Game::budokai15: title="Dragon Ball Z: Budokai 1.5"; guide=budokai15_guide; break;
    case Game::budokai25: title="Dragon Ball Z: Budokai 2.5"; guide=budokai25_guide; break;
    case Game::budokai3: title="Dragon Ball Z: Budokai 3"; guide=budokai3_guide; break;
    default: break;
    }
    constexpr auto launcher="OpenKai2 Launcher";
    switch (activity.scene) {
    case Scene::rooms: return {launcher, "Browsing online play", online};
    case Scene::hosting_room: return {launcher, "Hosting an online lobby", online};
    case Scene::joining_room: return {launcher, "Joining an online lobby", online};
    case Scene::speedrun_setup: return {launcher, "Setting up a speedrun", speedrun};
    case Scene::mods: return {launcher, "Managing mods", mods};
    case Scene::profile: return {launcher, "Customizing a player card", windows};
    case Scene::achievements: return {launcher, "Browsing achievements", windows};
    case Scene::screenshots: return {launcher, "Browsing screenshots", windows};
    case Scene::settings: return {launcher, "Adjusting settings", windows};
    case Scene::local_tournament: return {launcher, "Running a local tournament", windows};
    case Scene::budokai2_start:
    case Scene::budokai3_start:
    case Scene::budokai1_start: return {title, "Verifying and starting the game", guide};
    case Scene::budokai2:
    case Scene::budokai3:
    case Scene::budokai1: return {title, "Playing offline", guide};
    case Scene::menus: return {title, "In the game menus", guide};
    case Scene::dragon_world: return {title, "Exploring Dragon World", guide};
    case Scene::tournament: return {title, "World Tournament", guide};
    case Scene::battle: return {title, "In an offline battle", guide};
    case Scene::results: return {title, "Viewing battle results", guide};
    case Scene::speedrun: return {title, activity.category.empty() ? "Speedrun" : "Speedrun | " + activity.category, speedrun};
    case Scene::online_connecting: return {title, "Connecting to online versus", online};
    case Scene::online_match: return {title, "Playing online versus", online};
    case Scene::online_finished: return {title, "Online match ended", online};
    case Scene::launcher: return {launcher, "At the launcher", quick_start};
    }
    return {"OpenKai2", "Playing", quick_start};
}
}
discord::Scene discord::offline_scene(const speedrun::GuestState &state) {
    if (state.dragon_world)
        return Scene::dragon_world;
    if (state.tournament || state.tiers || state.entrants || state.bracket || state.champion)
        return Scene::tournament;
    if (state.battle)
        return state.battle_over ? Scene::results : Scene::battle;
    if (state.main_menu || state.title_menu || state.press_start)
        return Scene::menus;
    return Scene::budokai2;
}

std::string discord::activity_payload(unsigned pid, const Activity *current, long long started,
                                      unsigned long long nonce) {
    constexpr auto repository = "https://github.com/7v0biscuit/OpenKai2";
    std::string activity = "null";
    if (current) {
        const auto text = describe(*current);
        activity = "{\"details\":" + quoted(text.title) + ",\"state\":" + quoted(text.state) +
                   ",\"timestamps\":{\"start\":" + std::to_string(started) +
                   "},\"assets\":{\"large_image\":" + quoted(image_asset) +
                   ",\"large_text\":\"OpenKai2\"},\"buttons\":[{\"label\":\"Windows download\",\"url\":" +
                   quoted(std::string(repository) + "/releases") +
                   "},{\"label\":\"Player guide\",\"url\":" + quoted(std::string(repository) + text.guide) +
                   "}],\"instance\":false}";
    }
    return "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":" + std::to_string(pid) +
           ",\"activity\":" + activity + "},\"nonce\":" + quoted(std::to_string(nonce)) + "}";
}
struct DiscordPresence::Impl {
    mutable std::mutex mutex;
    std::condition_variable changed;
    std::thread worker;
    std::atomic<PresenceStatus> connection{PresenceStatus::off};
    bool enabled = false, stopping = false;
    uint64_t revision = 0;
    discord::Activity activity;
    std::wstring testPipe;
    std::function<bool()> enabledReader;
    const long long started =
        std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
            .count();
    explicit Impl(std::wstring pipe) : testPipe(std::move(pipe)) {
#ifdef _WIN32
        worker = std::thread([this] { run(); });
#endif
    }
    ~Impl() {
        {
            std::lock_guard lock(mutex);
            stopping = true;
            changed.notify_all();
        }
        if (worker.joinable())
            worker.join();
    }
#ifdef _WIN32
    HANDLE pipe = INVALID_HANDLE_VALUE;
    std::vector<uint8_t> incoming;
    bool ready = false;
    uint64_t sentRevision = ~uint64_t(0), nonce = 0;
    std::chrono::steady_clock::time_point nextActivity{};
    bool write_bytes(const std::vector<uint8_t> &bytes) {
        OVERLAPPED operation{};
        operation.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!operation.hEvent)
            return false;
        DWORD written = 0;
        bool good = WriteFile(pipe, bytes.data(), DWORD(bytes.size()), &written, &operation) != FALSE;
        if (!good && GetLastError() == ERROR_IO_PENDING) {
            if (WaitForSingleObject(operation.hEvent, 150u) == WAIT_OBJECT_0)
                good = GetOverlappedResult(pipe, &operation, &written, FALSE) != FALSE;
            else {
                CancelIoEx(pipe, &operation);
                GetOverlappedResult(pipe, &operation, &written, TRUE);
            }
        }
        CloseHandle(operation.hEvent);
        return good && written == bytes.size();
    }
    bool send(unsigned opcode, const std::string &body) {
        if (body.size() > 65536u)
            return false;
        std::vector<uint8_t> bytes(8u + body.size());
        const uint32_t fields[] = {opcode, uint32_t(body.size())};
        for (unsigned f = 0; f < 2u; ++f)
            for (unsigned i = 0; i < 4u; ++i)
                bytes[f * 4u + i] = uint8_t(fields[f] >> (i * 8u));
        std::copy(body.begin(), body.end(), bytes.begin() + 8u);
        return write_bytes(bytes);
    }
    void disconnect() {
        if (ready)
            std::cerr << "[discord] disconnected\n";
        if (pipe != INVALID_HANDLE_VALUE) {
            CloseHandle(pipe);
            pipe = INVALID_HANDLE_VALUE;
        }
        incoming.clear();
        ready = false;
        sentRevision = ~uint64_t(0);
        nextActivity = {};
    }
    bool connect() {
        for (unsigned i = 0; i < (testPipe.empty() ? 10u : 1u); ++i) {
            const auto name = testPipe.empty() ? L"\\\\?\\pipe\\discord-ipc-" + std::to_wstring(i) : testPipe;
            pipe = CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                               FILE_FLAG_OVERLAPPED, nullptr);
            if (pipe != INVALID_HANDLE_VALUE)
                break;
        }
        if (pipe == INVALID_HANDLE_VALUE)
            return false;
        return send(0u, std::string("{\"v\":1,\"client_id\":\"") + discord::application_id + "\"}");
    }
    bool receive() {
        DWORD available = 0;
        if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &available, nullptr))
            return false;
        if (available) {
            if (incoming.size() + available > 131072u)
                return false;
            const auto old = incoming.size();
            incoming.resize(old + available);
            OVERLAPPED operation{};
            operation.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            if (!operation.hEvent)
                return false;
            DWORD read = 0;
            bool good = ReadFile(pipe, incoming.data() + old, available, &read, &operation) != FALSE;
            if (!good && GetLastError() == ERROR_IO_PENDING) {
                if (WaitForSingleObject(operation.hEvent, 100u) == WAIT_OBJECT_0)
                    good = GetOverlappedResult(pipe, &operation, &read, FALSE) != FALSE;
                else {
                    CancelIoEx(pipe, &operation);
                    GetOverlappedResult(pipe, &operation, &read, TRUE);
                }
            }
            CloseHandle(operation.hEvent);
            if (!good)
                return false;
            incoming.resize(old + read);
        }
        while (incoming.size() >= 8u) {
            const auto word = [&](unsigned at) {
                return uint32_t(incoming[at]) | (uint32_t(incoming[at + 1u]) << 8u) |
                       (uint32_t(incoming[at + 2u]) << 16u) | (uint32_t(incoming[at + 3u]) << 24u);
            };
            const auto opcode = word(0), length = word(4);
            if (length > 65536u || opcode > 4u)
                return false;
            if (incoming.size() < 8u + length)
                break;
            const std::string body(incoming.begin() + 8u, incoming.begin() + 8u + length);
            if (opcode == 2u)
                return false;
            if (opcode == 3u && !send(4u, body))
                return false;
            if (opcode == 1u) {
                if (body.find("\"READY\"") != std::string::npos) {
                    ready = true;
                    std::cerr << "[discord] connected\n";
                }
                if (body.find("\"ERROR\"") != std::string::npos) {
                    std::cerr
                        << "[discord] activity rejected; check application and art asset configuration\n";
                    return false;
                }
            }
            incoming.erase(incoming.begin(), incoming.begin() + 8u + length);
        }
        return true;
    }
    void run() {
        auto retry = std::chrono::steady_clock::time_point{};
        auto opened = retry;
        auto readAt = retry;
        for (;;) {
            const auto clock = std::chrono::steady_clock::now();
            if (clock >= readAt) {
                std::function<bool()> reader;
                {
                    std::lock_guard lock(mutex);
                    reader = enabledReader;
                }
                if (reader)
                    try {
                        const auto value = reader();
                        std::lock_guard lock(mutex);
                        enabled = value;
                    } catch (...) {
                    }
                readAt = clock + std::chrono::seconds(1);
            }
            bool active, stop;
            uint64_t current;
            discord::Activity currentActivity;
            {
                std::lock_guard lock(mutex);
                active = enabled;
                stop = stopping;
                current = revision;
                currentActivity = activity;
            }
            if (stop || !active) {
                if (ready)
                    send(1u, discord::activity_payload(GetCurrentProcessId(), nullptr, started, ++nonce));
                disconnect();
                connection.store(PresenceStatus::off);
                if (stop)
                    break;
            } else {
                connection.store(ready ? PresenceStatus::connected : PresenceStatus::waiting);
                const auto now = std::chrono::steady_clock::now();
                if (pipe == INVALID_HANDLE_VALUE && now >= retry) {
                    retry = now + std::chrono::seconds(5);
                    opened = now;
                    if (!connect())
                        disconnect();
                }
                if (pipe != INVALID_HANDLE_VALUE) {
                    if (!receive() || (!ready && now - opened > std::chrono::seconds(5)))
                        disconnect();
                    else if (ready && current != sentRevision && now >= nextActivity) {
                        if (send(1u, discord::activity_payload(GetCurrentProcessId(), &currentActivity, started,
                                                               ++nonce))) {
                            sentRevision = current;
                            nextActivity = now + std::chrono::seconds(4);
                        } else
                            disconnect();
                    }
                }
            }
            std::unique_lock lock(mutex);
            changed.wait_for(lock, std::chrono::milliseconds(100),
                             [&] { return stopping || enabled != active || revision != current; });
        }
    }
#endif
};
DiscordPresence::DiscordPresence(std::wstring pipe) : m(std::make_unique<Impl>(std::move(pipe))) {}
DiscordPresence::~DiscordPresence() = default;
void DiscordPresence::enable(bool value) {
    std::lock_guard lock(m->mutex);
    if (m->enabled == value)
        return;
    m->enabled = value;
    m->changed.notify_all();
}
void DiscordPresence::watch_enabled(std::function<bool()> reader) {
    std::lock_guard lock(m->mutex);
    m->enabledReader = std::move(reader);
    m->changed.notify_all();
}
void DiscordPresence::update(discord::Scene scene, std::string category) {
    std::lock_guard lock(m->mutex);
    if (m->activity.scene != scene || m->activity.category != category) {
        m->activity.scene=scene;
        m->activity.category=std::move(category);
        ++m->revision;
        m->changed.notify_all();
    }
}
void DiscordPresence::set_game(discord::Game game) {
    std::lock_guard lock(m->mutex);
    if (m->activity.game==game) return;
    m->activity.game=game;
    ++m->revision;
    m->changed.notify_all();
}
PresenceStatus DiscordPresence::status() const noexcept { return m->connection.load(); }
}
