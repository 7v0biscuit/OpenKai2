// SPDX-License-Identifier: GPL-3.0-only
#include "companion_game.h"
#include "fight_screen.h"
#include "host_input.h"
#include <ctime>
#include "disc_image.h"
#include "host_audio.h"
#include "host_session.h"
#include "machine_state.h"
#include "cpu_difficulty.h"
#include "state_archive.h"
#include "input_bindings.h"
#include "openkai2_build_revision.h"
#include "display_settings.h"
#include "ee_disc_timing.h"
#include "graphics_settings.h"
#include "launcher/settings.h"
#include "render/gpu_backend.h"
#include "render/async_backend.h"
#include "render/hd_textures.h"
#include "ps2_runtime.h"
#include "runtime/ee_scheduler.h"
#include "frame_presenter.h"
#include "runtime/ps2_memory.h"
#include "launcher/session.h"
#include "achievements.h"
#include "ed25519.h"
#include "retroachievements.h"
#include <raylib.h>
#include <algorithm>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <iostream>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <chrono>
#include <deque>
#include <vector>
#include "instant_replay_banner.h"
#include "replay_camera.h"
#include "game_screenshot.h"
#include "clip_recorder.h"

namespace openkai2 {
namespace {
EeDiscClock eeDisc;
PS2Runtime::RecompiledFunction originalCdRead = nullptr, originalCdSeek = nullptr, originalCdSync = nullptr;
constexpr unsigned stalled_poll_limit = 64;
uint64_t lastPollTick = 0;
unsigned stalledPolls = 0;

void timedCdRead(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const uint32_t lsn = getRegU32(context, 4), sectors = getRegU32(context, 5);
    originalCdRead(memory, context, runtime);
    if (getRegU32(context, 2) == 1u)
        eeDisc.read(runtime->eeScheduler().currentVSyncTick(), lsn, sectors);
}

void timedCdSeek(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const uint32_t lsn = getRegU32(context, 4);
    originalCdSeek(memory, context, runtime);
    if (getRegU32(context, 2) == 1u)
        eeDisc.seek(runtime->eeScheduler().currentVSyncTick(), lsn);
}

void timedCdSync(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const uint64_t tick = runtime->eeScheduler().currentVSyncTick();
    stalledPolls = tick == lastPollTick ? stalledPolls + 1u : 0u;
    lastPollTick = tick;
    if ((getRegU32(context, 4) & 1u) && eeDisc.busy(tick) && stalledPolls < stalled_poll_limit) {
        setReturnS32(context, 1);
        return;
    }
    originalCdSync(memory, context, runtime);
}

struct FpsCounter {
    uint64_t counted = 0;
    unsigned frames = 0, shown = 0;
    double window = 0.0;
    bool hidden = false;
} fpsCounter;
bool showFpsCounter = false;
std::function<void()> gameOverlay;
std::function<void()> fightPresent;
std::function<bool()> serverWindow;
constexpr int hidden_present_ms = 50;
std::filesystem::path stateFile;
std::function<void(unsigned)> cpuDifficulty;
std::function<std::string()> takeNotice;
unsigned cpuLevel = 0;
std::mutex toastMutex;
std::string toastText;
double toastUntil = 0.0;

void toast(std::string text) {
    std::lock_guard lock(toastMutex);
    fight_screen::guest_notice(text);
    toastText = std::move(text);
    toastUntil = GetTime() + 2.5;
}

void saveState() {
    request_machine_save([](MachineStateResult result) {
        if (!result.ok) {
            toast("Could not save state: " + result.message);
            return;
        }
        std::thread([data = std::move(result.data)]() {
            try {
                std::filesystem::create_directories(stateFile.parent_path());
                const auto wrapped = wrap_machine_state(data);
                auto temporary = stateFile;
                temporary += ".tmp";
                {
                    std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
                    out.write(reinterpret_cast<const char *>(wrapped.data()), std::streamsize(wrapped.size()));
                    if (!out) throw std::runtime_error("cannot write the file");
                }
                std::filesystem::rename(temporary, stateFile);
                toast("State saved");
            } catch (const std::exception &error) {
                toast(std::string("Could not save state: ") + error.what());
            }
        }).detach();
    });
}

void loadState() {
    std::ifstream in(stateFile, std::ios::binary);
    if (!in) {
        toast("No saved state yet. F5 saves one");
        return;
    }
    const std::vector<uint8_t> file((std::istreambuf_iterator<char>(in)), {});
    std::vector<uint8_t> body;
    std::string problem;
    if (!unwrap_machine_state(file, body, problem)) {
        toast("Cannot load the saved state: " + problem);
        return;
    }
    request_machine_load(std::move(body), [](MachineStateResult result) {
        toast(result.ok ? "State loaded" : "Could not load state: " + result.message);
    });
}

void drawStates() {
    if (takeNotice)
        if (std::string text = takeNotice(); !text.empty()) toast(std::move(text));
    if (cpuDifficulty && fight_screen::key_pressed(KEY_F6)) {
        cpuLevel = (cpuLevel + 1u) % cpu::level_count;
        cpuDifficulty(cpuLevel);
        toast(std::string("CPU difficulty: ") + cpu::level_name(cpuLevel));
    }
    if (fight_screen::key_pressed(KEY_F4)) {
        auto &textures = hd::library();
        if (!textures.replacing())
            toast("HD textures are off. Choose them in Settings, with internal resolution 2x or higher");
        else {
            hd::set_shown(!hd::shown());
            const auto counts = textures.counts();
            toast(hd::shown() ? "HD textures on: " + std::to_string(counts.packed) + " from packs, " + std::to_string(counts.upscaled) + " upscaled"
                              : std::string("HD textures off (original textures). F4 turns them back on"));
        }
    }
    enable_instant_replay(!stateFile.empty());
    if (fight_screen::key_pressed(KEY_F3)) {
        if (stateFile.empty()) toast("Instant replay is off in this mode");
        else request_instant_replay([](std::string text) { toast(std::move(text)); });
    }
    if (fight_screen::key_pressed(KEY_F1) && instant_replay_playing()) toggle_instant_replay_slow_motion();
    if (fight_screen::key_pressed(KEY_F2)) {
        if (stateFile.empty()) toast("Clips are off in this mode");
        else clip::request();
    }
    update_replay_camera();
    draw_instant_replay_banner(clip::recording());
    if (instant_replay_playing() && (fight_screen::key_pressed(KEY_F5) || fight_screen::key_pressed(KEY_F9)))
        toast("Save states wait until the replay ends");
    else if (stateFile.empty() && fight_screen::guest_active() && (fight_screen::key_pressed(KEY_F5) || fight_screen::key_pressed(KEY_F9)))
        toast("Save states work outside Budokai 3 fights");
    else if (!stateFile.empty() && !machine_state_pending()) {
        if (fight_screen::key_pressed(KEY_F5)) saveState();
        else if (fight_screen::key_pressed(KEY_F9)) loadState();
    }
    std::string text;
    {
        std::lock_guard lock(toastMutex);
        if (GetTime() < toastUntil) text = toastText;
    }
    if (text.empty()) return;
    const float scale = std::max(0.75f, float(GetScreenHeight()) / 1080.0f);
    const int size = int(24.0f * scale + 0.5f);
    const float width = float(MeasureText(text.c_str(), size)), pad = 10.0f * scale;
    const float x = (float(GetScreenWidth()) - width) / 2.0f - pad, y = float(GetScreenHeight()) - float(size) - 40.0f * scale;
    DrawRectangleRounded({x, y, width + pad * 2.0f, float(size) + pad * 2.0f}, 0.35f, 6, Color{10, 12, 18, 190});
    DrawText(text.c_str(), int(x + pad), int(y + pad), size, Color{245, 245, 240, 240});
}

void followServerWindow() {
    if (!serverWindow) return;
    const bool show = serverWindow();
    if (fight_screen::guest_active()) {
        static bool serving = false;
        fight_screen::guest_serving(show);
        fight_screen::guest_poll_keys();
        if (!show) std::this_thread::sleep_for(std::chrono::milliseconds(hidden_present_ms));
        if (show == serving) return;
        serving = show;
        input::set_blocked(!show);
        set_host_audio_muted(!show);
        return;
    }
    if (!show && IsWindowHidden()) std::this_thread::sleep_for(std::chrono::milliseconds(hidden_present_ms));
    if (show != IsWindowHidden()) return;
    if (show) {
        ClearWindowState(FLAG_WINDOW_HIDDEN);
        SetWindowFocused();
    } else {
        SetWindowState(FLAG_WINDOW_HIDDEN);
    }
    input::set_blocked(!show);
    set_host_audio_muted(!show);
}

void drawFpsCounter(PS2Runtime &runtime, void *) {
    followServerWindow();
    if (fightPresent) fightPresent();
    if (gameOverlay) gameOverlay();
    if (IsKeyPressed(KEY_F12)) take_game_screenshot([](std::string text) { toast(std::move(text)); });
    clip::frame(runtime.memory().gs().vsyncTick.load(std::memory_order_acquire), [](std::string text) { toast(std::move(text)); });
    drawStates();
    if (!showFpsCounter) return;
    if (IsKeyPressed(KEY_F7)) fpsCounter.hidden = !fpsCounter.hidden;
    const double now = GetTime();
    if (const uint64_t frame = latest_presented_frame(); frame != fpsCounter.counted) {
        fpsCounter.counted = frame;
        ++fpsCounter.frames;
    }
    if (fpsCounter.window == 0.0) fpsCounter.window = now;
    if (now - fpsCounter.window >= 0.5) {
        fpsCounter.shown = unsigned(fpsCounter.frames / (now - fpsCounter.window) + 0.5);
        fpsCounter.frames = 0;
        fpsCounter.window = now;
    }
    if (fpsCounter.hidden) return;
    const float scale = std::max(0.75f, float(GetScreenHeight()) / 1080.0f);
    const std::string value = std::to_string(fpsCounter.shown) + " FPS";
    const int size = int(20.0f * scale + 0.5f);
    const float width = float(MeasureText(value.c_str(), size)), padX = 9.0f * scale, padY = 4.0f * scale;
    const float x = float(GetScreenWidth()) - width - 14.0f * scale - padX * 2.0f, y = 10.0f * scale;
    DrawRectangleRounded({x, y, width + padX * 2.0f, float(size) + padY * 2.0f}, 0.35f, 6, Color{10, 12, 18, 150});
    DrawText(value.c_str(), int(x + padX), int(y + padY), size, Color{245, 245, 240, 230});
}

void bindDiscReads(PS2Runtime &runtime, const CompanionGame &game) {
    originalCdRead = runtime.lookupFunction(game.cdRead);
    originalCdSync = runtime.lookupFunction(game.cdSync);
    originalCdSeek = game.cdSeek ? runtime.lookupFunction(game.cdSeek) : nullptr;
    bool bound = originalCdRead && originalCdSync && runtime.replaceFunction(game.cdRead, timedCdRead) &&
                 runtime.replaceFunction(game.cdSync, timedCdSync);
    if (game.cdSeek) bound = bound && originalCdSeek && runtime.replaceFunction(game.cdSeek, timedCdSeek);
    if (!bound) throw std::runtime_error("Cannot bind the " + game.name + " disc reads");
}

struct GameTrophies {
    std::filesystem::path file;
    achievements::CompanionTracker tracker;
    achievements::Game game{};
    achievements::DrillInput input;
    std::function<float(const uint8_t *)> opponent;
    float previousHP=-1;
    bool performed=false, entered=false;
    double playClock=0, fightClock=0, fightRun=0, calm=0;
    std::function<bool(const uint8_t *)> battle;
    std::unique_ptr<retro::Session> retro;
    std::deque<std::string> notices;
    uint64_t field = 0;
    double previous = 0, shown = 0, saved = 0;

    explicit GameTrophies(std::filesystem::path path)
        : file(std::move(path)), tracker(achievements::load_companion(file)) {}

    static void render(PS2Runtime &runtime, void *user) {
        auto &state = *static_cast<GameTrophies *>(user);
        drawFpsCounter(runtime, nullptr);
        const auto tick = runtime.memory().gs().vsyncTick.load(std::memory_order_acquire);
        const double now = GetTime();
        if (state.field != tick && !high_frame_rate_drawing() && !instant_replay_playing()) {
            state.field = tick;
            const bool fighting=state.battle && state.battle(runtime.memory().getRDRAM());
            if (fighting && widescreen_hud_sprites()) note_widescreen_hud_scene();
            publish_game_scene(GetWindowHandle(), fighting ? GameScene::battle : GameScene::playing);
            if (IsWindowFocused() && state.previous && state.battle) {
                const auto mem=runtime.memory().getRDRAM();
                auto &p=state.tracker.progress();
                const auto before=p;
                const double step=std::clamp(now-state.previous,0.0,0.25);
                state.tracker.update(now-state.previous,fighting);
                const auto stamp=int64_t(std::time(nullptr));
                const auto week=achievements::circuit_week(stamp);
                const auto challenge=[&](achievements::Measure measure,unsigned amount) {
                    for (const auto &done:achievements::record(p,state.game,stamp,measure,amount))
                        state.enqueue(std::string(done.daily ? "Daily fight  /  " : done.monthly ? "Monthly challenge  /  " : "Weekly challenge  /  ")+done.challenge->title+"  +"+std::to_string(done.challenge->reward)+" XP");
                };
                const auto seconds=[&](double &clock) {
                    clock+=step;
                    const unsigned whole=unsigned(clock);
                    clock-=whole;
                    return whole;
                };
                if (const unsigned played=seconds(state.playClock)) challenge(achievements::Measure::play_seconds,played);
                if (fighting) {
                    state.calm=0;
                    state.fightRun+=step;
                    if (const unsigned fought=seconds(state.fightClock)) challenge(achievements::Measure::battle_seconds,fought);
                    if (!state.entered && state.fightRun>=1.0) { state.entered=true;challenge(achievements::Measure::battles,1); }
                } else if ((state.calm+=step)>=2.0) {
                    state.entered=false;
                    state.fightRun=0;
                }
                const bool drill=state.input.sample(achievements::weekly_drill(state.game,week),fighting,primary_pad_buttons.load(),now);
                if (drill) {
                    state.performed=true;
                    const bool circuit=achievements::record_drill(p,state.game,week);
                    if (circuit) state.enqueue("Weekly circuit complete  +"+std::to_string(achievements::weekly_drill(state.game,week).reward)+" XP");
                    challenge(achievements::Measure::drills,1);
                    if (circuit) challenge(achievements::Measure::circuits,1);
                }
                if (!fighting && state.performed) { p.xp+=10;state.performed=false; }
                const float hp=state.opponent && fighting ? state.opponent(mem) : -1.f;
                if (state.previousHP>0 && hp==0) { ++p.wins;p.xp+=25;state.enqueue("Knockout  +25 XP");challenge(achievements::Measure::knockouts,1); }
                state.previousHP=hp;
                for (const auto &trophy:achievements::companion_definitions) {
                    if (before.value(trophy)>=trophy.goal || p.value(trophy)<trophy.goal) continue;
                    p.xp+=trophy.points;
                    state.enqueue(std::string(achievements::rarity(trophy.points))+"  /  "+trophy.title+"  +"+std::to_string(trophy.points)+" XP");
                }
                if (drill || before.xp!=p.xp || before.weekly.done!=p.weekly.done || before.monthly.done!=p.monthly.done || now - state.saved >= 10.0) {
                    achievements::save_companion(state.file, state.tracker.progress());
                    state.saved = now;
                }
            }
            state.previous = now;
            if (state.retro) {
                state.retro->frame();
                for (auto &event : state.retro->take()) {
                    if (event.kind == retro::Event::Kind::unlocked) state.enqueue("RetroAchievement unlocked: " + event.title);
                    else if (event.kind == retro::Event::Kind::completed) state.enqueue("Set mastered: " + event.title);
                    else state.enqueue(std::move(event.title));
                }
            }
        }
        state.draw_notice(now);
    }

    void enqueue(std::string value) {
        if (notices.size() < 12) notices.push_back(std::move(value));
    }

    void draw_notice(double now) {
        if (notices.empty()) { shown = 0; return; }
        if (!shown) shown = now;
        if (now - shown > 4.5) { notices.pop_front(); shown = 0; return; }
        const int size = std::max(15, GetScreenHeight()/42);
        const int width = std::min(GetScreenWidth()-36, MeasureText(notices.front().c_str(), size)+36);
        if (width < 40) return;
        const float enter=std::clamp(float((now-shown)*5.0),0.f,1.f);
        const int left=GetScreenWidth()-width-18+int((1-enter)*(1-enter)*width), top=size;
        DrawRectangle(left,top-3,int(width*(1-(now-shown)/4.5)),3,Color{110,196,255,245});
        DrawRectangle(left, top, width, size*2+12, Color{13,24,46,232});
        DrawRectangle(left, top, 4, size*2+12, Color{245,180,85,255});
        BeginScissorMode(left+14, top, width-24, size*2+12);
        DrawText(notices.front().c_str(), left+16, top+(size+12)/2, size, RAYWHITE);
        EndScissorMode();
    }
};
}

int run_companion_game(int argc, char *argv[], CompanionGame game) {
    StartupLog log;
    try {
        bool fightServer = false;
        for (int i = 1; i < argc; ++i) fightServer |= std::string(argv[i]).rfind("--fight-server=", 0) == 0;
        const std::string logName = game.tag + (fightServer ? "-fights.log" : ".log");
        log.open(logName.c_str());
        std::vector<std::string> positional;
        std::string renderer = "auto", fpsLimit;
        bool original = false, variant = false;
        for (int i = 1; i < argc; ++i) {
            const std::string argument = argv[i];
            if (argument == "--original") original = true;
            else if (!game.variantFlag.empty() && argument == game.variantFlag) variant = true;
            else if (argument.rfind("--renderer=", 0u) == 0u) renderer = argument.substr(11u);
            else if (argument.rfind("--fps-limit=", 0u) == 0u) fpsLimit = argument.substr(12u);
            else if (argument.rfind("--screen=", 0u) == 0u) fight_screen::guest_open(argument.substr(9u));
            else if (game.option && game.option(argument)) continue;
            else positional.push_back(argument);
        }
        const bool serving = game.serving && game.serving();
        const bool linked = game.linked && game.linked();
        if (positional.size() != 1u || positional[0] == "--help" || positional[0] == "-h") {
            std::cerr << "Usage: OpenKai2 [--original] " << (game.variantFlag.empty() ? "" : "[" + game.variantFlag + "] ") << "[--renderer=auto|d3d12|vulkan|cpu] [--fps-limit=N] <" << game.name << " USA ISO>\n";
            return 2;
        }
        const std::filesystem::path image = positional[0];
        launcher::Settings preferences;
        try { preferences = launcher::read_settings(launcher::settings_path(), true); }
        catch (const std::exception &error) { std::cerr << "[settings] " << error.what() << "; using defaults\n"; }
        const auto profile = launcher::active_profile_index(preferences);
        if (!profile)
            throw std::runtime_error(launcher::profile_required);
        const auto gameMode = game.tag == "budokai1" ? (variant && !original ? achievements::Game::budokai15 : achievements::Game::budokai1)
                            : original ? achievements::Game::budokai3 : achievements::Game::budokai25;
        const bool useRetro = gameMode == achievements::Game::budokai1 || gameMode == achievements::Game::budokai3;
        const bool hardcore = useRetro && !preferences.raToken.empty() && preferences.raHardcore;
        const bool fightHost = !original && !hardcore && !serving && !linked && game.fightHost && game.fightHost(variant);
        struct StopFights {
            std::function<void()> stop;
            ~StopFights() { if (stop) stop(); }
        } stopFights{fightHost ? game.fightStop : std::function<void()>{}};
        std::optional<launcher::SessionLock> gameSession;
        if (!serving && !linked) gameSession.emplace();
        if (original) {
            preferences.highFrameRate = 1u;
            preferences.fpsCounter = false;
            preferences.ps2LoadTimes = true;
            preferences.internalScale = 1u;
            preferences.textureFilter = 0u;
            preferences.hdTextures = 0u;
        }
        set_host_audio_options({preferences.audio, preferences.volume});
        input::set_active(preferences.controls);
        input::set_keyboard_left_stick(true);
        if (fpsLimit.empty()) fpsLimit = std::to_string(preferences.fps);
        set_window_fps_limit(parse_window_fps_limit(fpsLimit));
        GraphicsSettings display;
        display.width = preferences.width; display.height = preferences.height;
        display.textureFilter = preferences.textureFilter; display.upscaler = preferences.upscaler;
        display.antialiasing = preferences.antialiasing; display.aspect = preferences.aspect;
        display.internalScale = preferences.internalScale; display.automaticScale = display.internalScale == 0u;
        display.effect = std::min(preferences.imageEffect, 6u); display.color = std::min(preferences.colorCorrection, 5u); display.hud = std::min(preferences.hudLayout, 1u); display.brightness = std::min(preferences.brightness, 3u);
        if (display.internalScale == 0u)
            display.internalScale = automatic_internal_scale(preferences.height, preferences.hdTextures != 0u);
        display.hdTextures = display.internalScale > 1u ? preferences.hdTextures : 0u;
        display.textureFolder = launcher::textures_directory();
        display.borderless = preferences.windowMode != 0; display.vsync = preferences.vsync;
        if (fight_screen::guest_active()) {
            display.borderless = false;
            display.vsync = false;
        }
        set_graphics_settings(display);
        set_renderer_preference(renderer);
        set_asynchronous_raster(true);
        std::optional<DiscordPresence> presence;
        if (!serving && !linked) {
            using PresenceGame = discord::Game;
            const auto presenceGame = gameMode == achievements::Game::budokai15 ? PresenceGame::budokai15
                                    : gameMode == achievements::Game::budokai1 ? PresenceGame::budokai1
                                    : gameMode == achievements::Game::budokai3 ? PresenceGame::budokai3
                                    : PresenceGame::budokai25;
            presence.emplace();
            presence->set_game(presenceGame);
            presence->update(game.starting);
            presence->enable(preferences.discordPresence);
            presence->watch_enabled([] { return launcher::read_settings(launcher::settings_path(), true).discordPresence; });
        }
        use_full_host_performance();
        std::cout << "[build] source_revision=" OPENKAI2_SOURCE_REVISION " renderer=" << renderer << " presentation=async" << std::endl;
        std::cout << "[" << game.tag << "] " << (original ? game.name + " original gameplay" : variant ? game.variantMode : game.mode) << " renderer=" << renderer << " size=" << display.width << 'x'
                  << display.height << " internal_scale=" << display.internalScale << " upscaler=" << display.upscaler << std::endl;
        DiscOptions options;
        options.expected_executable_sha256 = game.executableSha256;
        options.executable_name = game.executableName;
        options.game_name = game.name;
        size_t verified = 0;
        options.progress = [&verified](const std::string &message) {
            if (message.rfind("Verifying ", 0) == 0 && ++verified > 1 && verified % 128 != 0) return;
            std::cout << "[disc] " << message << std::endl;
        };
        const auto disc = prepare_disc(image, default_cache_directory(), options);
        std::cout << "[disc] Verified " << disc.files.size() << " files; ISO SHA-256: " << disc.image_sha256 << std::endl;
        PS2Runtime runtime;
        crypto::Seed seed{};
        crypto::from_hex(preferences.onlineKeys[*profile],seed.data(),seed.size());
        const auto key=crypto::public_key(seed);
        GameTrophies trophies(achievements::companion_path(crypto::to_hex(key.data(),key.size()),gameMode));
        trophies.game=gameMode;
        trophies.opponent=game.opponentHealth;
        trophies.battle = game.battleActive ? game.battleActive : [layout=game.highFrameRate](const uint8_t *memory) {
            return has_battle_task(memory,layout);
        };
        if (useRetro && !preferences.raToken.empty()) {
            retro::Session::Config config;
            config.user=preferences.raUser;
            config.token=preferences.raToken;
            config.hash=retro::disc_hash(image);
            config.hardcore=hardcore;
            config.cache=retro::cache_path(achievements::disc_number(gameMode));
            config.read=[&runtime](uint32_t address,uint8_t *buffer,uint32_t bytes) -> uint32_t {
                if (address<PS2_RAM_SIZE) {
                    const auto amount=std::min(bytes, uint32_t(PS2_RAM_SIZE-address));
                    std::memcpy(buffer,runtime.memory().getRDRAM()+address,amount);
                    return amount;
                }
                if (address>=0x02000000u && address<0x02004000u) {
                    const auto offset=address-0x02000000u, amount=std::min(bytes,0x4000u-offset);
                    if (const auto *scratch=ps2GetScratchpadHostPtr()) {
                        std::memcpy(buffer,scratch+offset,amount);
                        return amount;
                    }
                }
                return 0;
            };
            if (!config.hash.empty()) trophies.retro=std::make_unique<retro::Session>(std::move(config));
        }
        showFpsCounter = preferences.fpsCounter;
        if (variant && !original) gameOverlay = game.variantOverlay;
        if (!original && !hardcore && !serving) {
            stateFile = data_directory() / "states" / (game.tag + (variant ? "-variant" : "") + "-slot1.okstate");
            set_machine_state_identity(std::string(OPENKAI2_SOURCE_REVISION) + ":" + game.tag + (variant ? ":variant:" : ":") + disc.image_sha256);
            EeScheduler::setStatePointHook([](EeScheduler &scheduler) {
                if (!high_frame_rate_drawing()) machine_state_point(scheduler);
            });
            static const bool parts = (add_machine_state_part([](StateArchive &archive) {
                eeDisc.serializeState(archive);
                if (archive.loading()) reset_high_frame_rate();
            }), true);
            (void)parts;
            if (game.hostState) add_machine_state_part(game.hostState);
            if (variant && game.variantState) add_machine_state_part(game.variantState);
        }
        runtime.setDebugUiCallbacks([](PS2Runtime &, void *) {}, GameTrophies::render, nullptr, &trophies);
        if (serving || (linked && fight_screen::guest_active())) {
            SetConfigFlags(FLAG_WINDOW_HIDDEN);
            set_host_audio_muted(true);
            input::set_blocked(true);
        }
        if (serving || linked) serverWindow = game.serverWindow;
        if (!runtime.initialize(game.windowTitle.c_str()))
            throw std::runtime_error("Runtime initialization failed");
        set_machine_memory(runtime.memory().getRDRAM(), PS2_RAM_SIZE);
        if (!runtime.loadELF(disc.executable.string()))
            throw std::runtime_error("Cannot load the verified " + game.name + " executable");
        attach_game_guide(GetWindowHandle(),unsigned(gameMode));
        auto paths = PS2Runtime::getIoPaths();
        paths.cdImage = std::filesystem::absolute(image);
        if (recomplauncher_data()) {
            paths.mcRoot = memory_card_directory(disc);
            std::filesystem::create_directories(paths.mcRoot);
        }
        PS2Runtime::setIoPaths(paths);
        if (game.prepare) game.prepare(runtime);
        if (variant && !original && game.prepareVariant) game.prepareVariant(runtime);
        if (fightHost) {
            fightPresent = game.fightPresent;
            if (game.fightStart) game.fightStart(renderer, fpsLimit);
        }
        const char *discMode = std::getenv("OPENKAI2_DISC_TIMING");
        eeDisc.enable(!(discMode && std::string(discMode) == "instant") && preferences.ps2LoadTimes);
        bindDiscReads(runtime, game);
        if (!original && !hardcore && game.cpuDifficulty) {
            cpuDifficulty = game.cpuDifficulty;
            cpuLevel = std::min(preferences.cpuDifficulty, cpu::level_count - 1u);
            cpuDifficulty(cpuLevel);
            std::cout << "[cpu] difficulty=" << cpu::level_name(cpuLevel) << " (F6 changes it)" << std::endl;
        }
        if (!hardcore && game.randomizer && preferences.randomizer) {
            game.randomizer(true);
            takeNotice = game.takeNotice;
            std::cout << "[randomizer] on: " << game.randomizerModes << " fights use a random character" << std::endl;
        }
        if (!original && !hardcore && !serving && !fightHost) {
            const char *runAheadEnvironment = std::getenv("OPENKAI2_RUNAHEAD");
            configure_run_ahead(runAheadEnvironment && *runAheadEnvironment ? unsigned(std::strtoul(runAheadEnvironment, nullptr, 10))
                                                                             : preferences.runAhead);
            if (run_ahead_frames())
                std::cout << "[runahead] showing the game " << run_ahead_frames() << " frame(s) ahead to cut input lag" << std::endl;
        }
        install_high_frame_rate(runtime, std::move(game.highFrameRate),
                                original || hardcore || fightHost || run_ahead_frames() ? 1u : high_frame_rate_limit(preferences.highFrameRate, fpsLimit));
        std::cout << "[cdvd:timing] game reads " << (eeDisc.enabled() ? "take PS2 drive time (4x DVD CAV, 30/100 ms seeks)"
                                                                       : "are as fast as this PC allows") << std::endl;
        if (presence)
            presence->update(game.playing);
        std::thread([] {
            for (;;) {
                std::this_thread::sleep_for(std::chrono::seconds(10));
                std::cout << host_audio_report() << std::endl;
            }
        }).detach();
        runtime.run();
        if (stopFights.stop) std::exchange(stopFights.stop, {})();
        achievements::save_companion(trophies.file,trophies.tracker.progress());
        trophies.retro.reset();
        presence.reset();
        std::cout.flush();
        std::cerr.flush();
        std::_Exit(0);
    } catch (const std::exception &error) {
        std::cerr << "[" << game.tag << "] " << error.what() << std::endl;
    }
    std::cout.flush();
    std::cerr.flush();
    std::_Exit(1);
}

}
