// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <memory>
#include <functional>
#include <string>

namespace openkai2 {
enum class PresenceStatus { off, waiting, connected };
namespace speedrun { struct GuestState; }
namespace discord {
enum class Scene {
    launcher, rooms, speedrun_setup, mods,
    budokai2_start, budokai2, menus, dragon_world, tournament, battle,
    speedrun, online_connecting, online_match, online_finished, budokai3_start, budokai3, budokai1_start, budokai1,
    hosting_room, joining_room, profile, achievements, screenshots, settings, local_tournament, results
};
enum class Game { unspecified, budokai1, budokai15, budokai2, budokai25, budokai3 };
struct Activity {
    Scene scene = Scene::launcher;
    std::string category;
    Game game = Game::unspecified;
};
inline constexpr char application_id[] = "1565006652468625510";
inline constexpr char image_asset[] = "openkai2";
Scene offline_scene(const speedrun::GuestState &state);
std::string activity_payload(unsigned pid, const Activity *activity, long long started,
                             unsigned long long nonce);
}

class DiscordPresence {
  public:
    explicit DiscordPresence(std::wstring testPipe = {});
    ~DiscordPresence();
    DiscordPresence(const DiscordPresence &) = delete;
    DiscordPresence &operator=(const DiscordPresence &) = delete;
    void enable(bool enabled);
    void watch_enabled(std::function<bool()> reader);
    void update(discord::Scene scene, std::string category = {});
    void set_game(discord::Game game);
    PresenceStatus status() const noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> m;
};
}
