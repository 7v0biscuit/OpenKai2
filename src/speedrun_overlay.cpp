// SPDX-License-Identifier: GPL-3.0-only
#include "cpu_difficulty.h"
#include "discord_presence.h"
#include "speedrun_overlay.h"
#include "fight_screen.h"
#include "speedrun_host.h"
#include "speedrun_items.h"
#include "speedrun_images.h"
#include <map>
#include <stdexcept>
#include "frame_presenter.h"
#include "graphics_settings.h"
#include "host_input.h"
#include "host_session.h"
#include "machine_state.h"
#include "netplay.h"
#include "name_style.h"
#include "render/gpu_backend.h"
#include "render/hd_textures.h"
#include "randomizer.h"
#include "fight_bridge.h"
#include "host_input.h"
#include <fstream>
#include <iterator>
#include <mutex>
#include <thread>
#include "ps2_runtime.h"
#include "instant_replay_banner.h"
#include "replay_camera.h"
#include "game_screenshot.h"
#include "clip_recorder.h"
#include <raylib.h>
#include "rlgl.h"
#include <algorithm>
#include <cctype>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <iostream>
#include <sstream>
#include <memory>
#include <set>
#include "achievements.h"
#include "retroachievements.h"
#ifdef _WIN32
#include "launcher/display_font.h"
#include <deque>
#endif

namespace openkai2::speedrun {
namespace {
std::atomic<bool> reset{false};
std::atomic<bool> to_menu{false};
std::mutex toastMutex;
std::string toastText;
double toastUntil = 0;

double seconds();

void toast(const std::string &text) {
    std::lock_guard lock(toastMutex);
    toastText = text;
    toastUntil = seconds() + 2.5;
}

void save_slot(unsigned slot) {
    openkai2::request_machine_save([slot](openkai2::MachineStateResult result) {
        if (!result.ok) {
            toast("Could not save state: " + result.message);
            return;
        }
        std::thread([slot, data = std::move(result.data)]() {
            try {
                const auto file = openkai2::machine_state_file(slot);
                std::filesystem::create_directories(file.parent_path());
                const auto wrapped = openkai2::wrap_machine_state(data);
                auto temporary = file;
                temporary += ".tmp";
                {
                    std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
                    out.write(reinterpret_cast<const char *>(wrapped.data()), std::streamsize(wrapped.size()));
                    if (!out)
                        throw std::runtime_error("cannot write the file");
                }
                std::filesystem::rename(temporary, file);
                toast("State saved to slot " + std::to_string(slot));
            } catch (const std::exception &error) {
                toast(std::string("Could not save state: ") + error.what());
            }
        }).detach();
    });
}

void load_slot(unsigned slot) {
    std::ifstream in(openkai2::machine_state_file(slot), std::ios::binary);
    if (!in) {
        toast("Slot " + std::to_string(slot) + " is empty");
        return;
    }
    const std::vector<uint8_t> file((std::istreambuf_iterator<char>(in)), {});
    std::vector<uint8_t> body;
    std::string problem;
    if (!openkai2::unwrap_machine_state(file, body, problem)) {
        toast("Cannot load slot " + std::to_string(slot) + ": " + problem);
        return;
    }
    openkai2::request_machine_load(std::move(body), [slot](openkai2::MachineStateResult result) {
        toast(result.ok ? "State loaded from slot " + std::to_string(slot) : "Could not load state: " + result.message);
    });
}

struct AutoLoad {
    std::atomic<int> state{0};
    unsigned tries = 0;
    uint64_t next = 120;
    std::atomic<bool> loaded{false};
};
AutoLoad &auto_load() {
    static AutoLoad value;
    return value;
}

void capture_frame(uint64_t fields) {
    static const char *request = std::getenv("OPENKAI2_CAPTURE_AFTER");
    static uint64_t base = 0;
    static bool done = false;
    if (!request || !*request || done || !auto_load().loaded)
        return;
    if (!base)
        base = fields;
    if (fields < base + std::strtoull(request, nullptr, 10))
        return;
    done = true;
    rlDrawRenderBatchActive();
    TakeScreenshot("capture.png");
    std::cout << "[capture] saved fields=" << fields - base << " size=" << GetScreenWidth() << 'x' << GetScreenHeight()
              << " render=" << GetRenderWidth() << 'x' << GetRenderHeight() << std::endl;
}

void load_on_start(unsigned slot, uint64_t fields) {
    auto &load = auto_load();
    if (load.state != 0 || fields < load.next || openkai2::machine_state_pending())
        return;
    std::ifstream in(openkai2::machine_state_file(slot), std::ios::binary);
    const std::vector<uint8_t> file((std::istreambuf_iterator<char>(in)), {});
    std::vector<uint8_t> body;
    std::string problem;
    if (!in.is_open() || !openkai2::unwrap_machine_state(file, body, problem)) {
        toast(in.is_open() ? "Cannot load slot " + std::to_string(slot) + ": " + problem : "Slot " + std::to_string(slot) + " is empty");
        load.state = 2;
        return;
    }
    load.state = 1;
    ++load.tries;
    load.next = fields + 60;
    openkai2::request_machine_load(std::move(body), [slot](openkai2::MachineStateResult result) {
        auto &load = auto_load();
        std::cout << "[state] start load slot " << slot << " try " << load.tries << (result.ok ? " ok" : " refused: " + result.message) << std::endl;
        if (result.ok)
            load.loaded = true;
        if (result.ok)
            toast("State loaded from slot " + std::to_string(slot));
        else if (load.tries >= 30)
            toast("Could not load state: " + result.message);
        load.state = result.ok || load.tries >= 30 ? 2 : 0;
    });
}

struct MenuState {
    enum class Return { idle, pending, done, failed };
    std::mutex mutex;
    std::vector<uint8_t> data;
    bool saving = false;
    std::atomic<Return> returned{Return::idle};
};
MenuState &menu_state() {
    static MenuState value;
    return value;
}

void capture_menu() {
    auto &menu = menu_state();
    {
        std::lock_guard lock(menu.mutex);
        if (menu.saving || !menu.data.empty())
            return;
        menu.saving = true;
    }
    openkai2::request_machine_save([](openkai2::MachineStateResult result) {
        auto &menu = menu_state();
        std::lock_guard lock(menu.mutex);
        menu.saving = false;
        if (result.ok)
            menu.data = std::move(result.data);
        if (result.ok)
            std::cout << "[speedrun] main menu saved for permadeath resets" << std::endl;
    }, openkai2::MachineStatePurpose::automatic_reset);
}

bool return_to_menu() {
    auto &menu = menu_state();
    std::vector<uint8_t> data;
    {
        std::lock_guard lock(menu.mutex);
        if (menu.data.empty())
            return false;
        data = menu.data;
    }
    menu.returned = MenuState::Return::pending;
    openkai2::request_machine_load(std::move(data), [](openkai2::MachineStateResult result) {
        menu_state().returned = result.ok ? MenuState::Return::done : MenuState::Return::failed;
        if (!result.ok)
            std::cout << "[speedrun] could not return to the main menu: " << result.message << std::endl;
    }, openkai2::MachineStatePurpose::automatic_reset);
    return true;
}

double seconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

std::string stamp() {
    const auto now = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    char text[32];
    std::strftime(text, sizeof text, "%Y-%m-%d %H:%M:%S", &local);
    return text;
}

std::string file_stamp() {
    auto text = stamp();
    for (auto &c : text)
        if (c == ' ' || c == ':')
            c = c == ' ' ? '_' : '-';
    return text;
}

std::string format_delta(double difference) {
    const char sign = difference < 0 ? '-' : '+';
    const double size = std::fabs(difference);
    char text[32];
    if (size < 60)
        std::snprintf(text, sizeof text, "%c%.2f", sign, std::floor(size * 100) / 100);
    else
        std::snprintf(text, sizeof text, "%c%s", sign, format_time(size, false).c_str());
    return text;
}

struct Overlay {
    OverlayOptions options;
    bool speedrun = false;
    Timer timer;
    SpeedCheck speed;
    std::unique_ptr<Watchdog> watchdog;
    std::unique_ptr<LiveSplit> livesplit;
    RunLog log;
    SplitBook book;
    std::vector<std::string> flags;
    std::set<std::string> seen;
    unsigned runs = 0;
    bool recorded = true, personal_best = false;
    unsigned run_losses = 0;
    double died_at = -1, game_time_sent = 0;
    double fps_window = 0;
    unsigned host_frames = 0, host_fps = 0;
    uint64_t counted_frame = 0;
    Font font{}, label_font{};
    bool hidden = false;
    bool skipping = false, state_main_menu = false;
    double skip_started = 0, last_press = 0;
    uint64_t last_fields = 0;
    bool own_font = false, own_label = false;
    std::filesystem::path careerFile;
    openkai2::achievements::CompanionProgress career;
    openkai2::achievements::DrillInput drillInput;
    double challengeAt = 0, playClock = 0, fightClock = 0, careerSaved = 0;
    void challenge(openkai2::achievements::Measure measure, unsigned amount, int64_t stamp) {
        for (const auto &done : openkai2::achievements::record(career, options.game, stamp, measure, amount))
            banners.push_back({done.daily ? "DAILY FIGHT" : done.monthly ? "MONTHLY CHALLENGE" : "WEEKLY CHALLENGE", done.challenge->title, done.challenge->description,
                               done.challenge->reward, false, -1});
    }
    std::unique_ptr<openkai2::achievements::Tracker> tracker;
    std::unique_ptr<openkai2::retro::Session> retro;
    uint64_t achievement_fields = 0;
    double presence_at = 0;
    bool paused_told = false;
    struct Banner {
        std::string heading, title, detail;
        unsigned points = 0;
        bool retro = false;
        double start = -1;
    };
    std::deque<Banner> banners;
    void update_presence(DiscordPresence &presence, PS2Runtime &runtime, double now,
                         const netplay::Status *status) {
        if (speedrun || now < presence_at || presence.status() != PresenceStatus::connected)
            return;
        presence_at = now + 0.75;
        using discord::Scene;
        if (status) {
            switch (status->phase) {
            case netplay::Phase::playing: presence.update(Scene::online_match); break;
            case netplay::Phase::ended: presence.update(Scene::online_finished); break;
            default: presence.update(Scene::online_connecting); break;
            }
        } else {
            const auto state = read_guest(runtime.memory().getRDRAM(), PS2_RAM_SIZE);
            presence.update(discord::offline_scene(state));
        }
    }
    void achievements(PS2Runtime &runtime, double now, uint64_t fields) {
        if (fields == achievement_fields || openkai2::instant_replay_playing())
            return;
        achievement_fields = fields;
        const auto state = read_guest(runtime.memory().getRDRAM(), PS2_RAM_SIZE);
        const bool fighting=state.battle && !state.battle_over;
        auto *online=openkai2::netplay::active();
        const bool watching=online && online->status().watching;
        if (watching) publish_game_scene(GetWindowHandle(), GameScene::playing);
        else if (online) publish_game_scene(GetWindowHandle(), fighting ? GameScene::online_battle : GameScene::versus);
        else if (speedrun) publish_game_scene(GetWindowHandle(), GameScene::speedrun);
        else if (fighting) publish_game_scene(GetWindowHandle(), GameScene::battle);
        else {
            const auto scene=discord::offline_scene(state);
            publish_game_scene(GetWindowHandle(), scene==discord::Scene::dragon_world ? GameScene::dragon_world :
                scene==discord::Scene::tournament ? GameScene::tournament :
                scene==discord::Scene::menus ? GameScene::menus : GameScene::playing);
        }
        if (tracker && !watching) {
            const auto oldWins=tracker->progress().wins, oldBattles=tracker->progress().battles;
            tracker->set_cpu(openkai2::cpu::active_level());
            auto unlockedNow = tracker->update(state, now, openkai2::netplay::active() != nullptr, int64_t(std::time(nullptr)));
            const bool ownList = options.game == openkai2::achievements::Game::budokai2;
            if (!ownList) unlockedNow.clear();
            namespace a=openkai2::achievements;
            const auto stamp=int64_t(std::time(nullptr));
            const auto week=a::circuit_week(stamp);
            const auto &drill=a::weekly_drill(options.game,week);
            const auto challengesBefore=std::make_pair(career.weekly.done,career.monthly.done);
            const double step=challengeAt>0 ? std::clamp(now-challengeAt,0.0,0.25) : 0.0;
            challengeAt=now;
            playClock+=step;
            if (playClock>=1.0) { const unsigned whole=unsigned(playClock);playClock-=whole;challenge(a::Measure::play_seconds,whole,stamp); }
            if (fighting) {
                fightClock+=step;
                if (fightClock>=1.0) { const unsigned whole=unsigned(fightClock);fightClock-=whole;challenge(a::Measure::battle_seconds,whole,stamp); }
            }
            bool changed=drillInput.sample(drill,fighting,openkai2::primary_pad_buttons.load(),now);
            if (changed) {
                const bool circuit=a::record_drill(career,options.game,week);
                if (circuit) banners.push_back({"WEEKLY CIRCUIT","Circuit complete",drill.label,drill.reward,false,-1});
                challenge(a::Measure::drills,1,stamp);
                if (circuit) challenge(a::Measure::circuits,1,stamp);
            }
            if (tracker->progress().battles>oldBattles) {career.xp+=10;changed=true;challenge(a::Measure::battles,1,stamp);}
            if (tracker->progress().wins>oldWins) {
                ++career.wins;career.xp+=25;changed=true;challenge(a::Measure::knockouts,1,stamp);
                if (week>=career.week && week%3==0 && options.randomizer && (week!=career.week || !career.special)) {
                    if (week!=career.week) career.weeklyCount=0;
                    career.week=week;career.special=true;career.xp+=100;
                    banners.push_back({"WEEKLY CHALLENGE","Wild card","Win with the randomizer enabled",100,false,-1});
                }
            }
            auto unlocked=unlockedNow;
            if (ownList)
                for (const auto *d:tracker->challenges(career.weekly_challenges,career.monthly_challenges,career.monthly_sweeps,stamp)) unlocked.push_back(d);
            if (challengesBefore!=std::make_pair(career.weekly.done,career.monthly.done)) changed=true;
            if (now-careerSaved>=10.0) changed=true;
            for (const auto *d:unlocked) career.xp+=d->points;
            if (changed || !unlocked.empty()) { a::save_companion(careerFile,career);careerSaved=now; }
            if (!unlocked.empty()) {
                for (const auto *definition : unlocked)
                    banners.push_back({"ACHIEVEMENT UNLOCKED", definition->title, definition->description, definition->points, false, -1});
                openkai2::achievements::save(openkai2::achievements::progress_path(), tracker->progress());
            }
        }
        if (retro) {
            retro->frame();
            for (auto &event : retro->take()) {
                using Kind = openkai2::retro::Event::Kind;
                if (event.kind == Kind::unlocked)
                    banners.push_back({options.ra_hardcore ? "RETROACHIEVEMENT UNLOCKED  HARDCORE" : "RETROACHIEVEMENT UNLOCKED", event.title, event.description, event.points, true, -1});
                else if (event.kind == Kind::completed)
                    banners.push_back({"SET MASTERED", event.title, "Every RetroAchievement in this set is earned.", 0, true, -1});
                else
                    toast(event.title);
            }
        }
    }
    void banner(double now) {
        while (!banners.empty() && banners.front().start >= 0 && now - banners.front().start > 5.2)
            banners.pop_front();
        if (banners.empty())
            return;
        auto &shown = banners.front();
        if (shown.start < 0)
            shown.start = now;
        const double age = now - shown.start;
        const double in = std::clamp(age / 0.35, 0.0, 1.0), out = std::clamp((5.2 - age) / 0.45, 0.0, 1.0);
        const double ease = 1.0 - std::pow(1.0 - in, 3.0), fade = std::min(1.0, out);
        const float s = std::max(0.75f, float(GetScreenHeight()) / 1080.0f);
        const float big = 24 * s, small = 15 * s, tiny = 13 * s;
        const std::string points = shown.points ? std::to_string(shown.points) + (shown.points == 1 ? " point" : " points") : std::string();
        const float width = std::max({label_width(shown.title, big) + (points.empty() ? 0.0f : label_width(points, small) + 28 * s),
                                      label_width(shown.detail, small), label_width(shown.heading, tiny)}) + 96 * s;
        const float height = 92 * s, x = (float(GetScreenWidth()) - width) / 2;
        const float y = float(-height + (height + 56 * s) * ease);
        const auto alpha = [&](int value) { return uint8_t(std::clamp(value * fade, 0.0, 255.0)); };
        const Color gold = shown.retro ? Color{120, 200, 255, alpha(255)} : Color{255, 204, 72, alpha(255)};
        DrawRectangleRounded({x - 3 * s, y - 3 * s, width + 6 * s, height + 6 * s}, 0.3f, 8, Color{gold.r, gold.g, gold.b, alpha(90)});
        DrawRectangleRounded({x, y, width, height}, 0.3f, 8, Color{14, 12, 26, alpha(232)});
        const float glint = float(std::fmod(age * 0.6, 1.4) - 0.2) * width;
        if (glint > 0 && glint < width)
            DrawRectangleGradientH(int(x + glint - 40 * s), int(y), int(80 * s), int(3 * s), Color{gold.r, gold.g, gold.b, 0}, Color{255, 255, 255, alpha(180)});
        DrawCircleV({x + 42 * s, y + height / 2}, 24 * s, Color{gold.r, gold.g, gold.b, alpha(60)});
        DrawCircleV({x + 42 * s, y + height / 2}, 17 * s, gold);
        DrawCircleV({x + 42 * s, y + height / 2}, 7 * s, Color{14, 12, 26, alpha(255)});
        const float left = x + 80 * s;
        label(shown.heading, left, y + 12 * s, tiny, Color{gold.r, gold.g, gold.b, alpha(235)});
        const float titled = label(shown.title, left, y + 30 * s, big, Color{250, 248, 240, alpha(255)});
        if (!points.empty())
            label(points, left + titled + 16 * s, y + 36 * s, small, Color{gold.r, gold.g, gold.b, alpha(235)});
        label(shown.detail, left, y + 62 * s, small, Color{210, 204, 220, alpha(230)});
    }
    struct ImageAsset {
        SplitImage image;
        Texture2D texture{};
        size_t frame = 0;
    };
    std::map<std::filesystem::path,ImageAsset> split_images;
    void load_split_images() {
        constexpr size_t cache_limit = 128u*1024u*1024u;
        size_t used = 0;
        for (const auto& path : options.split_images) {
            if (path.empty() || split_images.count(path)) continue;
            auto& asset=split_images[path];
            try {
                asset.image=load_split_image(path);
                size_t bytes=0;for(const auto& frame:asset.image.frames)bytes+=frame.rgba.size();
                if (bytes > cache_limit-used) throw std::runtime_error("Use fewer or smaller animated split images in this run.");
                used+=bytes;
                Image image{asset.image.frames.front().rgba.data(),int(asset.image.width),int(asset.image.height),1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
                asset.texture=LoadTextureFromImage(image);
                if(asset.texture.id)SetTextureFilter(asset.texture,TEXTURE_FILTER_BILINEAR);
            } catch(const std::exception& error) {
                asset.image={};
                std::cout<<"[speedrun:image] "<<path.filename().string()<<": "<<error.what()<<std::endl;
            }
        }
    }
    void draw_split_image(const std::filesystem::path& path,float x,float y,float size,double now) {
        const auto found=split_images.find(path);
        if(found==split_images.end() || !found->second.texture.id)return;
        auto& asset=found->second;
        const auto frame=asset.image.frame_at(uint64_t(std::max(0.0,now)*1000));
        if(frame!=asset.frame) {
            UpdateTexture(asset.texture,asset.image.frames[frame].rgba.data());asset.frame=frame;
        }
        const float scale=std::min(size/asset.image.width,size/asset.image.height);
        const float width=asset.image.width*scale,height=asset.image.height*scale;
        DrawTexturePro(asset.texture,{0,0,float(asset.texture.width),float(asset.texture.height)},
            {x+(size-width)/2,y+(size-height)/2,width,height},{0,0},0,WHITE);
    }

    void note(const std::string &line) {
        std::cout << "[speedrun] " << line << std::endl;
        log.write(stamp() + "  " + line);
    }
    void flag(const std::string &reason) {
        if (std::find(flags.begin(), flags.end(), reason) != flags.end())
            return;
        flags.push_back(reason);
        note("integrity: " + reason);
    }
    std::string times(double now, uint64_t fields) const {
        return "real " + format_time(timer.real(now), options.decimals) + "  ps2 " + format_time(timer.game(fields), options.decimals);
    }
    void save(bool finished, double real, const std::vector<Split> &wins) {
        if (recorded)
            return;
        recorded = true;
        Attempt attempt;
        attempt.date = stamp();
        attempt.finished = finished;
        attempt.real = real;
        for (const auto &win : wins)
            attempt.splits.push_back(win.real);
        personal_best = book.record(attempt);
        try {
            book.save(options.splits);
        } catch (const std::exception &error) {
            std::cout << "[speedrun] " << error.what() << std::endl;
        }
        if (personal_best)
            note("personal best " + format_time(real, options.decimals));
    }

    void update(PS2Runtime &runtime, double now, uint64_t fields) {
        const auto state = read_guest(runtime.memory().getRDRAM(), PS2_RAM_SIZE);
        state_main_menu = state.main_menu;
        if (skipping)
            skip_to_menu(state, now);
        for (const auto &name : state.tasks)
            if (seen.size() < 4096 && seen.insert(name).second)
                std::cout << "[speedrun:task] " << name << std::endl;
        const auto previous_wins = timer.wins();
        const double previous_real = timer.real(now);
        auto events = timer.update(state, now, fields);
        if (tournament(options.category)) {
            const auto event = IsKeyPressed(KEY_F9) ? timer.start(now, fields)
                             : IsKeyPressed(KEY_F11) ? timer.finish(now, fields)
                             : IsKeyPressed(KEY_F10) ? timer.split(now, fields) : Event::none;
            if (event != Event::none)
                events.push_back(event);
        }
        for (const auto event : events) {
            switch (event) {
            case Event::started:
            case Event::restarted:
                save(false, previous_real, previous_wins);
                ++runs;
                recorded = false;
                personal_best = false;
                run_losses = 0;
                died_at = -1;
                note("run " + std::to_string(runs) + " started (" + category_name(options.category) +
                     (options.cpu ? ", CPU Z" + std::to_string(options.cpu) : std::string()) +
                     (options.permadeath ? ", permadeath" : "") + ")");
                if (livesplit) {
                    livesplit->send("reset");
                    livesplit->send("starttimer");
                    livesplit->send("initgametime");
                    livesplit->send("pausegametime");
                }
                break;
            case Event::battle_won:
                note("battle " + std::to_string(timer.wins().size()) + " won  real " +
                     format_time(timer.wins().back().real, options.decimals) + "  ps2 " + format_time(timer.wins().back().game, options.decimals));
                break;
            case Event::finished: {
                const auto result = timer.result();
                note("run " + std::to_string(runs) + " finished  real " + format_time(result.real, options.decimals) + "  ps2 " +
                     format_time(result.game, options.decimals) + "  battles " + std::to_string(timer.wins().size()) +
                     (flags.empty() ? "  verified" : "  flagged"));
                save(true, result.real, timer.wins());
                if (tracker) {
                    openkai2::achievements::Run run;
                    run.category = options.category;
                    run.permadeath = options.permadeath;
                    run.cpu = options.cpu;
                    run.verified = flags.empty();
                    run.personal_best = personal_best;
                    run.losses = run_losses;
                    const auto week=openkai2::achievements::circuit_week(std::time(nullptr));
                    if (week>=career.week && (week!=career.week || !career.special) && run.verified &&
                        ((week%3==1 && run.permadeath) || (week%3==2 && !run.losses))) {
                        if (week!=career.week) career.weeklyCount=0;
                        career.week=week;career.special=true;career.xp+=175;
                        banners.push_back({"WEEKLY CHALLENGE","Clear run","Verified run challenge complete",175,false,-1});
                    }
                    const auto unlocked = tracker->finished(run, int64_t(std::time(nullptr)));
                    for (const auto *d:unlocked) career.xp+=d->points;
                    openkai2::achievements::save_companion(careerFile,career);
                    for (const auto *definition : unlocked)
                        banners.push_back({"ACHIEVEMENT UNLOCKED", definition->title, definition->description, definition->points, false, -1});
                    if (!unlocked.empty())
                        openkai2::achievements::save(openkai2::achievements::progress_path(), tracker->progress());
                }
                if (livesplit) {
                    livesplit->send("setgametime " + format_time(result.game, options.decimals));
                    livesplit->send("split");
                }
                break;
            }
            case Event::battle_lost:
            case Event::died:
                ++run_losses;
                note(std::string(event == Event::died ? "game over" : "fight lost (" + timer.last_loss() + ")") + " at " +
                     times(now, fields));
                if (event == Event::died && tournament(options.category)) {
                    save(false, previous_real, previous_wins);
                    if (livesplit)
                        livesplit->send("reset");
                }
                if (options.permadeath && died_at < 0) {
                    died_at = now;
                    save(false, timer.real(now), timer.wins());
                    if (livesplit)
                        livesplit->send("reset");
                }
                break;
            default:
                break;
            }
        }
        if (speed.sample(now, fields))
            flag("the game ran faster than a PS2 (" + std::to_string(int(speed.rate() + 0.5)) + " fields a second)");
        if (watchdog)
            for (const auto &reason : watchdog->flags())
                flag(reason);
        if (timer.phase() == Phase::running && livesplit && now - game_time_sent >= 0.25) {
            game_time_sent = now;
            livesplit->send("setgametime " + format_time(timer.game(fields), options.decimals));
        }
        if (IsKeyPressed(KEY_F8) && !reset) {
            note("reset by player at " + times(now, fields));
            if (timer.phase() == Phase::running)
                save(false, timer.real(now), timer.wins());
            reset = true;
        }
        if (options.permadeath && state_main_menu && !openkai2::machine_state_pending())
            capture_menu();
        const auto returned = menu_state().returned.load();
        if (returned == MenuState::Return::done) {
            menu_state().returned = MenuState::Return::idle;
            died_at = -1;
            timer.reset();
            recorded = true;
        } else if (returned == MenuState::Return::failed) {
            menu_state().returned = MenuState::Return::idle;
            to_menu = true;
            reset = true;
        }
        if (died_at >= 0 && now - died_at > 4.0 && !reset && !openkai2::machine_state_pending() &&
            menu_state().returned.load() == MenuState::Return::idle) {
            note("permadeath: run over, back to the main menu");
            if (!return_to_menu()) {
                to_menu = true;
                reset = true;
            }
        }
        if (reset)
            runtime.requestStop();
    }

    void skip_to_menu(const GuestState &state, double now) {
        if (skip_started == 0)
            skip_started = now;
        if (state.main_menu || now - skip_started > 240.0) {
            skipping = false;
            note(state.main_menu ? "back at the main menu" : "stopped returning to the main menu");
            return;
        }
        if (now - last_press < 0.45)
            return;
        last_press = now;
        const bool title = !state.title_menu &&
                           (state.press_start ||
                            std::find(state.tasks.begin(), state.tasks.end(), "# OPENING #") != state.tasks.end() ||
                            std::find(state.tasks.begin(), state.tasks.end(), "LOGO") != state.tasks.end());
        auto packet = LatchedPadState::neutral();
        const uint16_t buttons = uint16_t(~(title ? 0x0008u : 0x4000u));
        packet[2] = uint8_t(buttons);
        packet[3] = uint8_t(buttons >> 8);
        publish_host_input(0, packet);
    }

    void notice(const std::string &message) {
        const float s = std::max(0.75f, float(GetScreenHeight()) / 1080.0f), size = 18 * s;
        const float width = label_width(message, size), x = (float(GetScreenWidth()) - width) / 2 - 12 * s;
        const float y = float(GetScreenHeight()) - 70 * s;
        DrawRectangleRounded({x, y, width + 24 * s, size + 12 * s}, 0.3f, 6, Color{10, 12, 18, 170});
        label(message, x + 12 * s, y + 6 * s, size, Color{245, 245, 240, 235});
    }

    void online(const openkai2::netplay::Status &status) {
        namespace net = openkai2::netplay;
        std::string before, name, after;
        Color color{245, 245, 240, 235};
        if (status.phase == net::Phase::playing && status.watching) {
            before = "Watching  " + status.opponent + "   " + std::to_string(status.ping_ms) + " ms";
            if (status.waiting)
                after = "   waiting for the match";
        } else if (status.phase == net::Phase::playing) {
            before = "Online  vs ";
            name = status.opponent;
            after = "   " + std::to_string(status.ping_ms) + " ms   delay " + std::to_string(status.delay);
            if (status.rollback_frames)
                after += "   rollback " + std::to_string(status.rollback_frames);
            if (status.spectators)
                after += "   " + std::to_string(status.spectators) + " watching";
            if (status.waiting)
                after += "   waiting for " + status.opponent;
        } else {
            before = status.message;
        }
        if (status.desynced) {
            after += "   out of sync";
            color = Color{255, 120, 110, 240};
        }
        if (before.empty() && name.empty() && after.empty())
            return;
        const float s = std::max(0.75f, float(GetScreenHeight()) / 1080.0f), size = 16 * s;
        const std::string whole = before + name + after;
        const float width = label_width(whole, size), x = (float(GetScreenWidth()) - width) / 2 - 10 * s;
        const float y = 14 * s;
        DrawRectangleRounded({x, y, width + 20 * s, size + 10 * s}, 0.35f, 6, Color{10, 12, 18, 160});
        label(before, x + 10 * s, y + 5 * s, size, color);
        styled_name(name, status.opponent_color, status.opponent_effect, x + 10 * s + label_width(before, size), y + 5 * s, size, color);
        label(after, x + 10 * s + label_width(before + name, size), y + 5 * s, size, color);
    }

    void styled_name(const std::string &name, uint32_t stored, unsigned effect, float x, float y, float size, Color base) {
        namespace style = openkai2::name_style;
        if (name.empty())
            return;
        std::vector<size_t> starts;
        for (size_t i = 0; i < name.size(); ++i)
            if ((static_cast<unsigned char>(name[i]) & 0xc0u) != 0x80u)
                starts.push_back(i);
        const auto tag = openkai2::identity::claimed_tag(name);
        size_t tag_end = 0;
        if (tag && name.front() == '[') {
            const std::string text = openkai2::identity::tag_label(*tag);
            if (name.size() >= text.size() && std::equal(text.begin(), text.end(), name.begin(), [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); }))
                tag_end = text.size();
        }
        if (!effect && !tag_end && !(stored >> 24u)) {
            label(name, x, y, size, base);
            return;
        }
        const double ms = GetTime() * 1000.0;
        const style::Rgb backdrop{10, 12, 18}, ink{base.r, base.g, base.b};
        size_t tag_letters = 0, name_letters = 0;
        for (const size_t start : starts)
            (start < tag_end ? tag_letters : name_letters)++;
        for (size_t letter = 0; letter < starts.size(); ++letter) {
            const size_t start = starts[letter], end = letter + 1 < starts.size() ? starts[letter + 1] : name.size();
            style::Rgb tone = ink;
            if (start < tag_end)
                tone = style::tag_color(*tag, letter, tag_letters, ms);
            else if (effect)
                tone = style::effect_color(effect, letter, starts.size(), ms, ink);
            else if (stored >> 24u)
                tone = style::plain_color(stored, letter - tag_letters, name_letters);
            tone = style::readable(tone, backdrop, style::Rgb{245, 245, 240});
            const float lift = effect && start >= tag_end ? float(style::effect_lift(effect, letter, ms)) * s_scale(size) : 0.0f;
            label(name.substr(start, end - start), x + label_width(name.substr(0, start), size), y + lift, size,
                  Color{uint8_t(tone.r), uint8_t(tone.g), uint8_t(tone.b), base.a});
        }
    }
    static float s_scale(float size) { return size / 16.0f; }

    void count(double now) {
        const uint64_t frame = openkai2::fight_screen::host_showing() ? openkai2::fight_screen::host_frames() : openkai2::latest_presented_frame();
        if (frame != counted_frame) {
            counted_frame = frame;
            ++host_frames;
        }
        if (fps_window == 0)
            fps_window = now;
        if (now - fps_window >= 0.5) {
            host_fps = unsigned(host_frames / (now - fps_window) + 0.5);
            host_frames = 0;
            fps_window = now;
        }
    }

    void load_font() {
        std::set<int> glyphs;
        for(int code=32;code<127;++code)glyphs.insert(code);
        auto collect=[&](const std::string& value) {
            int count=0;auto points=LoadCodepoints(value.c_str(),&count);
            if(points) {for(int i=0;i<count;++i)glyphs.insert(points[i]);UnloadCodepoints(points);}
        };
        collect(options.title);for(const auto& name:options.split_names)collect(name);
        std::vector<int> codepoints(glyphs.begin(),glyphs.end());
#ifdef _WIN32
        font=LoadFontFromMemory(".ttf",launcher::ui_font,int(launcher::ui_font_size),72,codepoints.data(),int(codepoints.size()));
#endif
        if(!font.texture.id)
            if (const char* windows=std::getenv("WINDIR"))
                for (const char* name : {"seguisb.ttf","segoeuib.ttf","segoeui.ttf","tahomabd.ttf","arialbd.ttf"}) {
                    const std::string path=std::string(windows)+"\\Fonts\\"+name;
                    if(FileExists(path.c_str())) {font=LoadFontEx(path.c_str(),72,codepoints.data(),int(codepoints.size()));break;}
                }
        own_font=own_label=font.texture.id!=0;
        if(own_font)SetTextureFilter(font.texture,TEXTURE_FILTER_BILINEAR);
        else font=GetFontDefault();
        label_font=font;
    }

    float draw_text(const Font &face, bool smooth, const std::string &value, float x, float y, float size,
                    Color color) const {
        if (!smooth)
            size = std::max(10.0f, std::round(size / 10.0f) * 10.0f);
        const float spacing = smooth ? 0.0f : size / 10.0f;
        const Vector2 at{std::round(x), std::round(y)};
        DrawTextEx(face, value.c_str(), {at.x + 1.0f, at.y + 1.0f}, size, spacing,
                   Color{0, 0, 0, uint8_t(color.a * 0.7f)});
        DrawTextEx(face, value.c_str(), at, size, spacing, color);
        return MeasureTextEx(face, value.c_str(), size, spacing).x;
    }
    float text(const std::string &value, float x, float y, float size, Color color) const {
        return draw_text(font, own_font, value, x, y, size, color);
    }
    float label(const std::string &value, float x, float y, float size, Color color) const {
        return draw_text(label_font, own_label, value, x, y, size, color);
    }
    float text_width(const std::string &value, float size) const {
        return MeasureTextEx(font, value.c_str(), size, own_font ? 0.0f : size / 10.0f).x;
    }
    float label_width(const std::string &value, float size) const {
        if (!own_label)
            size = std::max(10.0f, std::round(size / 10.0f) * 10.0f);
        return MeasureTextEx(label_font, value.c_str(), size, own_label ? 0.0f : size / 10.0f).x;
    }

    struct Row {
        std::string left, middle, right;
        Color left_color{}, middle_color{}, right_color{};
        float size = 14;
        bool timer = false, highlight = false, rule = false;
        std::filesystem::path image;
    };

    void draw(double now) {
        if (IsKeyPressed(KEY_F7))
            hidden = !hidden;
        if (hidden && !speedrun)
            return;
        const float scale_choice[] = {0.85f, 1.0f, 1.25f, 1.5f};
        float s = std::max(0.75f, float(GetScreenHeight()) / 1080.0f) * scale_choice[std::min(options.size, 3u)];
        const auto pick = [&](unsigned role, unsigned char alpha) {
            const auto &c = options.colors[role];
            return Color{c[0], c[1], c[2], alpha};
        };
        const Color white = pick(0, 235), dim = pick(0, 110), grey = pick(0, 190), faint = pick(0, 120),
                    ahead = pick(1, 240), behind = pick(2, 240), gold = pick(3, 245);
        const unsigned corner = std::min(options.corner, 3u);
        if (options.fps_counter && !hidden) {
            const std::string value = std::to_string(host_fps) + " FPS";
            const float size = 20 * s, width = label_width(value, size), padX = 9 * s, padY = 4 * s;
            const bool left = speedrun && corner % 2 == 1;
            const float x = left ? 14 * s : float(GetScreenWidth()) - width - 14 * s - padX * 2, y = 10 * s;
            DrawRectangleRounded({x, y, width + padX * 2, size + padY * 2}, 0.35f, 6, Color{10, 12, 18, 150});
            label(value, x + padX, y + padY, size, Color{245, 245, 240, 230});
        }
        if (died_at >= 0 && speedrun) {
            const std::string value = "GAME OVER   permadeath";
            const float size = 46 * s, width = label_width(value, size);
            const float x = (float(GetScreenWidth()) - width) / 2, y = float(GetScreenHeight()) * 0.42f;
            DrawRectangleRounded({x - 24 * s, y - 14 * s, width + 48 * s, size + 28 * s}, 0.25f, 6, Color{10, 12, 18, 200});
            label(value, x, y, size, Color{232, 102, 88, 245});
        }
        if (skipping) {
            const std::string value = "Returning to the main menu";
            const float size = 18 * s, width = label_width(value, size);
            label(value, (float(GetScreenWidth()) - width) / 2, float(GetScreenHeight()) - 60 * s, size, grey);
        }
        if (!speedrun)
            return;
        const unsigned visible = hidden ? overlay_required : options.items | overlay_required;
        const auto shows = [&](OverlayItem item) { return (visible & overlay_bit(item)) != 0; };
        const auto phase = timer.phase();
        const auto view = make_view(timer, book, now, shows(show_splits) ? options.split_rows : 0);
        const auto short_time = [&](double value) {
            char text[32];
            if (value < 60) {
                const double scale = std::pow(10.0, double(options.decimals));
                std::snprintf(text, sizeof text, "%.*f", int(options.decimals), std::floor(std::max(0.0, value) * scale) / scale);
                return std::string(text);
            }
            return format_time(value, options.decimals);
        };
        const auto tone = [&](double difference, bool best_segment) {
            return best_segment ? gold : difference < 0 ? ahead : behind;
        };

        std::vector<Row> rows;
        if (!options.title.empty()) {
            Row row;
            row.left = options.title;
            row.left_color = white;
            row.size = 17;
            rows.push_back(row);
        }
        if (shows(show_status)) {
            Row row;
            row.left = category_label(options.category, options.cpu, options.randomizer) + (options.permadeath ? "   Permadeath" : "");
            if (!options.permadeath && timer.losses())
                row.left += "   Lost " + std::to_string(timer.losses());
            row.left_color = grey;
            row.right = died_at >= 0 ? "Run over" : flags.empty() ? "Verified" : "Flagged";
            row.right_color = died_at >= 0 || !flags.empty() ? behind : ahead;
            row.size = 12;
            rows.push_back(row);
        }
        if (!view.rows.empty()) {
            if (!rows.empty())
                rows.push_back(Row{{}, {}, {}, {}, {}, {}, 6, false, false, true});
            for (const auto &split : view.rows) {
                Row row;
                row.left = split.name;
                if (split.index < options.split_names.size() && !options.split_names[split.index].empty())
                    row.left = options.split_names[split.index];
                if (split.index < options.split_images.size()) row.image=options.split_images[split.index];
                row.left_color = split.done || split.current ? white : grey;
                if (split.has_delta) {
                    row.middle = format_delta(split.delta);
                    row.middle_color = split.done ? tone(split.delta, split.gold) : behind;
                }
                row.right = split.has_time ? format_time(split.time, options.decimals) : "-";
                row.right_color = split.done ? white : faint;
                row.highlight = split.current;
                row.size = 14;
                rows.push_back(row);
            }
        }
        if (shows(show_timer)) {
            Row row;
            row.timer = true;
            row.right = format_time(view.timer, options.decimals);
            row.right_color = phase == Phase::waiting ? dim
                              : phase == Phase::finished && personal_best ? gold
                              : view.pace < 0 ? ahead
                              : view.pace > 0 ? behind
                                              : white;
            row.size = 40;
            if (phase == Phase::waiting) {
                row.left = tournament(options.category) ? "Enter the World Tournament" : "Start Dragon World";
                row.left_color = faint;
            }
            rows.push_back(row);
        }
        auto info = [&](const char *name, const std::string &value, Color color) {
            Row row;
            row.left = name;
            row.left_color = grey;
            row.right = value;
            row.right_color = color;
            row.size = 13;
            rows.push_back(row);
        };
        if (shows(show_segment) && phase == Phase::running)
            info("Segment", short_time(view.segment), white);
        if (shows(show_previous))
            info("Previous segment", view.has_previous ? format_delta(view.previous) : "-",
                 view.has_previous ? tone(view.previous, false) : faint);
        if (shows(show_time_save))
            info("Possible time save", view.has_time_save ? short_time(view.time_save) : "-", view.has_time_save ? white : faint);
        if (shows(show_best_possible))
            info("Best possible time", view.has_best_possible ? format_time(view.best_possible, options.decimals) : "-",
                 view.has_best_possible ? white : faint);
        if (shows(show_sum_of_best))
            info("Sum of best", view.has_sum_of_best ? format_time(view.sum_of_best, options.decimals) : "-",
                 view.has_sum_of_best ? white : faint);
        if (shows(show_personal_best))
            info("Personal best", book.has_best() ? format_time(book.best_time(), options.decimals) : "-",
                 book.has_best() ? white : faint);
        if (shows(show_ps2_time))
            info("PS2 time", format_time(timer.game(last_fields), options.decimals), white);
        if (shows(show_attempts))
            info("Attempts", std::to_string(view.attempt) + "  (" + std::to_string(view.finished) + " finished)", white);
        if (rows.empty())
            return;

        const float edge[] = {4.0f, 14.0f, 40.0f};
        float height_units=22;
        for(const auto& row:rows)height_units+=row.rule?row.size:row.timer?row.size*1.1f:row.size*1.6f;
        s=std::min(s,float(GetScreenHeight())/(height_units+2*edge[std::min(options.margin,2u)]));
        const float pad = 11 * s, gap = 14 * s;
        float column = 0;
        for (const auto &row : rows)
            if (!row.middle.empty() || (!row.rule && !row.timer && !row.right.empty() && row.size == 14))
                column = std::max(column, label_width(row.right, row.size * s));
        float width = 210 * s;
        for (const auto &row : rows) {
            if (row.rule)
                continue;
            const float size = row.size * s;
            float need = row.left.empty() ? 0 : label_width(row.left, row.timer ? 12 * s : size) + gap;
            if(!row.image.empty())need+=24*s;
            if (row.timer)
                need += text_width(row.right, size);
            else if (!row.middle.empty() || row.size == 14)
                need += label_width(row.middle, size) + gap + column;
            else
                need += label_width(row.right, size);
            width = std::max(width, need + pad * 2);
        }
        const float margin = edge[std::min(options.margin,2u)]*s;
        width = std::min(std::ceil(width),std::max(1.0f,float(GetScreenWidth())-margin*2));
        float height = pad * 2;
        for (const auto &row : rows)
            height += row.rule ? row.size * s : row.timer ? row.size * s * 1.1f : row.size * s * 1.6f;
        const float x = corner % 2 == 0 ? margin : float(GetScreenWidth()) - width - margin;
        float y = corner < 2 ? margin : float(GetScreenHeight()) - height - margin;
        const unsigned char shade[] = {0, 105, 180, 55, 235};
        if (const auto alpha = shade[std::min(options.background, 4u)])
            DrawRectangleRounded({x, y, width, height}, options.shape ? 0.0f : 0.06f, 6, Color{10, 12, 18, alpha});
        y += pad;
        const float left = x + pad, right = x + width - pad;
        const auto fit = [&](std::string value,float available,float size) {
            if(label_width(value,size)<=available)return value;
            while(!value.empty() && label_width(value+"...",size)>available) {
                size_t at=value.size()-1;
                while(at && (static_cast<unsigned char>(value[at])&0xC0)==0x80)--at;
                value.resize(at);
            }
            return label_width("...",size)<=available ? value+"..." : std::string();
        };
        for (const auto &row : rows) {
            const float size = row.size * s;
            if (row.rule) {
                DrawRectangle(int(left), int(y + size / 2), int(right - left), std::max(1, int(s)),
                              Color{255, 255, 255, 28});
                y += size;
                continue;
            }
            const float line = row.timer ? size * 1.1f : size * 1.6f, top = y + (line - size) / 2;
            if (row.highlight)
                DrawRectangleRounded({x + 3 * s, y, width - 6 * s, line}, 0.3f, 4, Color{255, 255, 255, 24});
            if (row.timer) {
                if (!row.left.empty())
                    label(fit(row.left,std::max(0.0f,right-left-text_width(row.right,size)-gap),12*s), left, y + line - 17 * s, 12 * s, row.left_color);
                text(row.right, right - text_width(row.right, size), top, size, row.right_color);
            } else {
                float name_left=left;
                if(!row.image.empty()) {
                    draw_split_image(row.image,left,y+(line-18*s)/2,18*s,now);name_left+=24*s;
                }
                const float occupied=row.middle.empty() ? label_width(row.right,size)+gap :
                    column+gap*2+label_width(row.middle,size);
                if (!row.left.empty())
                    label(fit(row.left,std::max(0.0f,right-name_left-occupied),size), name_left, top, size, row.left_color);
                if (!row.right.empty())
                    label(row.right, right - label_width(row.right, size), top, size, row.right_color);
                if (!row.middle.empty())
                    label(row.middle, right - column - gap - label_width(row.middle, size), top, size, row.middle_color);
            }
            y += line;
        }
    }
};

std::unique_ptr<Overlay> overlay;

void start(PS2Runtime &, void *) {
    if (overlay) {
        overlay->load_font();
        if (overlay->speedrun) overlay->load_split_images();
    }
}

void report_gpu_waits(double now) {
    static double last = 0;
    static std::vector<std::array<uint64_t, 3>> previous;
    if (last == 0) {
        last = now;
        return;
    }
    if (now - last < 30)
        return;
    last = now;
    const auto current = gpu_wait_counts();
    std::ostringstream line;
    line << "[renderer:wait:sample] seconds=30";
    bool any = false;
    for (const auto &wait : current) {
        uint64_t waits = wait[1], micros = wait[2];
        for (const auto &old : previous)
            if (old[0] == wait[0]) {
                waits -= old[1];
                micros -= old[2];
            }
        if (!waits)
            continue;
        any = true;
        line << ' ' << gpu_wait_name(unsigned(wait[0])) << '=' << waits << '/' << micros / 1000 << "ms";
    }
    previous = current;
    if (any)
        std::cout << line.str() << std::endl;
}

std::atomic<uint8_t *> guest_memory{nullptr};

void draw(PS2Runtime &runtime, void *user) {
    fight_bridge::active().present();
    if (IsKeyPressed(KEY_F12))
        openkai2::take_game_screenshot([](std::string text) { toast(text); });
    openkai2::clip::frame(runtime.memory().gs().vsyncTick.load(std::memory_order_acquire), [](std::string text) { toast(text); });
    if (!overlay)
        return;
    const double now = seconds();
    report_gpu_waits(now);
    const uint64_t fields = runtime.memory().gs().vsyncTick.load(std::memory_order_acquire);
    guest_memory.store(runtime.memory().getRDRAM(), std::memory_order_release);
    overlay->achievements(runtime, now, fields);
    if (overlay->options.achievements_paused && !overlay->paused_told && fields > 120) {
        overlay->paused_told = true;
        toast("Achievements are paused: Unlock all changed this memory card");
    }
    if (overlay->speedrun)
        overlay->update(runtime, now, fields);
    overlay->last_fields = fields;
    auto *session = openkai2::netplay::active();
    const bool otherGame = openkai2::fight_screen::host_showing();
    openkai2::enable_instant_replay(!session && !overlay->speedrun && !overlay->options.ra_hardcore && !otherGame);
    if (const auto notice = openkai2::fight_screen::host_take_notice(); !notice.empty()) toast(notice);
    if (otherGame) {
    } else if (IsKeyPressed(KEY_F3)) {
        if (session)
            toast("Instant replay is off in online play");
        else if (overlay->options.ra_hardcore)
            toast("Instant replay is off in RetroAchievements hardcore mode");
        else if (overlay->speedrun)
            toast("Instant replay is off during speedruns");
        else
            openkai2::request_instant_replay([](std::string text) { toast(text); });
    }
    if (!otherGame && IsKeyPressed(KEY_F1) && openkai2::instant_replay_playing())
        openkai2::toggle_instant_replay_slow_motion();
    if (!otherGame && IsKeyPressed(KEY_F2)) {
        if (session)
            toast("Clips are off in online play");
        else if (overlay->options.ra_hardcore)
            toast("Clips are off in RetroAchievements hardcore mode");
        else if (overlay->speedrun)
            toast("Clips are off during speedruns");
        else
            openkai2::clip::request();
    }
    openkai2::update_replay_camera();
    openkai2::draw_instant_replay_banner(openkai2::clip::recording());
    if (otherGame) {
    } else if (openkai2::instant_replay_playing() && (IsKeyPressed(KEY_F5) || IsKeyPressed(KEY_F9)))
        toast("Save states wait until the replay ends");
    else if (session && (IsKeyPressed(KEY_F5) || IsKeyPressed(KEY_F9)))
        toast("Save states are off in online play");
    else if (overlay->options.ra_hardcore && (IsKeyPressed(KEY_F5) || IsKeyPressed(KEY_F9)))
        toast("Save states are off in RetroAchievements hardcore mode");
    else if (overlay->speedrun && (IsKeyPressed(KEY_F5) ||
             (IsKeyPressed(KEY_F9) && !tournament(overlay->options.category))))
        toast("Manual save and load are disabled during speedruns");
    else if (!overlay->speedrun && !openkai2::machine_state_pending()) {
        if (IsKeyPressed(KEY_F5))
            save_slot(1);
        else if (IsKeyPressed(KEY_F9))
            load_slot(1);
    }
    if (overlay->options.load_state && !overlay->speedrun && !session)
        load_on_start(overlay->options.load_state, fields);
    if (openkai2::widescreen_hud_sprites() && openkai2::cpu::in_battle(runtime.memory().getRDRAM(), PS2_RAM_SIZE))
        openkai2::note_widescreen_hud_scene();
    capture_frame(fields);
    if (otherGame) {
    } else if (overlay->options.ra_hardcore && IsKeyPressed(KEY_F6))
        toast("CPU difficulty is locked in RetroAchievements hardcore mode");
    else if (!overlay->speedrun && !session && IsKeyPressed(KEY_F6)) {
        unsigned level = 0;
        if (openkai2::cpu::cycle(level))
            toast(std::string("CPU difficulty: ") + openkai2::cpu::level_name(level));
    }
    if (auto &random = openkai2::randomizer::active(); random.enabled() && !openkai2::instant_replay_playing()) {
        random.observe(openkai2::randomizer::mode_from_tasks(runtime.memory().getRDRAM(), PS2_RAM_SIZE, random.mode()));
        static uint64_t announced = 0;
        if (random.changes() != announced) {
            announced = random.changes();
            toast(std::string("Randomizer: you are ") + openkai2::randomizer::display_name(random.last()));
        }
    }
    if (!otherGame && IsKeyPressed(KEY_F4)) {
        auto &textures = openkai2::hd::library();
        if (!textures.replacing())
            toast("HD textures are off. Choose them in Settings, with internal resolution 2x or higher");
        else {
            openkai2::hd::set_shown(!openkai2::hd::shown());
            const auto counts = textures.counts();
            toast(openkai2::hd::shown()
                      ? "HD textures on: " + std::to_string(counts.packed) + " from packs, " + std::to_string(counts.upscaled) + " upscaled"
                      : std::string("HD textures off (original textures). F4 turns them back on"));
        }
    }
    if (overlay->options.fps_counter)
        overlay->count(now);
    overlay->draw(now);
    std::string message;
    {
        std::lock_guard lock(toastMutex);
        if (now < toastUntil)
            message = toastText;
    }
    if (!message.empty())
        overlay->notice(message);
    auto &presence = *static_cast<DiscordPresence *>(user);
    if (session) {
        const auto status = session->status();
        overlay->online(status);
        overlay->update_presence(presence, runtime, now, &status);
    } else {
        overlay->update_presence(presence, runtime, now, nullptr);
    }
    overlay->banner(now);
}

void shutdown(PS2Runtime &, void *) {
    if (!overlay)
        return;
    overlay->retro.reset();
    if (overlay->speedrun) {
        const double now = seconds();
        if (overlay->timer.phase() == Phase::running) {
            overlay->note("session ended during run " + std::to_string(overlay->runs));
            overlay->save(false, overlay->timer.real(now), overlay->timer.wins());
        }
        overlay->note("session closed");
    }
    for(auto& [path,asset]:overlay->split_images)if(asset.texture.id)UnloadTexture(asset.texture);
    overlay->split_images.clear();
    if (overlay->own_font)
        UnloadFont(overlay->font);
    overlay->own_font = overlay->own_label = false;
}
}

void install_overlay(PS2Runtime &runtime, OverlayOptions options, DiscordPresence &presence) {
    reset = false;
    to_menu = false;
    {
        auto &menu = menu_state();
        std::lock_guard lock(menu.mutex);
        menu.data.clear();
        menu.saving = false;
        menu.returned = MenuState::Return::idle;
    }
    overlay = std::make_unique<Overlay>();
    overlay->speedrun = options.category != Category::off;
    openkai2::enable_manual_machine_states(!overlay->speedrun);
    overlay->skipping = options.skip_to_menu && overlay->speedrun;
    overlay->options = std::move(options);
    overlay->timer = Timer{overlay->options.category};
    if (tournament(overlay->options.category)) {
        overlay->options.permadeath = false;
        overlay->options.decimals = 3;
    }
    if (overlay->speedrun) {
        overlay->book = SplitBook::load(overlay->options.splits);
        overlay->log.open(overlay->options.logs / ("run-" + file_stamp() + ".log"), "OpenKai2 speedrun log");
        for (const auto &line : overlay->options.header)
            overlay->log.write(line);
        for (const auto &problem : overlay->options.problems)
            overlay->flag(problem);
        if (tournament(overlay->options.category))
            overlay->note("tournament timing is automatic: starts after confirming Normal or Custom, splits on each match won, finishes on the final match; F9, F10 and F11 override it");
        overlay->watchdog = std::make_unique<Watchdog>();
        overlay->livesplit = std::make_unique<LiveSplit>();
        std::cout << "[speedrun] log=" << overlay->log.path().string()
                  << " splits=" << overlay->options.splits.string() << std::endl;
    }
    if (!overlay->options.achievements_paused) {
        overlay->careerFile=openkai2::achievements::companion_path(overlay->options.profile,overlay->options.game);
        overlay->career=openkai2::achievements::load_companion(overlay->careerFile);
        overlay->tracker = std::make_unique<openkai2::achievements::Tracker>(openkai2::achievements::load(openkai2::achievements::progress_path()));
        if (!overlay->options.ra_token.empty() && !overlay->options.ra_hash.empty()) {
            openkai2::retro::Session::Config config;
            config.user = overlay->options.ra_user;
            config.token = overlay->options.ra_token;
            config.hash = overlay->options.ra_hash;
            config.hardcore = overlay->options.ra_hardcore;
            config.cache = openkai2::retro::cache_path();
            config.read = [](uint32_t address, uint8_t *buffer, uint32_t bytes) -> uint32_t {
                if (address < PS2_RAM_SIZE) {
                    const uint8_t *memory = guest_memory.load(std::memory_order_acquire);
                    if (!memory)
                        return 0;
                    const uint32_t count = std::min<uint32_t>(bytes, uint32_t(PS2_RAM_SIZE - address));
                    std::memcpy(buffer, memory + address, count);
                    return count;
                }
                if (address >= 0x02000000u && address < 0x02004000u) {
                    const uint8_t *scratch = ps2GetScratchpadHostPtr();
                    if (!scratch)
                        return 0;
                    const uint32_t offset = address - 0x02000000u, count = std::min<uint32_t>(bytes, 0x4000u - offset);
                    std::memcpy(buffer, scratch + offset, count);
                    return count;
                }
                return 0;
            };
            overlay->retro = std::make_unique<openkai2::retro::Session>(std::move(config));
        }
    }
    runtime.setDebugUiCallbacks(start, draw, shutdown, &presence);
}

bool reset_requested() { return reset; }
bool restart_to_menu() { return to_menu; }

}
