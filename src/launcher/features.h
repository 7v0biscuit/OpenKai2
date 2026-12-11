// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <cstddef>
#include <string_view>

namespace openkai2::launcher {

// Optional launcher features that each have one switch in Settings > Launcher.
// The first option is always the default; values are saved as "feature <key> <index>".
struct FeatureSwitch {
    std::string_view key;
    const wchar_t *label, *terms, *hint;
    std::array<const wchar_t *, 4> options;
    unsigned count;
};

inline constexpr FeatureSwitch feature_switches[]{
    {"continue_tile", L"CONTINUE TILE", L"continue resume last game home tile wave",
     L"Show a Continue item first in the Game column that picks up your last game.",
     {L"Shown", L"Hidden"}, 2},
    {"game_backdrops", L"GAME BACKDROPS", L"game backdrop sky tint colour color per game home wave",
     L"Tint the home sky with each game's own colour while it is selected.",
     {L"Tinted", L"Off"}, 2},
    {"rivals", L"RIVALS", L"rival rivals opponent head to head matches together",
     L"Mark players you have fought three or more times as rivals, with your match count.",
     {L"Shown", L"Hidden"}, 2},
    {"game_presets", L"GAME DISPLAY PRESETS", L"per game settings preset display graphics resolution renderer each game",
     L"Keep separate display and graphics choices for each game, switched in when you pick or play it.",
     {L"Shared", L"Per game"}, 2},
    {"menu_sounds", L"MENU SOUNDS", L"menu sounds sound effects click navigation audio beep",
     L"Play soft sounds as you move, choose and go back in the launcher.",
     {L"On", L"Off"}, 2},
    {"whats_new", L"WHAT'S NEW", L"what's new whats new release notes update changelog version",
     L"After the launcher updates, show a notice once with a link to that version's notes.",
     {L"Shown", L"Hidden"}, 2},
    {"info_bar", L"INFO BAR", L"info bar battery power friends online status header clock",
     L"Show how many friends are online and your battery level under the clock on the home screen.",
     {L"Shown", L"Hidden"}, 2},
};

inline constexpr std::size_t feature_count = sizeof(feature_switches) / sizeof(feature_switches[0]);

inline constexpr std::size_t feature_index(std::string_view key) {
    for (std::size_t i = 0; i < feature_count; ++i)
        if (feature_switches[i].key == key) return i;
    return feature_count;
}

}
