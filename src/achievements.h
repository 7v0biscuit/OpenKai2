// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "speedrun.h"
#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace openkai2::achievements {

struct Definition {
    const char *id;
    const char *title;
    const char *description;
    unsigned points;
    unsigned goal;
};

inline constexpr Definition definitions[] = {
    {"first_win", "Kamehameha!", "Win your first battle.", 5, 1},
    {"wins_10", "Saiyan Pride", "Win 10 battles.", 10, 10},
    {"wins_50", "Elite Warrior", "Win 50 battles.", 25, 50},
    {"wins_200", "Legendary Super Saiyan", "Win 200 battles.", 50, 200},
    {"flawless", "Not a Scratch", "Win a battle without losing any health.", 10, 1},
    {"comeback", "Never Give Up", "Win a battle with less than a tenth of your health left.", 10, 1},
    {"time_up", "Time's Up!", "Win a battle when the timer runs out.", 5, 1},
    {"quick_win", "Instant Transmission", "Win a battle in under 20 seconds.", 10, 1},
    {"rematch", "Rematch!", "Win a battle right after losing one.", 5, 1},
    {"dragon_world", "A New Adventure", "Start Dragon World.", 5, 1},
    {"credits", "The Saga Ends", "Reach the end credits of Dragon World.", 25, 1},
    {"champion", "World Champion", "Win the World Tournament.", 25, 1},
    {"online_win", "Online Debut", "Win an online battle.", 10, 1},
    {"marathon", "Hyperbolic Time Chamber", "Fight 20 battles in one session.", 10, 20},
    {"speed_finish", "Fast as Lightning", "Finish a speedrun.", 10, 1},
    {"speed_tournament", "Tournament Sprinter", "Finish a World Tournament speedrun.", 10, 1},
    {"speed_story", "Saga Speedster", "Finish an Any%, New Game+ or All Dragon Balls speedrun.", 25, 1},
    {"speed_permadeath", "No Second Chances", "Finish a speedrun with permadeath on.", 25, 1},
    {"speed_z_level", "Beyond the Limit", "Finish a speedrun with the CPU on Z4 or higher.", 25, 1},
    {"speed_record", "New Record", "Set a personal best in a speedrun.", 5, 1},
    {"speed_clean", "Clean Run", "Finish a verified speedrun with nothing flagged.", 10, 1},
    {"speed_hercule", "The Champ's Run", "Finish the Hercule Only speedrun.", 25, 1},
    {"wins_500", "Unstoppable Force", "Win 500 battles.", 100, 500},
    {"battles_100", "Battle Hardened", "Fight 100 battles.", 10, 100},
    {"streak", "On a Roll", "Win 5 battles in a row.", 15, 5},
    {"lightning", "Blink of an Eye", "Win a battle in under 10 seconds.", 15, 1},
    {"by_a_thread", "By a Thread", "Win a battle with less than 2% of your health left.", 15, 1},
    {"online_10", "Online Contender", "Win 10 online battles.", 20, 10},
    {"marathon_50", "Training Arc", "Fight 50 battles in one session.", 20, 50},
    {"z4_win", "Beyond Human", "Beat a CPU on Z4 or higher.", 15, 1},
    {"z6_win", "Limit Breaker", "Beat a CPU on Z6.", 25, 1},
    {"z6_flawless", "Ultra Instinct", "Beat a Z6 CPU without losing any health.", 50, 1},
    {"z6_comeback", "Against All Odds", "Beat a Z6 CPU with less than a tenth of your health left.", 30, 1},
    {"z4_quick", "Swift Justice", "Beat a CPU on Z4 or higher in under 20 seconds.", 25, 1},
    {"flawless_3", "Perfect Form", "Win 3 battles in a row without losing any health.", 30, 3},
    {"iron_wall", "Iron Wall", "Win a battle without dropping below three quarters of your health.", 10, 1},
    {"turnaround", "Turn the Tables", "Win after dropping under a quarter of your health while your opponent had over three quarters.", 20, 1},
    {"blitz", "Faster Than Sight", "Win a battle in under 6 seconds.", 25, 1},
    {"photo_finish", "Photo Finish", "Win a time-out by less than 5% of your health.", 15, 1},
    {"online_flawless", "Online Untouchable", "Win an online battle without losing any health.", 30, 1},
    {"online_streak", "Online Rampage", "Win 3 online battles in a row.", 25, 3},
    {"clean_sweep", "Clean Sweep", "Finish a speedrun without losing a battle.", 25, 1},
    {"weekly_challenge", "Weekly Warrior", "Complete a weekly challenge.", 10, 1},
    {"weekly_challenge_10", "Seasoned Fighter", "Complete 10 weekly challenges.", 30, 10},
    {"monthly_challenge", "Monthly Medalist", "Complete a monthly challenge.", 20, 1},
    {"monthly_sweep", "Full Moon", "Complete all three monthly challenges in the same month.", 50, 1},
};
inline constexpr size_t definition_count = sizeof(definitions) / sizeof(definitions[0]);
const Definition *find(const std::string &id);
unsigned total_points();

struct Progress {
    std::map<std::string, int64_t> unlocked;
    unsigned wins = 0, battles = 0, online_wins = 0;
    bool has(const std::string &id) const { return unlocked.count(id) != 0; }
    unsigned points() const;
    unsigned count(const Definition &definition) const;
};

std::filesystem::path progress_path();
Progress load(const std::filesystem::path &file);
void save(const std::filesystem::path &file, const Progress &progress);

enum class Game : unsigned { budokai2, budokai25, budokai1, budokai3, budokai15 };
const char *game_name(Game game);
unsigned disc_number(Game game);
inline constexpr Definition companion_definitions[] = {
    {"first_session", "Ready to Train", "Play for one minute in a single session.", 5, 60},
    {"long_session", "The Long Road", "Play for 20 minutes in a single session.", 15, 1200},
    {"first_battle", "Battle Ready", "Enter your first battle.", 5, 1},
    {"ten_battles", "Ten Encounters", "Enter 10 battles.", 15, 10},
    {"form_one", "First Form", "Perform the featured four-input drill during battle.", 10, 1},
    {"form_five", "Master of Forms", "Perform five featured drills.", 25, 5},
    {"form_twenty", "Constellation", "Perform twenty featured drills.", 45, 20},
    {"weekly_three", "Circuit Champion", "Complete three weekly circuits in this mode.", 65, 3},
    {"battle_time", "Training Circuit", "Spend five minutes in battle across your sessions.", 20, 300},
    {"first_knockout", "Down for the Count", "Knock out an opponent.", 5, 1},
    {"knockouts_25", "Knockout Artist", "Knock out 25 opponents.", 25, 25},
    {"weekly_challenge", "Weekly Warrior", "Complete a weekly challenge.", 10, 1},
    {"weekly_challenge_10", "Seasoned Fighter", "Complete 10 weekly challenges.", 30, 10},
    {"monthly_challenge", "Monthly Medalist", "Complete a monthly challenge.", 20, 1},
    {"monthly_sweep", "Full Moon", "Complete all three monthly challenges in the same month.", 50, 1},
};

enum class Measure : unsigned { drills, knockouts, battles, battle_seconds, play_seconds, circuits, challenges, count };
inline constexpr size_t measure_count = size_t(Measure::count);
struct Challenge {
    const char *id;
    const char *title;
    const char *description;
    Measure measure;
    unsigned goal, reward;
};
inline constexpr Challenge weekly_pool[] = {
    {"week_knockouts_3", "Opening Rounds", "Knock out 3 opponents this week.", Measure::knockouts, 3, 60},
    {"week_knockouts_8", "Heavy Hitter", "Knock out 8 opponents this week.", Measure::knockouts, 8, 120},
    {"week_battles_5", "Sparring Partner", "Enter 5 battles this week.", Measure::battles, 5, 50},
    {"week_battles_12", "Daily Training", "Enter 12 battles this week.", Measure::battles, 12, 110},
    {"week_battle_minutes_5", "Gravity Chamber", "Spend 5 minutes in battle this week.", Measure::battle_seconds, 300, 60},
    {"week_battle_minutes_15", "Endurance Test", "Spend 15 minutes in battle this week.", Measure::battle_seconds, 900, 130},
    {"week_drills_6", "Form Practice", "Perform the featured drill 6 times in battle this week.", Measure::drills, 6, 90},
    {"week_play_30", "Dedicated Student", "Play for 30 minutes this week.", Measure::play_seconds, 1800, 70},
    {"week_play_60", "Hyperbolic Hour", "Play for an hour this week.", Measure::play_seconds, 3600, 120},
};
inline constexpr Challenge monthly_pool[] = {
    {"month_knockouts_20", "Tournament Season", "Knock out 20 opponents this month.", Measure::knockouts, 20, 250},
    {"month_knockouts_40", "Saga Finale", "Knock out 40 opponents this month.", Measure::knockouts, 40, 400},
    {"month_battles_30", "Battle Calendar", "Enter 30 battles this month.", Measure::battles, 30, 250},
    {"month_battle_minutes_45", "Room of Spirit and Time", "Spend 45 minutes in battle this month.", Measure::battle_seconds, 2700, 300},
    {"month_drills_20", "Kata Master", "Perform the featured drill 20 times in battle this month.", Measure::drills, 20, 300},
    {"month_circuits_2", "Circuit Regular", "Complete 2 weekly circuits this month.", Measure::circuits, 2, 250},
    {"month_challenges_5", "Challenge Hunter", "Complete 5 weekly challenges this month.", Measure::challenges, 5, 350},
    {"month_play_180", "Long Haul", "Play for 3 hours this month.", Measure::play_seconds, 10800, 300},
};
// One short fight a day; finishing it on consecutive days builds a streak.
inline constexpr Challenge daily_pool[] = {
    {"day_battles_1", "Daily Fight", "Enter a battle today.", Measure::battles, 1, 20},
    {"day_knockouts_2", "Daily Double", "Knock out 2 opponents today.", Measure::knockouts, 2, 30},
    {"day_battle_minutes_3", "Daily Sparring", "Spend 3 minutes in battle today.", Measure::battle_seconds, 180, 30},
    {"day_drills_2", "Daily Form", "Perform the featured drill twice in battle today.", Measure::drills, 2, 35},
    {"day_battles_3", "Daily Triple", "Enter 3 battles today.", Measure::battles, 3, 30},
};
inline constexpr size_t weekly_challenge_count = 3, monthly_challenge_count = 3;
struct Period {
    int64_t id = -1;
    std::array<unsigned, measure_count> counts{};
    unsigned done = 0;
    unsigned value(Measure measure) const { return counts[size_t(measure)]; }
};
struct CompanionProgress {
    unsigned drills=0, circuits=0, xp=0, weeklyCount=0, wins=0;
    int64_t week=-1;
    bool special=false;
    unsigned best_session = 0, battles = 0, battle_seconds = 0;
    Period weekly, monthly, daily;
    unsigned weekly_challenges = 0, monthly_challenges = 0, monthly_sweeps = 0;
    unsigned daily_fights = 0, daily_streak = 0, best_daily_streak = 0;
    int64_t streak_day = -1;
    unsigned value(const Definition &definition) const;
};
std::filesystem::path companion_path(const std::string &profile, Game game);
CompanionProgress load_companion(const std::filesystem::path &file);
bool save_companion(const std::filesystem::path &file, const CompanionProgress &progress);

struct Drill {
    const char *sequence;
    const char *label;
    unsigned goal, reward;
};
int64_t circuit_week(int64_t stamp);
const Drill &weekly_drill(Game game,int64_t week);
const char *rank_title(unsigned xp);
const char *rarity(unsigned points);
class DrillInput {
    unsigned step_=0;
    uint16_t held_=0;
    double last_=0;
public:
    bool sample(const Drill &,bool battle,uint16_t held,double now);
};
bool record_drill(CompanionProgress &,Game,int64_t week);
int64_t challenge_month(int64_t stamp);
std::string month_name(int64_t month);
const char *month_theme(int64_t month);
std::array<const Challenge *, weekly_challenge_count> weekly_challenges(Game game, int64_t week);
std::array<const Challenge *, monthly_challenge_count> monthly_challenges(Game game, int64_t month);
unsigned weekly_value(const CompanionProgress &progress, const Challenge &challenge, int64_t week);
unsigned monthly_value(const CompanionProgress &progress, const Challenge &challenge, int64_t month);
int64_t challenge_day(int64_t stamp);
const Challenge &daily_challenge(Game game, int64_t day);
unsigned daily_value(const CompanionProgress &progress, const Challenge &challenge, int64_t day);
bool daily_done(const CompanionProgress &progress, int64_t day);
// The streak still counts if today's fight is done or yesterday's was.
unsigned current_streak(const CompanionProgress &progress, int64_t day);
struct Completion {
    const Challenge *challenge;
    bool monthly;
    bool daily = false;
};
std::vector<Completion> record(CompanionProgress &progress, Game game, int64_t stamp, Measure measure, unsigned amount = 1);
class CompanionTracker {
public:
    explicit CompanionTracker(CompanionProgress progress) : progress_(progress) {}
    std::vector<const Definition *> update(double seconds, bool battle);
    CompanionProgress &progress() { return progress_; }
    const CompanionProgress &progress() const { return progress_; }

private:
    CompanionProgress progress_;
    double session_ = 0, battle_time_ = 0, active_battle_ = 0, quiet_ = 0;
    bool counted_ = false;
};

struct Run {
    speedrun::Category category = speedrun::Category::off;
    bool permadeath = false, verified = false, personal_best = false;
    unsigned cpu = 0, losses = 0;
};

class Tracker {
  public:
    std::vector<const Definition *> finished(const Run &run, int64_t stamp);
    std::vector<const Definition *> challenges(unsigned weekly, unsigned monthly, unsigned sweeps, int64_t stamp);
    void set_cpu(unsigned level) { cpu_ = level; }
    explicit Tracker(Progress progress = {}) : progress_(std::move(progress)) {}
    std::vector<const Definition *> update(const speedrun::GuestState &state, double now, bool online, int64_t stamp);
    const Progress &progress() const { return progress_; }

  private:
    Progress progress_;
    bool live_ = false, lost_last_ = false, dragon_world_ = false, credits_ = false, champion_ = false;
    float player_ = 0, opponent_ = 0, player_max_ = 0, lowest_ = 0;
    uint32_t reason_ = 0;
    double started_ = 0;
    unsigned session_battles_ = 0, streak_ = 0, cpu_ = 0, battle_cpu_ = 0, flawless_streak_ = 0, online_streak_ = 0;
    float opponent_max_ = 0;
    bool trailing_ = false, cpu_known_ = false;
    void unlock(const char *id, int64_t stamp, std::vector<const Definition *> &out);
};

}
