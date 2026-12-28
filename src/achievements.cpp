// SPDX-License-Identifier: GPL-3.0-only
#include "achievements.h"
#include "disc_image.h"
#include <algorithm>
#include <fstream>
#include <sstream>
#include <system_error>
#include <cstring>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace openkai2::achievements {

const Definition *find(const std::string &id) {
    for (const auto &definition : definitions)
        if (id == definition.id)
            return &definition;
    return nullptr;
}

unsigned total_points() {
    unsigned total = 0;
    for (const auto &definition : definitions)
        total += definition.points;
    return total;
}

unsigned Progress::points() const {
    unsigned total = 0;
    for (const auto &[id, stamp] : unlocked)
        if (const auto *definition = find(id))
            total += definition->points;
    return total;
}

unsigned Progress::count(const Definition &definition) const {
    const std::string id = definition.id;
    if (has(id))
        return definition.goal;
    if (id.rfind("wins_", 0) == 0 || id == "first_win")
        return std::min(wins, definition.goal);
    if (id == "battles_100")
        return std::min(battles, definition.goal);
    if (id == "online_10")
        return std::min(online_wins, definition.goal);
    return 0;
}

std::filesystem::path progress_path() { return data_directory() / "achievements.ini"; }

Progress load(const std::filesystem::path &file) {
    Progress progress;
    std::ifstream in(file);
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream row(line);
        std::string key;
        row >> key;
        if (key == "unlocked") {
            std::string id;
            int64_t stamp = 0;
            if (row >> id >> stamp && find(id))
                progress.unlocked[id] = stamp;
        } else if (key == "wins") {
            row >> progress.wins;
        } else if (key == "battles") {
            row >> progress.battles;
        } else if (key == "online_wins") {
            row >> progress.online_wins;
        }
    }
    return progress;
}

void save(const std::filesystem::path &file, const Progress &progress) {
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    const auto temporary = file.string() + ".tmp";
    {
        std::ofstream out(temporary, std::ios::trunc);
        out << "version 1\nwins " << progress.wins << "\nbattles " << progress.battles << "\nonline_wins " << progress.online_wins << '\n';
        for (const auto &[id, stamp] : progress.unlocked)
            out << "unlocked " << id << ' ' << stamp << '\n';
        if (!out)
            return;
    }
    std::filesystem::rename(temporary, file, error);
    if (error) {
        std::filesystem::remove(file, error);
        std::filesystem::rename(temporary, file, error);
    }
}

const char *game_name(Game game) {
    static constexpr const char *names[]{"Budokai 2", "Budokai 2.5", "Budokai 1", "Budokai 3", "Budokai 1.5"};
    return names[std::min(unsigned(game), 4u)];
}

unsigned disc_number(Game game) {
    return game == Game::budokai2 || game == Game::budokai25 ? 2u : game == Game::budokai1 || game == Game::budokai15 ? 1u : 3u;
}

int64_t circuit_week(int64_t stamp) { return (stamp + 3 * 86400) / 604800; }

const Drill &weekly_drill(Game game,int64_t week) {
    static constexpr Drill drills[]{
        {"SPTC","Square, Circle, Triangle, Cross",3,75},
        {"CSTP","Cross, Square, Triangle, Circle",4,100},
        {"TPSC","Triangle, Circle, Square, Cross",3,75},
        {"SCPS","Square, Cross, Circle, Square",5,125},
        {"CTSP","Cross, Triangle, Square, Circle",4,100},
        {"PSCT","Circle, Square, Cross, Triangle",5,125}
    };
    return drills[(uint64_t(week)+unsigned(game))%std::size(drills)];
}
const char *rank_title(unsigned xp) {
    return xp>=2000 ? "Supernova" : xp>=1000 ? "Nova" : xp>=500 ? "Pulsar" : xp>=200 ? "Comet" : "Spark";
}
const char *rarity(unsigned points) {
    return points>=45 ? "Legendary" : points>=25 ? "Rare" : points>=15 ? "Uncommon" : "Common";
}
bool DrillInput::sample(const Drill &drill,bool battle,uint16_t held,double now) {
    const unsigned edge=(held & ~held_) & 0xf000;
    held_=held;
    if (!battle || now-last_>1.0 || now<last_) step_=0;
    if (!battle || !edge) return false;
    last_=now;
    const char button=edge==0x8000 ? 'S' : edge==0x4000 ? 'C' : edge==0x2000 ? 'P' : edge==0x1000 ? 'T' : 0;
    if (button==drill.sequence[step_]) ++step_;
    else step_=button==drill.sequence[0] ? 1 : 0;
    if (step_<4) return false;
    step_=0;
    return true;
}
bool record_drill(CompanionProgress &p,Game game,int64_t week) {
    if (week<p.week) return false;
    if (week!=p.week) { p.week=week;p.weeklyCount=0;p.special=false; }
    const auto &d=weekly_drill(game,week);
    ++p.drills;
    if (p.weeklyCount>=d.goal) return false;
    if (++p.weeklyCount!=d.goal) return false;
    ++p.circuits;
    p.xp+=d.reward;
    return true;
}
namespace {
uint64_t mix(uint64_t value) {
    value ^= value >> 33;
    value *= 0xff51afd7ed558ccdull;
    value ^= value >> 33;
    value *= 0xc4ceb9fe1a85ec53ull;
    return value ^ (value >> 33);
}

template <size_t Count, size_t Pool>
std::array<const Challenge *, Count> choose(const Challenge (&pool)[Pool], uint64_t seed) {
    std::array<size_t, Pool> order{};
    for (size_t i = 0; i < Pool; ++i) order[i] = i;
    for (size_t i = Pool - 1; i > 0; --i) std::swap(order[i], order[size_t(mix(seed + i) % (i + 1))]);
    std::array<const Challenge *, Count> chosen{};
    size_t found = 0;
    for (size_t pass = 0; pass < 2 && found < Count; ++pass)
        for (size_t index : order) {
            const Challenge *candidate = &pool[index];
            if (found == Count) break;
            if (std::find(chosen.begin(), chosen.begin() + found, candidate) != chosen.begin() + found) continue;
            const bool repeated = std::any_of(chosen.begin(), chosen.begin() + found,
                                              [&](const Challenge *other) { return other->measure == candidate->measure; });
            if (pass == 0 && repeated) continue;
            chosen[found++] = candidate;
        }
    std::sort(chosen.begin(), chosen.end(), [](const Challenge *a, const Challenge *b) { return a->reward < b->reward; });
    return chosen;
}

bool roll(Period &period, int64_t id) {
    if (id < period.id) return false;
    if (id != period.id) period = Period{id, {}, 0};
    return true;
}

void count(Period &period, Measure measure, unsigned amount) {
    auto &value = period.counts[size_t(measure)];
    value = unsigned(std::min<uint64_t>(uint64_t(value) + amount, 100000000ull));
}

void civil(int64_t stamp, int64_t &year, unsigned &month) {
    const int64_t days = (stamp >= 0 ? stamp : stamp - 86399) / 86400 + 719468;
    const int64_t era = (days >= 0 ? days : days - 146096) / 146097;
    const int64_t day = days - era * 146097;
    const int64_t yoe = (day - day / 1460 + day / 36524 - day / 146096) / 365;
    const int64_t doy = day - (365 * yoe + yoe / 4 - yoe / 100);
    const int64_t mp = (5 * doy + 2) / 153;
    month = unsigned(mp < 10 ? mp + 3 : mp - 9);
    year = yoe + era * 400 + (month <= 2 ? 1 : 0);
}
}

int64_t challenge_month(int64_t stamp) {
    int64_t year = 0;
    unsigned month = 1;
    civil(stamp, year, month);
    return year * 12 + int64_t(month) - 1;
}

std::string month_name(int64_t month) {
    static constexpr const char *names[]{"January", "February", "March", "April", "May", "June",
                                         "July", "August", "September", "October", "November", "December"};
    const int64_t year = month >= 0 ? month / 12 : (month - 11) / 12;
    return std::string(names[size_t(month - year * 12)]) + " " + std::to_string(year);
}

const char *month_theme(int64_t month) {
    static constexpr const char *themes[]{"Saiyan Saga", "Namek Saga", "Android Saga", "Cell Games", "Majin Buu Saga", "World Tournament",
                                          "Otherworld", "Capsule Corp", "Kame House", "Snake Way", "The Lookout", "Hyperbolic Time Chamber"};
    return themes[size_t(((month % 12) + 12) % 12)];
}

std::array<const Challenge *, weekly_challenge_count> weekly_challenges(Game game, int64_t week) {
    return choose<weekly_challenge_count>(weekly_pool, mix(uint64_t(week) * 8u + unsigned(game)));
}

std::array<const Challenge *, monthly_challenge_count> monthly_challenges(Game game, int64_t month) {
    return choose<monthly_challenge_count>(monthly_pool, mix(uint64_t(month) * 8u + unsigned(game) + 0x6d6f6e7468ull));
}

unsigned weekly_value(const CompanionProgress &progress, const Challenge &challenge, int64_t week) {
    return progress.weekly.id == week ? std::min(progress.weekly.value(challenge.measure), challenge.goal) : 0u;
}

unsigned monthly_value(const CompanionProgress &progress, const Challenge &challenge, int64_t month) {
    return progress.monthly.id == month ? std::min(progress.monthly.value(challenge.measure), challenge.goal) : 0u;
}

int64_t challenge_day(int64_t stamp) { return (stamp >= 0 ? stamp : stamp - 86399) / 86400; }

const Challenge &daily_challenge(Game game, int64_t day) {
    return daily_pool[size_t(mix(uint64_t(day) * 8u + unsigned(game) + 0x646179ull) % std::size(daily_pool))];
}

unsigned daily_value(const CompanionProgress &progress, const Challenge &challenge, int64_t day) {
    return progress.daily.id == day ? std::min(progress.daily.value(challenge.measure), challenge.goal) : 0u;
}

bool daily_done(const CompanionProgress &progress, int64_t day) { return progress.daily.id == day && progress.daily.done; }

unsigned current_streak(const CompanionProgress &progress, int64_t day) {
    return progress.streak_day == day || progress.streak_day == day - 1 ? progress.daily_streak : 0u;
}

std::vector<Completion> record(CompanionProgress &progress, Game game, int64_t stamp, Measure measure, unsigned amount) {
    std::vector<Completion> out;
    if (!amount || measure >= Measure::count) return out;
    const int64_t week = circuit_week(stamp), month = challenge_month(stamp);
    const bool weekly = roll(progress.weekly, week), monthly = roll(progress.monthly, month);
    unsigned finishedWeekly = 0;
    const int64_t day = challenge_day(stamp);
    if (roll(progress.daily, day)) {
        count(progress.daily, measure, amount);
        const auto &fight = daily_challenge(game, day);
        if (!progress.daily.done && progress.daily.value(fight.measure) >= fight.goal) {
            progress.daily.done = 1;
            progress.xp += fight.reward;
            ++progress.daily_fights;
            progress.daily_streak = progress.streak_day == day - 1 ? progress.daily_streak + 1 : 1;
            progress.streak_day = day;
            progress.best_daily_streak = std::max(progress.best_daily_streak, progress.daily_streak);
            out.push_back({&fight, false, true});
        }
    }
    if (weekly) {
        count(progress.weekly, measure, amount);
        const auto board = weekly_challenges(game, week);
        for (size_t i = 0; i < board.size(); ++i) {
            const unsigned bit = 1u << i;
            if (progress.weekly.done & bit || progress.weekly.value(board[i]->measure) < board[i]->goal) continue;
            progress.weekly.done |= bit;
            progress.xp += board[i]->reward;
            ++progress.weekly_challenges;
            ++finishedWeekly;
            out.push_back({board[i], false});
        }
    }
    if (monthly) {
        count(progress.monthly, measure, amount);
        if (finishedWeekly) count(progress.monthly, Measure::challenges, finishedWeekly);
        const auto board = monthly_challenges(game, month);
        const unsigned all = (1u << board.size()) - 1u;
        for (size_t i = 0; i < board.size(); ++i) {
            const unsigned bit = 1u << i;
            if (progress.monthly.done & bit || progress.monthly.value(board[i]->measure) < board[i]->goal) continue;
            progress.monthly.done |= bit;
            progress.xp += board[i]->reward;
            ++progress.monthly_challenges;
            out.push_back({board[i], true});
            if (progress.monthly.done == all) ++progress.monthly_sweeps;
        }
    }
    return out;
}

unsigned CompanionProgress::value(const Definition &definition) const {
    if (std::strcmp(definition.id, "first_knockout") == 0 || std::strcmp(definition.id, "knockouts_25") == 0) return wins;
    if (std::strncmp(definition.id, "weekly_challenge", 16) == 0) return weekly_challenges;
    if (std::strcmp(definition.id, "monthly_challenge") == 0) return monthly_challenges;
    if (std::strcmp(definition.id, "monthly_sweep") == 0) return monthly_sweeps;
    if (std::strncmp(definition.id,"form_",5)==0) return drills;
    if (std::strcmp(definition.id,"weekly_three")==0) return circuits;
    if (std::strcmp(definition.id, "battle_time") == 0) return battle_seconds;
    if (std::strcmp(definition.id, "first_battle") == 0 || std::strcmp(definition.id, "ten_battles") == 0) return battles;
    return best_session;
}

std::filesystem::path companion_path(const std::string &profile, Game game) {
    if (profile.size() != 64 || profile.find_first_not_of("0123456789abcdef") != std::string::npos) return {};
    return data_directory() / "profiles" / profile / ("trophies-" + std::to_string(unsigned(game)) + ".txt");
}

CompanionProgress load_companion(const std::filesystem::path &file) {
    CompanionProgress progress;
    std::ifstream in(file);
    if (!(in >> progress.best_session >> progress.battles >> progress.battle_seconds)) return {};
    in >> progress.drills >> progress.circuits >> progress.xp >> progress.week >> progress.weeklyCount >> progress.wins >> progress.special;
    for (Period *period : {&progress.weekly, &progress.monthly}) {
        Period read;
        if (!(in >> read.id)) return progress;
        for (auto &value : read.counts) in >> value;
        if (!(in >> read.done)) return progress;
        *period = read;
    }
    in >> progress.weekly_challenges >> progress.monthly_challenges >> progress.monthly_sweeps;
    if (!in) {
        progress.weekly_challenges = progress.monthly_challenges = progress.monthly_sweeps = 0;
        return progress;
    }
    // Files from before daily fights end here.
    Period daily;
    if (!(in >> daily.id)) return progress;
    for (auto &value : daily.counts) in >> value;
    unsigned fights = 0, streak = 0, best = 0;
    int64_t streakDay = -1;
    if (!(in >> daily.done >> fights >> streak >> best >> streakDay)) return progress;
    progress.daily = daily;
    progress.daily_fights = fights;
    progress.daily_streak = streak;
    progress.best_daily_streak = std::max(best, streak);
    progress.streak_day = streakDay;
    return progress;
}

bool save_companion(const std::filesystem::path &file, const CompanionProgress &progress) {
    if (file.empty()) return false;
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    if (error) return false;
    auto temporary = file;
    temporary += ".tmp";
    std::ofstream out(temporary, std::ios::trunc);
    out << progress.best_session << ' ' << progress.battles << ' ' << progress.battle_seconds << ' ' << progress.drills << ' ' << progress.circuits << ' ' << progress.xp << ' ' << progress.week << ' ' << progress.weeklyCount << ' ' << progress.wins << ' ' << progress.special;
    for (const Period *period : {&progress.weekly, &progress.monthly}) {
        out << ' ' << period->id;
        for (const auto value : period->counts) out << ' ' << value;
        out << ' ' << period->done;
    }
    out << ' ' << progress.weekly_challenges << ' ' << progress.monthly_challenges << ' ' << progress.monthly_sweeps;
    out << ' ' << progress.daily.id;
    for (const auto value : progress.daily.counts) out << ' ' << value;
    out << ' ' << progress.daily.done << ' ' << progress.daily_fights << ' ' << progress.daily_streak << ' '
        << progress.best_daily_streak << ' ' << progress.streak_day << '\n';
    out.close();
    if (!out) return false;
#ifdef _WIN32
    return MoveFileExW(temporary.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
#else
    std::filesystem::rename(temporary, file, error);
    return !error;
#endif
}

std::vector<const Definition *> CompanionTracker::update(double seconds, bool battle) {
    const auto before = progress_;
    seconds = std::clamp(seconds, 0.0, 0.25);
    session_ += seconds;
    progress_.best_session = std::max(progress_.best_session, unsigned(std::min(session_, 1200.0)));
    if (battle) {
        active_battle_ += seconds;
        quiet_ = 0;
        if (!counted_ && active_battle_ >= 1.0) {
            counted_ = true;
            if (progress_.battles < 10u) ++progress_.battles;
        }
        battle_time_ += seconds;
        if (battle_time_ >= 1.0) {
            if (progress_.battle_seconds < 300u) ++progress_.battle_seconds;
            battle_time_ -= 1.0;
        }
    } else {
        quiet_ += seconds;
        if (quiet_ >= 2.0) {
            counted_ = false;
            active_battle_ = 0;
        }
    }
    std::vector<const Definition *> unlocked;
    for (const auto &definition : companion_definitions)
        if (before.value(definition) < definition.goal && progress_.value(definition) >= definition.goal)
            unlocked.push_back(&definition);
    return unlocked;
}

void Tracker::unlock(const char *id, int64_t stamp, std::vector<const Definition *> &out) {
    if (progress_.has(id))
        return;
    progress_.unlocked[id] = stamp;
    if (const auto *definition = find(id))
        out.push_back(definition);
}

std::vector<const Definition *> Tracker::update(const speedrun::GuestState &state, double now, bool online, int64_t stamp) {
    std::vector<const Definition *> out;
    if (state.dragon_world && !dragon_world_)
        unlock("dragon_world", stamp, out);
    dragon_world_ = state.dragon_world;
    if (state.credits && !credits_)
        unlock("credits", stamp, out);
    credits_ = state.credits;
    if (state.champion && !champion_)
        unlock("champion", stamp, out);
    champion_ = state.champion;

    if (state.battle && !state.battle_over && !live_ && state.health_known && state.player_max > 0) {
        live_ = true;
        started_ = now;
        player_max_ = state.player_max;
        opponent_max_ = state.opponent_max;
        lowest_ = state.player_health;
        battle_cpu_ = cpu_;
        cpu_known_ = cpu_ > 0;
        trailing_ = false;
    }
    if (live_ && state.battle && state.health_known) {
        if (cpu_known_)
            battle_cpu_ = std::min(battle_cpu_, cpu_);
        else if (cpu_ > 0 && now - started_ < 2.0) {
            battle_cpu_ = cpu_;
            cpu_known_ = true;
        }
    }
    if (live_ && state.battle && state.health_known) {
        player_ = state.player_health;
        opponent_ = state.opponent_health;
        reason_ = state.reason;
        lowest_ = std::min(lowest_, player_);
        if (player_max_ > 0 && opponent_max_ > 0 && player_ > 0 && player_ < player_max_ * 0.25f && opponent_ > opponent_max_ * 0.75f)
            trailing_ = true;
    }
    if (live_ && (state.battle_over || !state.battle)) {
        live_ = false;
        int result = 0;
        if (player_ <= 0)
            result = -1;
        else if (opponent_ <= 0)
            result = 1;
        else if (reason_ == speedrun::timeout_reason)
            result = player_ < opponent_ ? -1 : player_ > opponent_ ? 1 : 0;
        if (result != 0) {
            ++progress_.battles;
            ++session_battles_;
            if (session_battles_ >= 20)
                unlock("marathon", stamp, out);
            if (session_battles_ >= 50)
                unlock("marathon_50", stamp, out);
            if (progress_.battles >= 100)
                unlock("battles_100", stamp, out);
            streak_ = result > 0 ? streak_ + 1 : 0;
            if (streak_ >= 5)
                unlock("streak", stamp, out);
        }
        if (result > 0) {
            ++progress_.wins;
            unlock("first_win", stamp, out);
            if (progress_.wins >= 10)
                unlock("wins_10", stamp, out);
            if (progress_.wins >= 50)
                unlock("wins_50", stamp, out);
            if (progress_.wins >= 200)
                unlock("wins_200", stamp, out);
            if (progress_.wins >= 500)
                unlock("wins_500", stamp, out);
            if (lowest_ >= player_max_ && player_max_ > 0)
                unlock("flawless", stamp, out);
            if (player_max_ > 0 && player_ < player_max_ * 0.1f)
                unlock("comeback", stamp, out);
            if (reason_ == speedrun::timeout_reason && opponent_ > 0)
                unlock("time_up", stamp, out);
            if (player_max_ > 0 && player_ < player_max_ * 0.02f)
                unlock("by_a_thread", stamp, out);
            if (now - started_ < 20.0)
                unlock("quick_win", stamp, out);
            if (now - started_ < 10.0)
                unlock("lightning", stamp, out);
            if (lost_last_)
                unlock("rematch", stamp, out);
            const double taken = now - started_;
            const bool flawless = lowest_ >= player_max_ && player_max_ > 0;
            if (battle_cpu_ >= 4) {
                unlock("z4_win", stamp, out);
                if (taken < 20.0)
                    unlock("z4_quick", stamp, out);
            }
            if (battle_cpu_ >= 6) {
                unlock("z6_win", stamp, out);
                if (flawless)
                    unlock("z6_flawless", stamp, out);
                if (player_max_ > 0 && player_ < player_max_ * 0.1f)
                    unlock("z6_comeback", stamp, out);
            }
            flawless_streak_ = flawless ? flawless_streak_ + 1 : 0;
            if (flawless_streak_ >= 3)
                unlock("flawless_3", stamp, out);
            if (player_max_ > 0 && lowest_ >= player_max_ * 0.75f)
                unlock("iron_wall", stamp, out);
            if (trailing_)
                unlock("turnaround", stamp, out);
            if (taken < 6.0)
                unlock("blitz", stamp, out);
            if (reason_ == speedrun::timeout_reason && opponent_ > 0 && player_max_ > 0 && player_ - opponent_ < player_max_ * 0.05f)
                unlock("photo_finish", stamp, out);
            if (online) {
                if (flawless)
                    unlock("online_flawless", stamp, out);
                if (++online_streak_ >= 3)
                    unlock("online_streak", stamp, out);
                ++progress_.online_wins;
                unlock("online_win", stamp, out);
                if (progress_.online_wins >= 10)
                    unlock("online_10", stamp, out);
            }
        }
        if (result < 0) {
            flawless_streak_ = 0;
            if (online)
                online_streak_ = 0;
        }
        if (result != 0)
            lost_last_ = result < 0;
    }
    return out;
}

std::vector<const Definition *> Tracker::challenges(unsigned weekly, unsigned monthly, unsigned sweeps, int64_t stamp) {
    std::vector<const Definition *> out;
    if (weekly >= 1) unlock("weekly_challenge", stamp, out);
    if (weekly >= 10) unlock("weekly_challenge_10", stamp, out);
    if (monthly >= 1) unlock("monthly_challenge", stamp, out);
    if (sweeps >= 1) unlock("monthly_sweep", stamp, out);
    return out;
}

std::vector<const Definition *> Tracker::finished(const Run &run, int64_t stamp) {
    using speedrun::Category;
    std::vector<const Definition *> out;
    if (run.category == Category::off)
        return out;
    unlock("speed_finish", stamp, out);
    if (speedrun::tournament(run.category))
        unlock("speed_tournament", stamp, out);
    if (run.category == Category::any || run.category == Category::new_game_plus || run.category == Category::new_game_plus_very_hard ||
        run.category == Category::all_dragonballs)
        unlock("speed_story", stamp, out);
    if (run.category == Category::hercule_only)
        unlock("speed_hercule", stamp, out);
    if (run.permadeath)
        unlock("speed_permadeath", stamp, out);
    if (run.cpu >= 4)
        unlock("speed_z_level", stamp, out);
    if (run.verified)
        unlock("speed_clean", stamp, out);
    if (run.personal_best)
        unlock("speed_record", stamp, out);
    if (run.losses == 0)
        unlock("clean_sweep", stamp, out);
    return out;
}

}
