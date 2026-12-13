// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "dev_identity.h"
#include <array>

namespace openkai2 {

inline constexpr std::array<const char *, 36> fighter_names = {
    "Goku", "Kid Gohan", "Teen Gohan", "Vegeta", "Krillin", "Trunks", "Piccolo", "Tien", "Yamcha", "Raditz",
    "Nappa", "Captain Ginyu", "Recoome", "Zarbon", "Dodoria", "Frieza", "Android 16", "Android 17", "Android 18",
    "Android 19", "Cell", "Hercule", "Saibaman", "Cell Jr.", "Great Saiyaman", "Dr. Gero", "Goten", "Kid Trunks",
    "Gohan", "Majin Buu", "Super Buu", "Kid Buu", "Dabura", "Videl", "Majin Vegeta", "Supreme Kai"};
inline constexpr unsigned fighter_count = unsigned(fighter_names.size());
inline constexpr std::array<unsigned, 5> mastery_steps = {5, 15, 40, 100, 250};
inline constexpr std::array<const char *, 6> mastery_names = {"Novice", "Adept", "Expert", "Veteran", "Master", "Grandmaster"};
inline constexpr unsigned mastery_rank(unsigned matches) {
    unsigned rank = 0;
    for (const unsigned step : mastery_steps) if (matches >= step) ++rank;
    return rank;
}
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
inline constexpr unsigned public_frame_count=16;
inline constexpr unsigned exclusive_frames_per_role=3;
inline constexpr std::array<const char *, 31> frame_names = {
    "Solar Orbit", "Supernova", "Corona", "Prominence",
    "Binary Stars", "Comet Trail", "Pulsar", "Shockwave",
    "Star Atlas", "Starfall", "Nebula Halo", "Solar Wind",
    "Stardust Disk", "Nova Crown", "Galactic Arms", "Diamond Dust",
    "Helios Command", "Blueprint Citadel", "Founder Nova",
    "Violet Broadcast", "Amethyst Echo", "Orchid Lens",
    "Crimson Premiere", "Scarlet Signal", "Redshift Archive",
    "Jade Sentinel", "Tidal Beacon", "Verdigris Ward",
    "Lime Circuit", "Emerald Trail", "Ion Surge"};
inline constexpr unsigned frame_count = unsigned(frame_names.size());
static_assert(frame_count==public_frame_count+exclusive_frames_per_role*std::size(identity::all_tags));
inline constexpr std::optional<identity::Tag> frame_role(unsigned frame) {
    if (frame<public_frame_count || frame>=frame_count)
        return std::nullopt;
    return identity::all_tags[(frame-public_frame_count)/exclusive_frames_per_role];
}
inline constexpr bool frame_allowed(unsigned frame,std::optional<identity::Tag> role) {
    return frame<frame_count && (frame<public_frame_count || (role &&
        (*role==identity::Tag::developer || frame_role(frame)==role)));
}
inline constexpr unsigned visible_frame(unsigned frame,std::optional<identity::Tag> role) {
    return frame_allowed(frame,role) ? frame : frame<frame_count ? frame%public_frame_count : 0u;
}
inline constexpr std::array<const char *, 16> backdrop_names = {
    "Solar Orbit", "Supernova", "Corona", "Solar Prominence",
    "Nova Remnant", "Stellar Nursery", "Binary Dance", "Comet Pass",
    "Pulsar Beam", "Milky Way", "Spiral Galaxy", "Rose Nebula",
    "Shockwave", "Starfall", "Solar Wind", "Star Cluster"};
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
enum class SealEmblem : unsigned char { none, trophy, crest, comet, crown, halo, moon, flame, star, bolt, shield, wings, gem, gravity, belt, dragon_ball };
struct TrophySeal {
    const char *name;
    int achievement;
    unsigned char r, g, b;
    SealEmblem emblem;
};
inline constexpr std::array<TrophySeal, 16> trophy_seals = {{
    {"No seal", -1, 0, 0, 0, SealEmblem::none},
    {"Tournament Laurel", 11, 255, 204, 72, SealEmblem::trophy},
    {"Saga Crest", 10, 255, 146, 60, SealEmblem::crest},
    {"Speedster Wreath", 16, 96, 214, 255, SealEmblem::comet},
    {"Unstoppable Crown", 22, 255, 96, 72, SealEmblem::crown},
    {"Ultra Halo", 31, 210, 226, 255, SealEmblem::halo},
    {"Full Moon Seal", 45, 236, 222, 172, SealEmblem::moon},
    {"Legendary Aura", 3, 112, 236, 132, SealEmblem::flame},
    {"Contender Star", 27, 96, 176, 255, SealEmblem::star},
    {"Rampage Bolt", 40, 255, 132, 60, SealEmblem::bolt},
    {"Untouchable Shield", 39, 88, 228, 206, SealEmblem::shield},
    {"Perfect Form Wings", 34, 228, 214, 255, SealEmblem::wings},
    {"Limit Breaker Gem", 30, 255, 92, 150, SealEmblem::gem},
    {"Gravity Chamber Rings", 28, 168, 150, 255, SealEmblem::gravity},
    {"Champ's Belt", 21, 255, 200, 90, SealEmblem::belt},
    {"Four Star Seal", 32, 255, 162, 44, SealEmblem::dragon_ball},
}};
inline constexpr unsigned trophy_seal_count = unsigned(trophy_seals.size());
static_assert(trophy_seal_count <= 16);

}
