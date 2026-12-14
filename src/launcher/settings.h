// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <map>
#include <filesystem>
#include <optional>
#include <string>
#include <tuple>
#include <vector>
#include "input_bindings.h"
#include "speedrun_items.h"
#include "launcher/appearance.h"
#include "launcher/features.h"
#include "mods/mod_library.h"

namespace openkai2::launcher {
inline constexpr unsigned settings_defaults_revision = 1;

struct Settings {
    std::filesystem::path iso;
    std::filesystem::path importIso;
    std::filesystem::path budokai1Iso, homeMusicFile;
    unsigned fps = 240, width = 1280, height = 720;
    unsigned windowMode = 0;
    unsigned antialiasing = 0;
    unsigned textureFilter = 0;
    unsigned upscaler = 1;
    unsigned aspect = 0;
    unsigned internalScale = 0;
    unsigned hdTextures = 0;
    bool music = true;
    bool vsync = true, autoBackups = true;
    unsigned backupInterval = 0;
    bool audio = true;
    unsigned volume = 100;
    unsigned cpuDifficulty = 0;
    bool autoUpdates = true;
    bool discordPresence = true;
    bool discordLauncherActivity = true;
    int discord_activity_choice() const {
        return discordPresence ? (discordLauncherActivity ? 2 : 1) : 0;
    }
    bool helpHints = true;
    unsigned updateChannel = 1;
    std::string renderer = "d3d12";
    int windowLeft = 0, windowTop = 0, windowWidth = 0, windowHeight = 0;
    bool windowMaximized = false;
    unsigned speedrun = 0;
    bool permadeath = false;
    bool fpsCounter = true;
    bool randomizer = false;
    unsigned gameplay = 0;
    bool ps2LoadTimes = true;
    unsigned runAhead = 0;
    unsigned highFrameRate = 1;
    unsigned imageEffect = 0;
    unsigned colorCorrection = 0;
    unsigned hudLayout = 0;
    unsigned brightness = 1;
    // Display and graphics choices kept for each game (indexed like `gameplay`) when the
    // "game_presets" feature is on. `displayGame` is the game the current choices belong to.
    struct DisplayPreset {
        bool saved = false;
        unsigned fps = 0, width = 0, height = 0, windowMode = 0, antialiasing = 0, textureFilter = 0, upscaler = 0,
                 aspect = 0, internalScale = 0, hdTextures = 0, imageEffect = 0, colorCorrection = 0, brightness = 0;
        bool vsync = true;
        std::string renderer;
        unsigned highFrameRate = 0; // Zero in presets saved before interpolation was stored per game.
        bool operator==(const DisplayPreset& other) const {
            const auto fields=[](const DisplayPreset& preset) {
                return std::tie(preset.saved,preset.fps,preset.width,preset.height,preset.windowMode,preset.antialiasing,
                                preset.textureFilter,preset.upscaler,preset.aspect,preset.internalScale,preset.hdTextures,
                                preset.imageEffect,preset.colorCorrection,preset.brightness,preset.vsync,preset.renderer,preset.highFrameRate);
            };
            return fields(*this)==fields(other);
        }
    };
    std::array<DisplayPreset, 5> gamePresets{};
    unsigned displayGame = 0;
    unsigned defaultsRevision = settings_defaults_revision;
    // The launcher version the player last opened, so a "what's new" notice shows once after an update.
    std::string seenVersion;
    // Getting started: 1 shown once, 2 controls checked, 4 graphics checked, 8 hidden.
    unsigned gettingStarted = 0;
    DisplayPreset display_preset() const {
        return {true, fps, width, height, windowMode, antialiasing, textureFilter, upscaler, aspect, internalScale,
                hdTextures, imageEffect, colorCorrection, brightness, vsync, renderer, highFrameRate};
    }
    void apply_display(const DisplayPreset &p) {
        if (!p.saved) return;
        fps = p.fps; width = p.width; height = p.height; windowMode = p.windowMode; antialiasing = p.antialiasing;
        textureFilter = p.textureFilter; upscaler = p.upscaler; aspect = p.aspect; internalScale = p.internalScale;
        hdTextures = p.hdTextures; imageEffect = p.imageEffect; colorCorrection = p.colorCorrection;
        brightness = p.brightness; vsync = p.vsync; renderer = p.renderer;
        if (p.highFrameRate) highFrameRate=p.highFrameRate;
    }
    void select_game(unsigned game) {
        if (game>=gamePresets.size()) return;
        if (feature("game_presets")==1 && displayGame!=game) {
            gamePresets[displayGame]=display_preset();
            apply_display(gamePresets[game]);
            displayGame=game;
        }
        if (feature("game_controls")==1 && gameplay!=game) {
            controlPresets[gameplay]=controls;
            for (auto& preset : controlPresets)
                if (!preset) preset=controls;
            controls=*controlPresets[game];
        }
        gameplay=game;
    }
    input::Bindings controls;
    std::array<std::optional<input::Bindings>,5> controlPresets;
    unsigned overlayItems = speedrun::overlay_defaults;
    unsigned overlayCorner = 0, overlaySize = 1, overlayBackground = 1, overlaySplits = 1;
    std::array<unsigned, speedrun::overlay_color_roles> overlayColors{0, 2, 3, 4};
    unsigned overlayDecimals = 2;
    unsigned overlayMargin = 1, overlayShape = 0;
    std::string overlayTitle, overlaySplitNames;
    struct SplitStyle {
        std::string run;
        unsigned index = 0;
        std::string name, image, imageName;
    };
    std::vector<SplitStyle> splitStyles;
    std::string onlineName = "Player";
    std::string onlineAddress;
    unsigned onlinePort = 7350, onlineDelay = 0;
    std::vector<std::string> onlineProfiles;
    std::vector<std::string> onlineKeys;
    unsigned onlineVisibility = 0;
    unsigned onlineRoomFilter = 0, onlinePlayerFilter = 0, homeFriendScope = 0;
    struct Friend {
        std::string owner, id, name;
        int64_t seen = 0;
        // Private to this PC: never sent to the online service.
        std::string nickname, note;
    };
    std::vector<Friend> onlineFriends, blockedPlayers, recentPlayers;
    // How many online matches each profile has played against each opponent.
    struct Rival {
        std::string owner, id;
        unsigned matches = 0;
    };
    std::vector<Rival> rivals;
    // Head to head: each online match with a player, kept on this PC. Result 0 unmarked, 1 won, 2 lost.
    struct Meeting {
        std::string owner, id;
        int64_t at = 0;
        unsigned ping = 0, delay = 0, result = 0;
        bool relayed = false;
    };
    std::vector<Meeting> meetings;
    static constexpr std::size_t meetings_per_player = 30, meetings_limit = 600;
    struct ProfileStyle {
        std::string id, initials, tagline;
        unsigned accent = 0;
        std::string image, imageName;
        unsigned pictureFit = 0, availability = 0;
        bool notifications = true;
        uint32_t nameColor = 0;
        unsigned fighter = 0, sharing = 0;
        bool friendAlerts = true;
        unsigned nameEffect = 0;
        std::string about, link;
        unsigned region = 0, playstyle = 0;
        uint32_t matches = 0;
        int64_t since = 0;
        unsigned frame = 0, backdrop = 0, title = 0, frameColor = 0, featured = 0;
        std::array<unsigned,2> shelf{};
        unsigned seal = 0;
        // Online matches played while each fighter was your main (fighter number to matches). Kept on this PC.
        std::map<unsigned,uint32_t> fighterMatches;
        enum RequestPolicy : unsigned { everyone, hide_repeats, nobody };
        unsigned friendRequests = everyone;
    };
    std::vector<ProfileStyle> profileStyles;
    struct SavedLook {
        std::string owner, name;
        unsigned slot=0;
        AppearanceLook style;
    };
    static constexpr unsigned profile_look_slots=3;
    std::vector<SavedLook> savedLooks;
    std::string onlineRoom, onlinePassword, onlineLobby;
    bool onlineListed = true;
    unsigned launcherTheme = 0, launcherAccent = 0, startPage = 0, lastPage = 0, launcherInterface = 1, waveSky = 0;
    bool waveEmblem = true;
    unsigned waveBallStars = 4;
    unsigned launcherClock = 0, waveRibbons = 0, waveTemplate = 0;
    // Wave editor: your own deep, middle and highlight sky colours (0xRRGGBB), or -1 to follow the chosen sky.
    std::array<int32_t, 3> waveCustomSky{-1, -1, -1};
    // Accent colour follows the active profile's player card instead of launcherAccent.
    bool cardAccent = false;
    std::string raUser, raToken, gameCover;
    std::array<std::string,5> gameCovers;
    bool raHardcore = false, achievementsPaused = false;
    int64_t achievementsPausedAt = 0;
    int64_t playSeconds = 0, lastPlayed = 0, sessions = 0;
    static constexpr unsigned noLastGame=5;
    unsigned lastGame=noLastGame;
    struct GameTime {
        int64_t seconds=0, lastPlayed=0, sessions=0;
    };
    std::array<GameTime,5> gameTime{};
    unsigned continue_game() const {return lastGame<gameTime.size() ? lastGame : gameplay;}
    void record_session(unsigned game,int64_t seconds,int64_t stamp) {
        if (game>=gameTime.size() || seconds<5) return;
        auto& time=gameTime[game];
        time.seconds+=seconds;
        time.lastPlayed=lastPlayed=stamp;
        playSeconds+=seconds;
        ++sessions;
        ++time.sessions;
        lastGame=game;
    }
    unsigned homeCategory = 0;
    std::array<unsigned, 6> homeItems{};
    std::array<unsigned, tab_count> tabOrder = default_tab_order;
    static constexpr size_t launcher_pin_limit=8;
    // Byte limits for a friend's private nickname and note (UTF-8).
    static constexpr size_t friend_nickname_limit=96, friend_note_limit=480;
    std::vector<unsigned> launcherPins;
    unsigned hiddenTabs = 0;
    // Keep each page's view choices without saving search text.
    struct Views {
        unsigned players=0, friends=0, mods=0, saves=0, backupOrder=0, notifications=0;
    } views;
    std::vector<mods::ModProfile> modProfiles;
    CustomColors launcherColors = no_custom_colors();
    std::array<unsigned, feature_count> features{};
    unsigned feature(std::string_view key) const {
        const auto index = feature_index(key);
        return index < feature_count ? features[index] : 0u;
    }
};
struct SplitAppearance {
    std::vector<std::string> names;
    std::vector<std::filesystem::path> images;
};
SplitAppearance split_appearance(const Settings& settings, const std::string& run, const std::filesystem::path& image_directory);

std::filesystem::path settings_path();
std::string clip_utf8(const std::string& value,size_t limit);
std::optional<unsigned> gameplay_named(const std::string &name);
std::filesystem::path textures_directory();
Settings read_settings(const std::filesystem::path &file, bool salvage = false);
void write_settings(const std::filesystem::path &file, const Settings &settings);
std::optional<size_t> active_profile_index(const Settings& settings);
void create_first_profile(Settings& settings, const std::string& name);
inline constexpr char profile_required[]="Create a profile in the OpenKai2 launcher or use --create-profile NAME before playing.";
void validate_settings(const Settings &settings);
std::string current_renderer(const std::string& renderer);
void reset_game_display(Settings& s);
// A theme pack holds the launcher's look (theme, accent, custom colours, wave sky, emblem, clock, ribbons,
// home template and Dragon Ball stars) as a small text file that can be shared.
std::string format_theme_pack(const Settings &settings);
// Applies a theme pack to `settings`. Leaves `settings` unchanged and returns false if the text is not a
// valid theme pack.
bool apply_theme_pack(const std::string &text, Settings &settings);
Settings profile_recovery(const Settings& settings, size_t index, const std::string& id);
void restore_profile(Settings& settings, const Settings& recovery);
std::wstring quote_argument(const std::wstring &value);
}
