// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>

namespace openkai2 {

inline constexpr std::array<const char *, 36> fighter_names = {
    "Goku", "Kid Gohan", "Teen Gohan", "Vegeta", "Krillin", "Trunks", "Piccolo", "Tien", "Yamcha", "Raditz",
    "Nappa", "Captain Ginyu", "Recoome", "Zarbon", "Dodoria", "Frieza", "Android 16", "Android 17", "Android 18",
    "Android 19", "Cell", "Hercule", "Saibaman", "Cell Jr.", "Great Saiyaman", "Dr. Gero", "Goten", "Kid Trunks",
    "Gohan", "Majin Buu", "Super Buu", "Kid Buu", "Dabura", "Videl", "Majin Vegeta", "Supreme Kai"};
inline constexpr unsigned fighter_count = unsigned(fighter_names.size());
// Fighter mastery: online matches played while a fighter is your main, in five ranks.
inline constexpr std::array<unsigned, 5> mastery_steps = {5, 15, 40, 100, 250};
inline constexpr std::array<const char *, 6> mastery_names = {"Novice", "Adept", "Expert", "Veteran", "Master", "Grandmaster"};
inline constexpr unsigned mastery_rank(unsigned matches) {
    unsigned rank = 0;
    for (const unsigned step : mastery_steps) if (matches >= step) ++rank;
    return rank;
}
// How far you are from the last rank to the next, from 0 to 1; 1 at Grandmaster.
inline constexpr double mastery_progress(unsigned matches) {
    const unsigned rank = mastery_rank(matches);
    if (rank >= mastery_steps.size()) return 1.0;
    const unsigned from = rank ? mastery_steps[rank - 1] : 0u, to = mastery_steps[rank];
    return double(matches - from) / double(to - from);
}
inline constexpr std::array<const char *, 8> region_names = {"North America East", "North America West", "South America", "Europe",
                                                            "Africa", "Middle East", "Asia", "Oceania"};
inline constexpr unsigned region_count = unsigned(region_names.size());
inline constexpr std::array<const char *, 4> playstyle_names = {"Casual", "Competitive", "Learning", "Speedrunner"};
inline constexpr unsigned playstyle_count = unsigned(playstyle_names.size());
inline constexpr std::array<const char *, 16> frame_names = {
    "Wave Glass", "Diffraction", "Silver Brackets", "Amber Lattice",
    "Twin Flare", "Gold Filaments", "Rose Refraction", "Star Diadem",
    "Prism Wave", "Ember Current", "Jade Aurora", "Comet Trace",
    "Star Atlas", "Cobalt Facets", "Nova Crown", "Diamond Dust"};
inline constexpr unsigned frame_count = unsigned(frame_names.size());
inline constexpr std::array<const char *, 16> backdrop_names = {
    "Blue Wave", "Midnight Clusters", "Violet Andromeda", "Rose Dust",
    "Jade Curtains", "Gilded Spiral", "Crimson Filaments", "Glacier Bloom",
    "Iris Wave", "Milky Way", "Amber Starfield", "Chromatic Stream",
    "Magenta Burst", "Opal Nebula", "Icefall", "Copper Veil"};
inline constexpr unsigned backdrop_count = unsigned(backdrop_names.size());
struct TitleChoice {
    const char *name;
    unsigned level;
    int achievement;
};
inline constexpr int developer_title = -2;
inline constexpr std::array<TitleChoice, 41> title_choices = {{
    {"No title", 0, -1}, {"Earthling", 1, -1}, {"Martial Artist", 2, -1}, {"Turtle School", 3, -1},
    {"Crane School", 3, -1}, {"Z Fighter", 5, -1}, {"Saiyan Warrior", 8, -1}, {"Namekian Sage", 8, -1},
    {"Super Saiyan", 12, -1}, {"Capsule Corp Ace", 12, -1}, {"World Champion", 0, 11}, {"Saga Hero", 0, 10},
    {"Untouchable", 0, 4}, {"Hercule's Rival", 0, 12}, {"Legendary Super Saiyan", 40, -1}, {"Prince of All Saiyans", 60, -1},
    {"Turtle Hermit", 10, -1}, {"Kaio-ken Master", 15, -1}, {"Fusion Warrior", 20, -1}, {"Elite Saiyan", 25, -1},
    {"Super Saiyan 2", 30, -1}, {"Mystic Warrior", 35, -1}, {"Guardian of Earth", 45, -1}, {"Super Saiyan 3", 50, -1},
    {"Kami's Successor", 70, -1}, {"Grandmaster", 80, -1}, {"Speed Demon", 0, 14}, {"No Second Chances", 0, 17},
    {"Beyond the Limit", 0, 18}, {"Record Breaker", 0, 19}, {"Unstoppable Force", 0, 22}, {"Online Contender", 0, 27},
    {"Limit Breaker", 0, 30}, {"Ultra Instinct", 0, 31}, {"Against All Odds", 0, 32}, {"Perfect Form", 0, 34},
    {"Online Rampage", 0, 40},
    {"OpenKai2 Developer", 0, developer_title}, {"Lead Developer", 0, developer_title}, {"Grand Kai of Code", 0, developer_title},
    {"Bug Slayer", 0, developer_title},
}};
inline constexpr unsigned title_count = unsigned(title_choices.size());
struct FrameColor {
    const char *name;
    unsigned char r, g, b;
};
inline constexpr std::array<FrameColor, 16> frame_colors = {{
    {"Frame's own colors", 0, 0, 0}, {"Gold", 255, 204, 64}, {"Silver", 214, 222, 236}, {"Super Saiyan Blue", 40, 180, 250},
    {"Namek green", 90, 210, 110}, {"Kaio-ken red", 250, 70, 50}, {"Rose", 255, 90, 170}, {"Frieza purple", 170, 100, 240},
    {"Ki white", 250, 250, 255}, {"Capsule blue", 70, 120, 230}, {"Majin pink", 255, 130, 200}, {"Ember orange", 255, 140, 40},
    {"Wave ice", 151, 210, 248}, {"Prism lilac", 174, 151, 239},
    {"Orbit copper", 230, 157, 119}, {"Strata jade", 125, 190, 156},
}};
inline constexpr unsigned frame_color_count = unsigned(frame_colors.size());
// Trophy seals: a laurel and medallion around the portrait, each earned with one built-in trophy (achievement index).
struct TrophySeal {
    const char *name;
    int achievement;
    unsigned char r, g, b;
};
inline constexpr std::array<TrophySeal, 7> trophy_seals = {{
    {"No seal", -1, 0, 0, 0}, {"Tournament Laurel", 11, 255, 204, 72}, {"Saga Crest", 10, 255, 146, 60},
    {"Speedster Wreath", 16, 96, 214, 255}, {"Unstoppable Crown", 22, 255, 96, 72}, {"Ultra Halo", 31, 210, 226, 255},
    {"Full Moon Seal", 45, 236, 222, 172},
}};
inline constexpr unsigned trophy_seal_count = unsigned(trophy_seals.size());

}
