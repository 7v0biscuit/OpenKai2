// SPDX-License-Identifier: GPL-3.0-only
#include "companion_game.h"
#include "cpu_difficulty.h"
#include "disc_image.h"
#include "fight_link.h"
#include "graphics_settings.h"
#include "high_frame_rate.h"
#include "ps2_runtime.h"
#include "replay_camera.h"
#include "state_archive.h"
#include "story_host.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <optional>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
constexpr uint32_t set_view = 0x132df0u;
constexpr uint32_t task_scheduler = 0x144ec0u, battle_pointer = 0x470570u, fighter_stride = 0x2020u;
constexpr uint32_t task_head = 0x47e458u, task_sentinel = 0x47e470u;
constexpr uint32_t fighter_health = 0x1ff0u, fighter_max_health = 0x1ff4u, fighter_ki = 0x2000u, fighter_max_ki = 0x2004u, fighter_control = 0x14a4u;
PS2Runtime::RecompiledFunction originalScheduler = nullptr;
constexpr unsigned stable_frames = 600u;
constexpr uint32_t budokai3_hud_depth = 16770000u, budokai3_gauge_depth = 167675u;
std::atomic<unsigned> cpuLevel{0};
openkai2::cpu::Tracker cpuTracker;
std::array<bool, 2> lastSides{};
unsigned sidesStable = 0;

float readFloat(const uint8_t *memory, uint32_t address) {
    float value = 0.0f;
    std::memcpy(&value, memory + address, 4);
    return value;
}

bool usable(const openkai2::cpu::Fighter &f) {
    return std::isfinite(f.health) && std::isfinite(f.ki) && f.max_health > 0.0f && f.max_health <= 100000.0f &&
           f.health <= f.max_health && f.max_ki > 0.0f && f.max_ki <= 100000.0f && f.ki >= 0.0f && f.ki <= f.max_ki;
}

void applyCpuDifficulty(uint8_t *memory) {
    const unsigned level = cpuLevel.load(std::memory_order_relaxed);
    uint32_t work = 0;
    std::memcpy(&work, memory + battle_pointer, 4);
    work &= 0x1ffffffu;
    if (!level || work < 0x100000u || work + 2u * fighter_stride > PS2_RAM_SIZE) {
        cpuTracker.reset();
        sidesStable = 0;
        return;
    }
    std::array<openkai2::cpu::Fighter, 2> fighters;
    std::array<bool, 2> cpu{};
    for (unsigned side = 0; side < 2u; ++side) {
        const uint32_t at = work + side * fighter_stride;
        fighters[side] = {readFloat(memory, at + fighter_health), readFloat(memory, at + fighter_max_health),
                          readFloat(memory, at + fighter_ki), readFloat(memory, at + fighter_max_ki)};
        int32_t control = 0;
        std::memcpy(&control, memory + at + fighter_control, 4);
        cpu[side] = control < 0;
        if (!usable(fighters[side]) || control < -1 || control > 1) {
            cpuTracker.reset();
            return;
        }
    }
    if (cpu != lastSides) {
        lastSides = cpu;
        sidesStable = 0;
        cpuTracker.reset();
    }
    if (sidesStable < stable_frames) {
        ++sidesStable;
        return;
    }
    const uint64_t key = uint64_t(work) | (uint64_t(level) << 28) | (uint64_t(cpu[0]) << 32) | (uint64_t(cpu[1]) << 33);
    if (cpuTracker.observe(key))
        std::cout << "[cpu:battle] difficulty=" << openkai2::cpu::level_name(level) << " cpu_left=" << cpu[0] << " cpu_right=" << cpu[1] << std::endl;
    const auto before = fighters;
    cpuTracker.step(fighters, cpu, openkai2::cpu::edge(level));
    for (unsigned side = 0; side < 2u; ++side) {
        const uint32_t at = work + side * fighter_stride;
        if (fighters[side].health != before[side].health) std::memcpy(memory + at + fighter_health, &fighters[side].health, 4);
        if (fighters[side].ki != before[side].ki) std::memcpy(memory + at + fighter_ki, &fighters[side].ki, 4);
    }
}

void serveFights(uint8_t *memory, R5900Context *context, PS2Runtime *runtime);
void followStory(uint8_t *memory, R5900Context *context, PS2Runtime *runtime);

void runTasks(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    originalScheduler(memory, context, runtime);
    if (openkai2::high_frame_rate_drawing()) return;
    serveFights(memory, context, runtime);
    followStory(memory, context, runtime);
    applyCpuDifficulty(memory);
}

constexpr uint32_t start_battle = 0x1b10d0u, unlocked_fighters = 0x4b4b48u, default_skills = 0x447440u, default_skills_bytes = 0x60u;
constexpr uint32_t default_skill_count = 0x50u, default_skill_list = 0x52u, request_bytes = 0x180u, request_side_bytes = 0x50u;
constexpr uint32_t side_character = 0x20u, side_costume = 0x22u, side_pad = 0x2au, side_skill_count = 0x44u, side_skills = 0x46u;
constexpr uint32_t skill_slots = (request_side_bytes - side_skills) / 2u, request_battle_mode = 0x152u;
constexpr uint32_t universe_request = 0x5ab490u;
constexpr int16_t tournament_battle = 2;
constexpr std::array<uint8_t, 38> random_pool{0,  1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 15, 16, 17, 18,
                                              19, 20, 21, 27, 28, 29, 30, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43};
const char *fighterName(uint8_t id) {
    static constexpr std::array<const char *, 44> names{
        "Goku",       "Kid Goku",   "Kid Gohan",   "Teen Gohan",  "Gohan",       "Great Saiyaman", "Goten",       "Vegeta",   "Trunks",
        "Kid Trunks", "Krillin",    "Piccolo",     "Tien",        "Yamcha",      "Hercule",        "Videl",       "Supreme Kai", "Uub",
        "Raditz",     "Nappa",      "Ginyu",       "Recoome",     "Guldo",       "Jeice",          "Burter",      "Zarbon",   "Dodoria",
        "Frieza",     "Android 16", "Android 17",  "Android 18",  "Android 19",  "Dr. Gero",       "Cell",        "Majin Buu", "Super Buu",
        "Kid Buu",    "Dabura",     "Cooler",      "Bardock",     "Broly",       "Omega Shenron",  "Saibaman",    "Cell Jr."};
    return id < names.size() ? names[id] : "a random fighter";
}
PS2Runtime::RecompiledFunction originalStartBattle = nullptr;
std::atomic<bool> randomizing{false};
uint64_t randomState = 0x9e3779b97f4a7c15ull;
uint8_t lastRandom = 0xffu;
std::mutex noticeMutex;
std::string notice;

int pickFighter(const uint8_t *memory, int16_t original, int16_t opponent) {
    uint64_t unlocked = 0;
    std::memcpy(&unlocked, memory + unlocked_fighters, 8);
    std::array<uint8_t, random_pool.size()> choices{};
    size_t count = 0;
    for (uint8_t id : random_pool)
        if ((unlocked >> id) & 1u && id != original && id != opponent && id != lastRandom) choices[count++] = id;
    if (!count) return -1;
    randomState ^= randomState << 13;
    randomState ^= randomState >> 7;
    randomState ^= randomState << 17;
    return lastRandom = choices[size_t(randomState % count)];
}

constexpr uint32_t task_name_bytes = 16u, task_function = 0x1cu, task_next = 0x28u;
constexpr uint32_t scene_now = 0x4b4b40u, scene_reset = 0x4b4bb1u, scene_reset_target = 0x4b4bb2u;
constexpr uint32_t scene_commit = 0x76f8u, scene_ready = 0x76f4u, scene_next = 0x76f0u, scene_argument = 0x76e8u;
constexpr uint32_t menu_idle = 0x1ee6d0u, menu_leaving = 0x1ee530u, versus_idle = 0x1ecf70u, fight_loading = 0x1ecea0u;
constexpr uint32_t fight_running = 0x1ecd10u, fight_leaving = 0x1ecc50u;
constexpr int32_t logo_scene = 1, main_menu_scene = 5, universe_scene = 6, versus_scene = 14, fight_scene = 15;
constexpr uint32_t battle_exit = 0x1ad070u;
constexpr uint32_t request_health = 0x34u, request_health_limit = 0x38u, request_stage = 0x154u;
constexpr unsigned outcome_linger = 150u, release_wait = 1800u, menu_settle = 90u;
constexpr int idle_wait_ms = 50;

enum class Serving { off, boot, menu, versus, idle, starting, fighting };

struct FightServer {
    openkai2::fight_link::Channel channel;
    uint16_t port = 0;
    Serving stage = Serving::off;
    unsigned frames = 0;
    std::optional<openkai2::fight_link::Fight> fight;
    bool swapPending = false, announced = false, reported = false, released = false;
    int winner = -2;
    std::optional<openkai2::fight_link::Fight> queued;
    openkai2::fight_link::Outcome outcome;
    std::atomic<bool> visible{false};
} server;

uint32_t findTask(const uint8_t *memory, const char *name) {
    uint32_t task = 0;
    std::memcpy(&task, memory + task_head, 4);
    for (unsigned guard = 0; guard < 512u; ++guard) {
        task &= 0x1ffffffu;
        if (!task || task == task_sentinel || task + 0x40u > PS2_RAM_SIZE) return 0;
        if (std::strncmp(reinterpret_cast<const char *>(memory + task), name, task_name_bytes) == 0) return task;
        std::memcpy(&task, memory + task + task_next, 4);
    }
    return 0;
}

int announcedWinner(const uint8_t *memory, const openkai2::fight_link::Fight &fight) {
    if (findTask(memory, "[MSG]Win00")) return 0;
    if (findTask(memory, "[MSG]Win01")) return 1;
    if (findTask(memory, "[MSG]Draw")) return -1;
    if (findTask(memory, "[MSG]Lose")) return fight.sides[0].pad >= 0 ? 1 : 0;
    return -2;
}

void putScene(uint8_t *memory, R5900Context *context, uint32_t offset, int32_t value) {
    std::memcpy(memory + ((getRegU32(context, 28) - offset) & 0x1ffffffu), &value, 4);
}

int32_t getScene(const uint8_t *memory, R5900Context *context, uint32_t offset) {
    int32_t value = 0;
    std::memcpy(&value, memory + ((getRegU32(context, 28) - offset) & 0x1ffffffu), 4);
    return value;
}

struct StoryLink {
    openkai2::fight_link::Channel channel;
    uint16_t port = 0;
    bool linked = false, returning = false;
    std::atomic<bool> away{false};
} story;

void followStory(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    if (!story.linked) return;
    if (!story.channel.connected()) {
        std::cout << "[story] Budokai 2 closed the link" << std::endl;
        story.linked = false;
        runtime->requestStop();
        return;
    }
    while (auto line = story.channel.take()) {
        if (*line == "menu" && story.away && !story.returning) {
            memory[scene_reset_target] = uint8_t(main_menu_scene);
            memory[scene_reset] = 1u;
            story.returning = true;
            std::cout << "[story] back from Dragon World" << std::endl;
        } else {
            std::cerr << "[story] ignored: " << *line << std::endl;
        }
    }
    const uint32_t task = findTask(memory, "# SYSTEM #");
    uint32_t scene = 0;
    if (task) std::memcpy(&scene, memory + task + task_function, 4);
    if (story.returning && scene == menu_idle && int8_t(memory[scene_now]) == main_menu_scene) {
        story.returning = false;
        story.away = false;
    }
    if (story.away) return;
    if (int8_t(memory[scene_now]) != main_menu_scene || scene != menu_leaving) return;
    if (getScene(memory, context, scene_next) != universe_scene) return;
    putScene(memory, context, scene_next, main_menu_scene);
    story.away = true;
    const auto trays = openkai2::story_host::read_trays(memory, PS2_RAM_SIZE);
    story.channel.send(openkai2::story_host::format_trays(trays) + "\n");
    story.channel.send("story\n");
    std::cout << "[story] Dragon Universe opens the Budokai 2 Dragon World story" << std::endl;
}

float fighterValue(const uint8_t *memory, unsigned side, uint32_t field) {
    uint32_t work = 0;
    std::memcpy(&work, memory + battle_pointer, 4);
    work &= 0x1ffffffu;
    if (work < 0x100000u || work + 2u * fighter_stride > PS2_RAM_SIZE) return 0.0f;
    const float value = readFloat(memory, work + side * fighter_stride + field);
    return std::isfinite(value) ? std::max(value, 0.0f) : 0.0f;
}

openkai2::fight_link::Outcome measuredOutcome(const uint8_t *memory, uint32_t id, int winner) {
    return {id, winner, {fighterValue(memory, 0, fighter_health), fighterValue(memory, 1, fighter_health)},
            {fighterValue(memory, 0, fighter_max_health), fighterValue(memory, 1, fighter_max_health)}};
}

void report(FightServer &link) {
    if (link.reported) return;
    link.reported = true;
    link.channel.send(openkai2::fight_link::format(link.outcome));
    std::cout << "[fight-server] fight " << link.outcome.id << " winner=" << link.outcome.winner << std::endl;
}

void readDuringFight(FightServer &link) {
    while (auto line = link.channel.take()) {
        if (*line == "quit") {
            std::cout << "[fight-server] closing" << std::endl;
            std::_Exit(0);
        }
        if (*line == "release") {
            link.released = true;
            continue;
        }
        if (auto fight = openkai2::fight_link::parse_fight(*line)) {
            link.queued = *fight;
            link.released = true;
            continue;
        }
        std::cerr << "[fight-server] ignored: " << *line << std::endl;
    }
}

void beginFight(uint8_t *memory, R5900Context *context, FightServer &link, const openkai2::fight_link::Fight &fight) {
    link.fight = fight;
    link.swapPending = true;
    link.winner = -2;
    link.reported = false;
    link.released = false;
    putScene(memory, context, scene_next, fight_scene);
    link.stage = Serving::starting;
    std::cout << "[fight-server] fight " << fight.id << ": " << fighterName(uint8_t(fight.sides[0].character)) << " vs "
              << fighterName(uint8_t(fight.sides[1].character)) << std::endl;
}

void runGuest(uint8_t *memory, R5900Context *context, PS2Runtime *runtime, uint32_t function) {
    const R5900Context saved = *context;
    context->r[31] = _mm_set_epi64x(0, int64_t(task_scheduler));
    context->pc = function;
    for (unsigned step = 0; step < 256u && context->pc != task_scheduler && runtime->hasFunction(context->pc); ++step)
        runtime->lookupFunction(context->pc)(memory, context, runtime);
    *context = saved;
}

void serveFights(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    auto &link = server;
    if (link.stage == Serving::off) return;
    if (!link.channel.connected()) {
        std::cout << "[fight-server] the host game closed the link" << std::endl;
        std::_Exit(0);
    }
    const uint32_t task = findTask(memory, "# SYSTEM #");
    uint32_t scene = 0;
    if (task) std::memcpy(&scene, memory + task + task_function, 4);
    const int current = int8_t(memory[scene_now]);
    ++link.frames;
    switch (link.stage) {
    case Serving::off:
        break;
    case Serving::boot:
        if (scene && current >= logo_scene) {
            memory[scene_reset_target] = uint8_t(main_menu_scene);
            memory[scene_reset] = 1u;
            link.stage = Serving::menu;
            link.frames = 0;
        }
        break;
    case Serving::menu:
        if (scene != menu_idle) link.frames = 0;
        if (scene == menu_idle && link.frames >= menu_settle) {
            putScene(memory, context, scene_argument, 0);
            putScene(memory, context, scene_next, versus_scene);
            link.stage = Serving::versus;
            link.frames = 0;
        }
        break;
    case Serving::versus:
        if (scene == menu_leaving) putScene(memory, context, scene_ready, 1);
        if (scene == menu_idle && link.frames >= 2u * menu_settle) {
            link.stage = Serving::menu;
            link.frames = 0;
            break;
        }
        if (scene == versus_idle && current == versus_scene) {
            link.stage = Serving::idle;
            link.visible = false;
            if (!link.announced) {
                link.announced = link.channel.send("ready\n");
                std::cout << "[fight-server] ready" << std::endl;
            } else {
                report(link);
            }
        }
        break;
    case Serving::idle:
        if (scene == menu_idle) {
            link.stage = Serving::menu;
            link.frames = 0;
            break;
        }
        if (link.queued) {
            const auto fight = *link.queued;
            link.queued.reset();
            beginFight(memory, context, link, fight);
            break;
        }
        while (auto line = link.channel.wait(idle_wait_ms)) {
            if (*line == "quit") {
                std::cout << "[fight-server] closing" << std::endl;
                std::_Exit(0);
            }
            if (*line == "release") continue;
            if (auto fight = openkai2::fight_link::parse_fight(*line)) {
                beginFight(memory, context, link, *fight);
                break;
            }
            std::cerr << "[fight-server] ignored: " << *line << std::endl;
        }
        break;
    case Serving::starting:
        if (scene == fight_loading) putScene(memory, context, scene_ready, 1);
        if (scene == fight_running) {
            link.stage = Serving::fighting;
            link.frames = 0;
            link.visible = true;
        }
        break;
    case Serving::fighting:
        readDuringFight(link);
        if (scene != fight_running) {
            if (!link.reported) link.outcome = measuredOutcome(memory, link.fight ? link.fight->id : 0u, -1);
            link.stage = scene == menu_idle ? Serving::menu : Serving::versus;
            link.frames = 0;
            link.visible = false;
            break;
        }
        if (link.winner == -2 && link.fight) {
            link.winner = announcedWinner(memory, *link.fight);
            if (link.winner != -2) {
                link.frames = 0;
                link.outcome = measuredOutcome(memory, link.fight->id, link.winner);
                report(link);
            }
        }
        if (link.winner >= -1 && link.frames >= outcome_linger && (link.released || link.frames >= release_wait)) {
            putScene(memory, context, scene_next, main_menu_scene);
            runGuest(memory, context, runtime, battle_exit);
            link.stage = Serving::menu;
            link.frames = 0;
            link.visible = false;
        }
        break;
    }
}

void applyServedFight(uint8_t *memory, uint32_t request) {
    const auto &fight = *server.fight;
    uint8_t *live = memory + request;
    for (unsigned side = 0; side < 2u; ++side) {
        const auto &want = fight.sides[side];
        uint8_t *block = live + side * request_side_bytes;
        const int16_t character = want.character, costume = want.costume, pad = want.pad;
        std::memcpy(block + side_character, &character, 2);
        std::memcpy(block + side_costume, &costume, 2);
        std::memcpy(block + side_pad, &pad, 2);
        if (want.health > 0.0f) {
            const int32_t health = int32_t(want.health);
            std::memcpy(block + request_health, &health, 4);
            std::memcpy(block + request_health_limit, &health, 4);
        }
        int16_t count = 0;
        std::memset(block + side_skills, 0, skill_slots * 2u);
        if (!want.skills.empty()) {
            count = int16_t(std::min<size_t>(want.skills.size(), skill_slots));
            std::memcpy(block + side_skills, want.skills.data(), size_t(count) * 2u);
        } else if (uint32_t(want.character) < 44u) {
            const uint8_t *defaults = memory + default_skills + uint32_t(want.character) * default_skills_bytes;
            std::memcpy(&count, defaults + default_skill_count, 2);
            if (count < 0 || count > int16_t(skill_slots)) count = 0;
            std::memcpy(block + side_skills, defaults + default_skill_list, size_t(count) * 2u);
        }
        std::memcpy(block + side_skill_count, &count, 2);
    }
    const int16_t stage = fight.stage;
    std::memcpy(live + request_stage, &stage, 2);
}

void startRandomBattle(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const uint32_t request = getRegU32(context, 4) & 0x1ffffffu;
    if (server.swapPending && server.fight && request >= 0x100000u && request + request_bytes <= PS2_RAM_SIZE) {
        server.swapPending = false;
        applyServedFight(memory, request);
    }
    std::array<uint8_t, request_bytes> saved{};
    bool restore = false;
    if (randomizing.load(std::memory_order_relaxed) && request >= 0x100000u && request + request_bytes <= PS2_RAM_SIZE) {
        int16_t mode = 0;
        std::memcpy(&mode, memory + request + request_battle_mode, 2);
        const bool universe = request == universe_request;
        if (universe || mode == tournament_battle) {
            std::memcpy(saved.data(), memory + request, request_bytes);
            restore = universe;
        }
        const unsigned sides = universe ? 1u : mode == tournament_battle ? 2u : 0u;
        for (unsigned side = 0; side < sides; ++side) {
            uint8_t *block = memory + request + side * request_side_bytes;
            int16_t pad = -1, character = 0, opponent = 0;
            std::memcpy(&pad, block + side_pad, 2);
            std::memcpy(&character, block + side_character, 2);
            std::memcpy(&opponent, memory + request + (side ^ 1u) * request_side_bytes + side_character, 2);
            if (pad < 0) continue;
            const int id = pickFighter(memory, character, opponent);
            if (id < 0) continue;
            const uint8_t *defaults = memory + default_skills + uint32_t(id) * default_skills_bytes;
            int16_t count = 0;
            std::memcpy(&count, defaults + default_skill_count, 2);
            if (count < 0 || count > int16_t(skill_slots)) count = 0;
            const int16_t chosen = int16_t(id), costume = 0;
            std::memcpy(block + side_character, &chosen, 2);
            std::memcpy(block + side_costume, &costume, 2);
            std::memcpy(block + side_skill_count, &count, 2);
            std::memset(block + side_skills, 0, skill_slots * 2u);
            std::memcpy(block + side_skills, defaults + default_skill_list, size_t(count) * 2u);
            std::cout << "[randomizer] player is " << fighterName(uint8_t(id)) << std::endl;
            std::lock_guard lock(noticeMutex);
            notice = std::string("Randomizer: you are ") + fighterName(uint8_t(id));
        }
    }
    originalStartBattle(memory, context, runtime);
    if (restore) std::memcpy(memory + request, saved.data(), request_bytes);
}

openkai2::HighFrameRateGame taskLayout(const char *name) {
    openkai2::HighFrameRateGame layout;
    layout.taskHead = task_head;
    layout.taskSentinel = task_sentinel;
    layout.battleTask = name;
    return layout;
}

bool playerBattle(const uint8_t *memory) {
    static const auto battle = taskLayout("[BTL] MAIN"), demo = taskLayout("FIX MAIN[DEMO]");
    return openkai2::has_battle_task(memory, battle) && !openkai2::has_battle_task(memory, demo);
}
}

int main(int argc, char *argv[]) {
    openkai2::set_widescreen_hud(budokai3_hud_depth, budokai3_gauge_depth, false);
    openkai2::CompanionGame game;
    game.name = "Budokai 3";
    game.tag = "budokai3";
    game.mode = "Budokai 2.5 gameplay";
    game.windowTitle = "OpenKai2 | Dragon Ball Z: Budokai 3";
    game.executableName = "SLUS_209.98";
    game.executableSha256 = openkai2::budokai3_elf_sha256;
    game.starting = openkai2::discord::Scene::budokai3_start;
    game.playing = openkai2::discord::Scene::budokai3;
    game.cdRead = 0x119640u;
    game.cdSeek = 0x119820u;
    game.cdSync = 0x118c08u;
    game.cpuDifficulty = [](unsigned level) {
        cpuLevel.store(level, std::memory_order_relaxed);
        cpuTracker.reset();
    };
    game.randomizer = [](bool on) {
        randomState ^= uint64_t(std::chrono::steady_clock::now().time_since_epoch().count()) | 1u;
        randomizing.store(on, std::memory_order_relaxed);
    };
    game.randomizerModes = "Dragon Universe and World Tournament";
    game.hostState = [](StateArchive &archive) { archive(cpuTracker, lastSides, sidesStable, randomState, lastRandom); };
    game.takeNotice = [] {
        std::lock_guard lock(noticeMutex);
        return std::exchange(notice, std::string());
    };
    game.option = [](const std::string &argument) {
        for (const char *flag : {"--fight-server=", "--story-host="}) {
            if (argument.rfind(flag, 0) != 0) continue;
            const unsigned long port = std::strtoul(argument.c_str() + std::strlen(flag), nullptr, 10);
            if (port == 0 || port > 65535u) throw std::runtime_error(std::string(flag) + " needs a port from 1 to 65535");
            (flag[2] == 'f' ? server.port : story.port) = uint16_t(port);
            return true;
        }
        return false;
    };
    game.serving = [] { return server.port != 0; };
    game.linked = [] { return story.port != 0; };
    game.serverWindow = [] { return server.port ? server.visible.load() : !story.away.load(); };
    game.prepare = [](PS2Runtime &runtime) {
        if (server.port) {
            std::string error;
            if (!openkai2::fight_link::connect_server(server.channel, server.port, error))
                throw std::runtime_error("Cannot reach the host game on port " + std::to_string(server.port) + ": " + error);
            if (!runtime.hasFunction(battle_exit))
                throw std::runtime_error("Cannot bind the Budokai 3 fight server");
            server.stage = Serving::boot;
            std::cout << "[fight-server] linked to the host game on port " << server.port << std::endl;
        } else if (story.port) {
            std::string error;
            if (!openkai2::fight_link::connect_server(story.channel, story.port, error))
                throw std::runtime_error("Cannot reach Budokai 2 on port " + std::to_string(story.port) + ": " + error);
            story.linked = true;
            std::cout << "[story] Budokai 3 is the main game; Dragon Universe plays the Budokai 2 story" << std::endl;
        }
        originalScheduler = runtime.lookupFunction(task_scheduler);
        if (!originalScheduler || !runtime.replaceFunction(task_scheduler, runTasks))
            throw std::runtime_error("Cannot bind the Budokai 3 task scheduler");
        originalStartBattle = runtime.lookupFunction(start_battle);
        if (!originalStartBattle || !runtime.replaceFunction(start_battle, startRandomBattle))
            throw std::runtime_error("Cannot bind the Budokai 3 battle start");
        openkai2::install_replay_camera(runtime, set_view, 0x40u, openkai2::CameraLayout::two_focus_points);
        Ps2MpegSdkLayout mpeg;
        mpeg.refillDispatcher = 0x00107e58u;
        mpeg.backPointer = 0x868u;
        mpeg.decodeFlag = 0xc4u;
        mpeg.image = 0xecu;
        mpeg.imageX = 0xf0u;
        mpeg.imageY = 0xf4u;
        mpeg.imageSize = 0xf8u;
        mpeg.picturesServed = 0x128u;
        ps2SetMpegSdkLayout(mpeg);
    };
    game.battleActive = playerBattle;
    auto &frames = game.highFrameRate;
    frames.scheduler = task_scheduler;
    frames.taskHead = task_head;
    frames.taskSentinel = task_sentinel;
    frames.battlePointer = 0x470570u;
    frames.battleBytes = 0x9000u;
    frames.frameStep = 0x4703c0u;
    frames.frameUnit = [](const uint8_t *memory) {
        float unit = 0.0f;
        std::memcpy(&unit, memory + 0x4703bcu, 4);
        return unit;
    };
    frames.drawTask = [](const char *name, uint32_t flags) {
        return (flags & 0xcu) != 0u || std::strstr(name, "DRAW") != nullptr;
    };
    return openkai2::run_companion_game(argc, argv, std::move(game));
}
