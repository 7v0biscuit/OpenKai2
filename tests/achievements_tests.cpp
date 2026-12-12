// SPDX-License-Identifier: GPL-3.0-only
#include "achievements.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>

namespace {
using namespace openkai2;
void require(bool passed, const std::string &message) {
    if (!passed)
        throw std::runtime_error(message);
}
speedrun::GuestState fighting(float player, float opponent, float max = 100.0f) {
    speedrun::GuestState state;
    state.battle = true;
    state.health_known = true;
    state.player_health = player;
    state.opponent_health = opponent;
    state.player_max = max;
    state.opponent_max = max;
    return state;
}
speedrun::GuestState over(float player, float opponent, uint32_t reason = 0) {
    auto state = fighting(player, opponent);
    state.battle_over = true;
    state.reason = reason;
    return state;
}
std::set<std::string> ids(const std::vector<const achievements::Definition *> &list) {
    std::set<std::string> out;
    for (const auto *definition : list)
        out.insert(definition->id);
    return out;
}
std::set<std::string> fight(achievements::Tracker &tracker, float start, float end, float opponent, double seconds,
                            bool online = false, uint32_t reason = 0, double at = 0) {
    tracker.update(fighting(start, 100.0f), at, online, 1);
    tracker.update(fighting(end, opponent), at + seconds * 0.5, online, 1);
    return ids(tracker.update(over(end, opponent, reason), at + seconds, online, 1));
}
}

int main() {
    try {
        std::set<std::string> unique;
        for (const auto &definition : achievements::definitions) {
            require(unique.insert(definition.id).second, "Two achievements share an id");
            require(definition.points > 0 && definition.goal > 0 && *definition.title && *definition.description,
                    "An achievement is missing its title, description, points or goal");
        }
        require(achievements::total_points() > 100, "The built-in set is too small");

        achievements::Tracker tracker;
        auto first = fight(tracker, 100.0f, 100.0f, 0.0f, 12.0);
        require(first.count("first_win") && first.count("flawless") && first.count("quick_win"),
                "A quick flawless first win did not unlock its achievements");
        require(tracker.progress().wins == 1 && tracker.progress().battles == 1, "The win was not counted");
        auto again = fight(tracker, 100.0f, 100.0f, 0.0f, 12.0);
        require(again.empty(), "An achievement unlocked twice");

        auto loss = fight(tracker, 100.0f, 0.0f, 50.0f, 40.0);
        require(loss.empty() && tracker.progress().wins == 2 && tracker.progress().battles == 3, "A loss was counted as a win");
        auto comeback = fight(tracker, 100.0f, 5.0f, 0.0f, 60.0);
        require(comeback.count("rematch") && comeback.count("comeback") && !comeback.count("flawless") && !comeback.count("quick_win"),
                "A close win after a loss did not unlock Rematch and Never Give Up");

        auto timeout = fight(tracker, 100.0f, 60.0f, 30.0f, 99.0, false, speedrun::timeout_reason);
        require(timeout.count("time_up"), "A time-out win did not unlock Time's Up");
        auto draw = fight(tracker, 100.0f, 50.0f, 50.0f, 99.0, false, speedrun::timeout_reason);
        require(draw.empty(), "A drawn time-out counted as a win");

        auto online = fight(tracker, 100.0f, 80.0f, 0.0f, 30.0, true);
        require(online.count("online_win"), "An online win did not unlock Online Debut");

        for (int i = 0; i < 6; ++i)
            fight(tracker, 100.0f, 80.0f, 0.0f, 30.0);
        require(tracker.progress().has("wins_10"), "Ten wins did not unlock Saiyan Pride");

        speedrun::GuestState world;
        world.dragon_world = true;
        require(ids(tracker.update(world, 0, false, 1)).count("dragon_world"), "Starting Dragon World did not unlock");
        world.credits = true;
        require(ids(tracker.update(world, 0, false, 1)).count("credits"), "Reaching the credits did not unlock");
        speedrun::GuestState tournament;
        tournament.champion = true;
        require(ids(tracker.update(tournament, 0, false, 1)).count("champion"), "Winning the World Tournament did not unlock");

        require(tracker.progress().online_wins == 1, "Online wins were not counted");
        require(tracker.progress().has("streak"), "Five wins in a row did not unlock On a Roll");
        auto blink = fight(tracker, 100.0f, 1.0f, 0.0f, 8.0);
        require(blink.count("lightning") && blink.count("by_a_thread"), "An eight second win on 1% health did not unlock its achievements");

        achievements::Run run;
        require(tracker.finished(run, 1).empty(), "A run with speedrun mode off unlocked something");
        run.category = speedrun::Category::tournament_novice;
        auto sprint = ids(tracker.finished(run, 1));
        require(sprint.count("speed_finish") && sprint.count("speed_tournament") && !sprint.count("speed_story") && !sprint.count("speed_record"),
                "A tournament speedrun unlocked the wrong achievements");
        run.category = speedrun::Category::hercule_only;
        run.permadeath = true;
        run.cpu = 4;
        run.verified = true;
        run.personal_best = true;
        auto champ = ids(tracker.finished(run, 1));
        require(champ.count("speed_hercule") && champ.count("speed_permadeath") && champ.count("speed_z_level") && champ.count("speed_clean") &&
                    champ.count("speed_record") && !champ.count("speed_finish"),
                "A Hercule Only permadeath Z4 record did not unlock its achievements");
        run.category = speedrun::Category::new_game_plus;
        require(ids(tracker.finished(run, 1)).count("speed_story"), "A New Game+ speedrun did not unlock Saga Speedster");

        achievements::Tracker skill;
        skill.set_cpu(6);
        auto z6 = fight(skill, 100.0f, 100.0f, 0.0f, 5.0);
        require(z6.count("z4_win") && z6.count("z6_win") && z6.count("z6_flawless") && z6.count("z4_quick") && z6.count("blitz") &&
                    z6.count("iron_wall") && !z6.count("z6_comeback"),
                "A five second flawless Z6 win did not unlock its skill achievements");
        fight(skill, 100.0f, 100.0f, 0.0f, 30.0);
        require(fight(skill, 100.0f, 100.0f, 0.0f, 30.0).count("flawless_3"), "Three flawless wins in a row did not unlock Perfect Form");
        skill.set_cpu(0);
        skill.update(fighting(100.0f, 100.0f), 0, false, 1);
        skill.set_cpu(6);
        skill.update(fighting(100.0f, 60.0f), 3, false, 1);
        auto late = ids(skill.update(over(100.0f, 0.0f), 4, false, 1));
        require(!late.count("z4_win") && !late.count("z6_win"), "Raising the Z level partway through a fight counted as a Z6 win");
        skill.set_cpu(6);
        skill.update(fighting(100.0f, 100.0f), 10, false, 1);
        skill.update(fighting(20.0f, 90.0f), 20, false, 1);
        auto turned = ids(skill.update(over(8.0f, 0.0f), 40, false, 1));
        require(turned.count("turnaround") && turned.count("z6_comeback") && !turned.count("iron_wall"),
                "Winning from a quarter of health against a healthy opponent did not unlock Turn the Tables");
        auto photo = fight(skill, 100.0f, 52.0f, 50.0f, 99.0, false, speedrun::timeout_reason);
        require(photo.count("photo_finish"), "A two point time-out win did not unlock Photo Finish");
        for (int i = 0; i < 2; ++i)
            fight(skill, 100.0f, 100.0f, 0.0f, 30.0, true);
        auto rampage = fight(skill, 100.0f, 90.0f, 0.0f, 30.0, true);
        require(skill.progress().has("online_flawless") && rampage.count("online_streak"),
                "Online skill achievements did not unlock");
        achievements::Run clean;
        clean.category = speedrun::Category::any;
        require(ids(skill.finished(clean, 1)).count("clean_sweep"), "A speedrun without a loss did not unlock Clean Sweep");

        for (unsigned mode=0;mode<5;++mode) {
            using namespace achievements;
            const auto game=Game(mode);
            CompanionProgress career;
            for (int week=2040;week<2046;++week) {
                const auto &drill=weekly_drill(game,week);
                const auto startingXp=career.xp;
                DrillInput input;
                double clock=0;
                for (unsigned attempt=0;attempt<=drill.goal;++attempt) {
                    for (unsigned step=0;step<4;++step) {
                        const auto button=drill.sequence[step];
                        const uint16_t mask=button=='S'?0x8000:button=='C'?0x4000:button=='P'?0x2000:0x1000;
                        input.sample(drill,true,0,clock+=.05);
                        require(input.sample(drill,true,mask,clock+=.05)==(step==3),"Drill sequence did not match the displayed week");
                        require(!input.sample(drill,true,mask,clock+=.05),"Holding a button repeated a drill");
                    }
                    require(record_drill(career,game,week)==(attempt+1==drill.goal),"Incorrect weekly payout");
                }
                require(career.xp==startingXp+drill.reward,"XP was awarded twice for a weekly circuit");
            }
        }
        {
            using namespace achievements;
            const int64_t december = 1796515200, january = 1798761600;
            require(challenge_month(december) == 2026 * 12 + 11 && challenge_month(january) == 2027 * 12, "Challenge months follow the UTC calendar");
            require(month_name(challenge_month(december)) == "December 2026" && month_name(challenge_month(-1)) == "December 1969", "Month names are wrong");
            std::set<std::string> boards;
            for (unsigned mode = 0; mode < 5; ++mode)
                for (int64_t month = challenge_month(december); month < challenge_month(december) + 12; ++month) {
                    const auto board = monthly_challenges(Game(mode), month);
                    std::string key;
                    for (const auto *challenge : board) {
                        require(challenge && *challenge->description, "Monthly challenges need descriptions");
                        require(std::count(board.begin(), board.end(), challenge) == 1, "A monthly challenge repeated on the same board");
                        key += challenge->id;
                    }
                    boards.insert(key);
                    const auto weekly = weekly_challenges(Game(mode), month);
                    std::set<Measure> measures;
                    for (const auto *challenge : weekly) measures.insert(challenge->measure);
                    require(measures.size() == weekly.size(), "A weekly board repeats the same kind of goal");
                }
            require(boards.size() > 12, "Monthly challenges do not rotate");
            CompanionProgress career;
            const auto board = monthly_challenges(Game::budokai1, challenge_month(december));
            unsigned monthlyDone = 0, weeklyDone = 0, dailyDone = 0, rewards = 0;
            for (Measure measure : {Measure::knockouts, Measure::battles, Measure::battle_seconds, Measure::play_seconds, Measure::drills, Measure::circuits})
                for (const auto &done : record(career, Game::budokai1, december, measure, 20000)) {
                    (done.daily ? dailyDone : done.monthly ? monthlyDone : weeklyDone) += 1;
                    rewards += done.challenge->reward;
                }
            require(dailyDone == 1 && career.daily_fights == 1 && career.daily_streak == 1, "The daily fight pays once");
            require(weeklyDone == weekly_challenge_count && career.weekly_challenges == weekly_challenge_count, "Every weekly challenge pays once");
            require(monthlyDone == monthly_challenge_count && career.monthly_sweeps == 1 && career.xp == rewards, "Every monthly challenge pays once");
            require(record(career, Game::budokai1, december + 60, Measure::knockouts, 50).empty(), "A finished challenge paid again");
            for (const auto *challenge : board) require(monthly_value(career, *challenge, challenge_month(december)) == challenge->goal, "Monthly progress is not capped at its goal");
            require(monthly_value(career, *board[0], challenge_month(january)) == 0, "Monthly progress leaked into the next month");
            require(record(career, Game::budokai1, december - 40 * 86400, Measure::knockouts, 99).empty() && career.monthly.id == challenge_month(december),
                    "A clock set back reopened an old month");
            record(career, Game::budokai1, january, Measure::knockouts, 1);
            require(career.monthly.id == challenge_month(january) && career.monthly.value(Measure::knockouts) == 1 && career.monthly.done == 0,
                    "A new month did not start fresh");
            const auto periodFile = std::filesystem::temp_directory_path() / "openkai2-challenge-test.txt";
            require(save_companion(periodFile, career), "Challenge progress did not save");
            const auto loaded = load_companion(periodFile);
            require(loaded.monthly.id == career.monthly.id && loaded.monthly.counts == career.monthly.counts && loaded.weekly.done == career.weekly.done &&
                        loaded.weekly_challenges == career.weekly_challenges && loaded.monthly_sweeps == 1,
                    "Challenge progress did not round-trip");
            require(loaded.daily.id == career.daily.id && loaded.daily.counts == career.daily.counts && loaded.daily_fights == career.daily_fights &&
                        loaded.daily_streak == career.daily_streak && loaded.streak_day == career.streak_day,
                    "Daily fight progress did not round-trip");
            {
                // A streak grows on consecutive days, survives until the end of the next day, and restarts after a missed day.
                CompanionProgress days;
                const int64_t start = 1700000000;
                auto fight = [&](int64_t stamp) {
                    const auto &goal = daily_challenge(Game::budokai1, challenge_day(stamp));
                    return record(days, Game::budokai1, stamp, goal.measure, goal.goal);
                };
                for (int i = 0; i < 3; ++i) require(fight(start + i * 86400).size() >= 1, "A daily fight did not complete");
                require(days.daily_streak == 3 && days.best_daily_streak == 3, "Three days in a row did not make a streak of three");
                require(current_streak(days, challenge_day(start + 3 * 86400)) == 3, "A streak ended before the next day was over");
                require(current_streak(days, challenge_day(start + 4 * 86400)) == 0, "A missed day kept the streak");
                fight(start + 5 * 86400);
                require(days.daily_streak == 1 && days.best_daily_streak == 3, "A streak did not restart after a missed day");
                require(daily_done(days, challenge_day(start + 5 * 86400)) && !daily_done(days, challenge_day(start + 6 * 86400)), "Daily state leaked into the next day");
                std::set<std::string> picks;
                for (int64_t day = 0; day < 40; ++day) picks.insert(daily_challenge(Game::budokai2, day).id);
                require(picks.size() > 2, "Daily fights do not rotate");
            }
            std::filesystem::remove(periodFile);
            CompanionProgress older;
            older.xp = 7;
            require(save_companion(periodFile, older), "Old progress did not save");
            {
                std::ofstream trim(periodFile, std::ios::trunc);
                trim << "60 1 30 2 0 7 2900 0 0 0\n";
            }
            const auto upgraded = load_companion(periodFile);
            require(upgraded.xp == 7 && upgraded.monthly.id == -1 && upgraded.weekly_challenges == 0, "Progress saved before challenges did not load");
            std::filesystem::remove(periodFile);
            Tracker challengeTracker;
            const auto earned = ids(challengeTracker.challenges(10, 1, 1, 5));
            require(earned.count("weekly_challenge_10") && earned.count("monthly_sweep") && challengeTracker.challenges(10, 1, 1, 6).empty(),
                    "Budokai 2 challenge achievements did not unlock exactly once");
        }
        speedrun::GuestState idle;
        require(tracker.update(idle, 0, false, 1).empty(), "An idle frame unlocked something");
        speedrun::GuestState unknown = fighting(0.0f, 0.0f, 0.0f);
        unknown.health_known = false;
        tracker.update(unknown, 0, false, 1);
        unknown.battle_over = true;
        require(tracker.update(unknown, 0, false, 1).empty(), "A battle without health data unlocked something");

        const auto root = std::filesystem::temp_directory_path() / "openkai2-achievement-tests";
        std::filesystem::remove_all(root);
        const auto file = root / "achievements.ini";
        achievements::save(file, tracker.progress());
        const auto read = achievements::load(file);
        require(read.unlocked == tracker.progress().unlocked && read.wins == tracker.progress().wins &&
                    read.battles == tracker.progress().battles && read.online_wins == tracker.progress().online_wins && read.points() == tracker.progress().points(),
                "Achievement progress did not round-trip");
        require(read.count(*achievements::find("wins_50")) == read.wins, "Win progress toward Elite Warrior is wrong");
        achievements::CompanionTracker companion({});
        std::set<std::string> unlocked;
        for (int i=0;i<240;++i) {
            const auto frame=ids(companion.update(0.25,i<220));
            unlocked.insert(frame.begin(),frame.end());
        }
        require(unlocked.count("first_session") && unlocked.count("first_battle") && companion.progress().battles==1,
                "Companion trophies count play time and sustained entries without repeating in a battle");
        const auto companionFile=root/"companion.txt";
        require(achievements::save_companion(companionFile,companion.progress()) &&
                achievements::load_companion(companionFile).best_session==60,
                "Companion trophy counters survive restart");
        require(achievements::disc_number(achievements::Game::budokai15)==1 &&
                achievements::disc_number(achievements::Game::budokai25)==3,
                "Variants use their actual discs for RetroAchievements set browsing");
        std::filesystem::remove_all(root);
        std::cout << "Achievement tests passed." << std::endl;
        return 0;
    } catch (const std::exception &problem) {
        std::cerr << "::error title=Achievements::" << problem.what() << std::endl;
        return 1;
    }
}
