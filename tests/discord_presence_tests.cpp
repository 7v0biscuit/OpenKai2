// SPDX-License-Identifier: GPL-3.0-only
#include "discord_presence.h"
#include "speedrun.h"
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <vector>
namespace {
void require(bool b, const char *why) {
    if (!b)
        throw std::runtime_error(why);
}
struct Handle {
    HANDLE h;
    ~Handle() {
        if (h != INVALID_HANDLE_VALUE && h)
            CloseHandle(h);
    }
};
bool io(HANDLE pipe, bool write, void *data, DWORD count) {
    Handle event{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    OVERLAPPED operation{};
    operation.hEvent = event.h;
    DWORD done = 0;
    bool good = (write ? WriteFile(pipe, data, count, &done, &operation)
                       : ReadFile(pipe, data, count, &done, &operation)) != FALSE;
    if (!good && GetLastError() == ERROR_IO_PENDING) {
        if (WaitForSingleObject(event.h, 6500u) == WAIT_OBJECT_0)
            good = GetOverlappedResult(pipe, &operation, &done, FALSE) != FALSE;
        else {
            CancelIoEx(pipe, &operation);
            GetOverlappedResult(pipe, &operation, &done, TRUE);
        }
    }
    return good && done == count;
}
void connected(HANDLE pipe) {
    Handle event{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    OVERLAPPED operation{};
    operation.hEvent = event.h;
    if (ConnectNamedPipe(pipe, &operation))
        return;
    if (GetLastError() == ERROR_PIPE_CONNECTED)
        return;
    require(GetLastError() == ERROR_IO_PENDING, "Test pipe could not accept a connection");
    if (WaitForSingleObject(event.h, 3000u) != WAIT_OBJECT_0) {
        CancelIoEx(pipe, &operation);
        DWORD done = 0;
        GetOverlappedResult(pipe, &operation, &done, TRUE);
        throw std::runtime_error("Discord client did not connect");
    }
}
std::vector<uint8_t> frame(unsigned op, const std::string &data) {
    std::vector<uint8_t> out(8u + data.size());
    uint32_t size = uint32_t(data.size());
    std::memcpy(out.data(), &op, 4u);
    std::memcpy(out.data() + 4u, &size, 4u);
    std::copy(data.begin(), data.end(), out.begin() + 8u);
    return out;
}
std::pair<unsigned, std::string> read_frame(HANDLE pipe) {
    uint32_t header[2]{};
    require(io(pipe, false, header, 8u), "Missing IPC header");
    require(header[1] <= 65536u, "Oversized outgoing IPC message");
    std::string body(header[1], 0);
    if (!body.empty())
        require(io(pipe, false, body.data(), header[1]), "Truncated outgoing IPC message");
    return {header[0], body};
}
void send(HANDLE pipe, unsigned op, const std::string &text) {
    auto data = frame(op, text);
    require(io(pipe, true, data.data(), DWORD(data.size())), "Cannot send IPC fixture");
}
}
int main() {
    try {
        using openkai2::discord::Scene;
        using openkai2::discord::Game;
        using openkai2::discord::Activity;
        openkai2::speedrun::GuestState guest;
        guest.main_menu = true;
        require(openkai2::discord::offline_scene(guest) == Scene::menus, "Menu activity was not recognized");
        guest.battle = true;
        require(openkai2::discord::offline_scene(guest) == Scene::battle, "Offline battle was not recognized");
        guest.battle_over = true;
        require(openkai2::discord::offline_scene(guest) == Scene::results, "Battle results were not recognized");
        guest.tournament = true;
        require(openkai2::discord::offline_scene(guest) == Scene::tournament, "Tournament should take precedence over a battle");
        guest = {};
        guest.dragon_world = guest.battle = true;
        require(openkai2::discord::offline_scene(guest) == Scene::dragon_world, "Dragon World battles lost their mode");
        const openkai2::discord::Activity budokai3{Scene::budokai3, {}};
        const auto b3 = openkai2::discord::activity_payload(42, &budokai3, 100, 2);
        require(b3.find("Dragon Ball Z: Budokai 3") != std::string::npos &&
                b3.find("docs/budokai-3.md") != std::string::npos,
                "Budokai 3 did not get its own title and guide");
        const Activity hybrid{Scene::dragon_world, {}, Game::budokai25};
        const auto b25 = openkai2::discord::activity_payload(42, &hybrid, 100, 3);
        require(b25.find("Dragon Ball Z: Budokai 2.5") != std::string::npos &&
                b25.find("Exploring Dragon World") != std::string::npos &&
                b25.find("docs/budokai-2.5.md") != std::string::npos,
                "Budokai 2.5 lost its name in Dragon World");
        const Activity variant{Scene::budokai1, {}, Game::budokai15};
        const auto b15 = openkai2::discord::activity_payload(42, &variant, 100, 4);
        require(b15.find("Dragon Ball Z: Budokai 1.5") != std::string::npos &&
                b15.find("docs/budokai-1.5.md") != std::string::npos,
                "Budokai 1.5 did not get its own title and guide");
        const Activity hosting{Scene::hosting_room, {}};
        const auto room = openkai2::discord::activity_payload(42, &hosting, 100, 5);
        require(room.find("Hosting an online lobby") != std::string::npos &&
                room.find("docs/online.md") != std::string::npos,
                "Hosting did not get its own activity card");

        const auto base = L"\\\\?\\pipe\\OpenKai2.DiscordTest." + std::to_wstring(GetCurrentProcessId());
        Handle server{CreateNamedPipeW(base.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,
                                       PIPE_TYPE_BYTE | PIPE_READMODE_BYTE, 1, 4096, 4096, 0, nullptr)};
        require(server.h != INVALID_HANDLE_VALUE, "Cannot create local Discord fixture");
        {
            std::atomic<bool> allowed{true};
            openkai2::DiscordPresence presence(base);
            presence.update(Scene::rooms);
            presence.enable(true);
            presence.watch_enabled([&] { return allowed.load(); });
            connected(server.h);
            const auto hello = read_frame(server.h);
            require(hello.first == 0u &&
                        hello.second.find(openkai2::discord::application_id) != std::string::npos,
                    "Wrong Discord application handshake");
            send(server.h, 3u, std::string("ping\0probe", 10));
            const auto pong = read_frame(server.h);
            require(pong.first == 4u && pong.second == std::string("ping\0probe", 10),
                    "IPC ping payload did not survive its pong");
            auto ready = frame(1u, "{\"evt\":\"READY\",\"data\":{}}");
            require(io(server.h, true, ready.data(), 3u), "Cannot split READY header");
            std::this_thread::sleep_for(std::chrono::milliseconds(150));
            DWORD available = 0;
            PeekNamedPipe(server.h, nullptr, 0, nullptr, &available, nullptr);
            require(!available, "Activity was sent before a complete READY frame");
            require(io(server.h, true, ready.data() + 3u, DWORD(ready.size() - 3u)),
                    "Cannot finish READY frame");
            auto activity = read_frame(server.h);
            require(activity.first == 1u && activity.second.find("SET_ACTIVITY") != std::string::npos,
                    "Missing launcher activity");
            require(activity.second.find("Browsing online play") != std::string::npos &&
                    activity.second.find("docs/online.md") != std::string::npos,
                    "Launcher activity did not include the online context");
            require(activity.second.find("\"label\":\"Windows download\"") != std::string::npos,
                    "Activity is missing the Windows download button");
            require(activity.second.find("\"large_image\":\"openkai2\"") != std::string::npos,
                    "Activity does not use the executable's shared icon asset");
            presence.update(Scene::rooms);
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            PeekNamedPipe(server.h, nullptr, 0, nullptr, &available, nullptr);
            require(!available, "Unchanged activity was repeatedly sent");
            presence.set_game(Game::budokai25);
            presence.update(Scene::dragon_world);
            presence.update(Scene::speedrun, "Test \"category\"\n");
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            PeekNamedPipe(server.h, nullptr, 0, nullptr, &available, nullptr);
            require(!available, "Activity updates were not rate limited");
            activity = read_frame(server.h);
            require(activity.second.find("Speedrun | Test \\\"category\\\"\\u000a") != std::string::npos &&
                    activity.second.find("docs/speedrun.md") != std::string::npos &&
                    activity.second.find("Dragon Ball Z: Budokai 2.5") != std::string::npos,
                    "Latest game activity did not replace launcher state with escaped text");
            allowed = false;
            activity = read_frame(server.h);
            require(activity.second.find("\"activity\":null") != std::string::npos,
                    "Saved preference change did not clear the game activity");
        }
        const auto start = std::chrono::steady_clock::now();
        {
            openkai2::DiscordPresence missing(base + L".missing");
            missing.enable(true);
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        require(std::chrono::steady_clock::now() - start < std::chrono::milliseconds(700),
                "Missing Discord client delayed shutdown");
        const auto blockedName = base + L".blocked";
        Handle blocked{CreateNamedPipeW(blockedName.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,
                                        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE, 1, 1, 1, 0, nullptr)};
        require(blocked.h != INVALID_HANDLE_VALUE, "Cannot create stalled Discord fixture");
        auto client = std::make_unique<openkai2::DiscordPresence>(blockedName);
        client->enable(true);
        connected(blocked.h);
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        const auto stopped = std::chrono::steady_clock::now();
        client.reset();
        require(std::chrono::steady_clock::now() - stopped < std::chrono::milliseconds(700),
                "Unresponsive Discord peer delayed shutdown");
        std::cout << "Discord local IPC checks passed: app ID, fragmented READY, ping/pong, JSON escaping, "
                     "shared icon, scene updates, coalescing, live preference changes, and bounded "
                     "missing/stalled-client shutdown.\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
