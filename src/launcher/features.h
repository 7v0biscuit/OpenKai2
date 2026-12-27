// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <cstddef>
#include <string_view>

namespace openkai2::launcher {

struct FeatureSwitch {
    std::string_view key;
    const wchar_t *label, *terms, *hint;
    std::array<const wchar_t *, 4> options;
    unsigned count;
    bool slider = false;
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
     L"After the launcher updates, show a summary once and link to the full release notes.",
     {L"Shown", L"Hidden"}, 2},
    {"info_bar", L"INFO BAR", L"info bar battery power friends online status header clock",
     L"Show online friends and the connected controller’s battery status under the home clock.",
     {L"Shown", L"Hidden"}, 2},
    {"reduce_motion", L"LAUNCHER MOTION", L"reduced motion animation static accessibility",
     L"Keep launcher backgrounds and public portraits still, and turn off animated page transitions.",
     {L"Animated", L"Reduced motion"}, 2},
    {"status_colors", L"STATUS COLORS", L"color colour blind accessibility status palette contrast",
     L"Use blue for available and amber for busy, with text labels in Friends.",
     {L"Standard", L"Blue and amber"}, 2},
    {"high_contrast", L"INTERFACE CONTRAST", L"text colors high contrast accessibility",
     L"Darken the XMB sky and panels and lighten labels, separators and focus outlines.",
     {L"Theme default", L"High contrast"}, 2},
    {"seasonal_sky", L"SEASONAL SKY", L"snow fireworks december new year anniversary seasonal holidays halloween spring petals summer fireflies",
     L"Add seasonal lights to the home sky: snow in December, spring petals in April, summer fireflies, autumn embers before Halloween, fireworks on New Year's Day and the project's anniversary, and a greeting on holidays.",
     {L"Off", L"On"}, 2},
    {"profile_sky", L"PROFILE BANNER COLORS", L"match theme to profile card banner tint appearance",
     L"Use the active profile's saved banner as the color palette for the launcher sky and panels.",
     {L"Launcher theme", L"Match profile banner"}, 2},
    {"wave_height", L"WAVE HEIGHT", L"wave height amplitude editor live preview",
     L"Adjust the vertical sweep of the background strands.", {}, 5, true},
    {"wave_speed", L"WAVE SPEED", L"wave speed animation editor live preview",
     L"Adjust how fast the background strands drift.", {}, 5, true},
    {"wave_glow", L"WAVE GLOW", L"wave glow brightness editor live preview",
     L"Adjust how brightly the background strands glow.", {}, 5, true},
    {"star_density", L"STAR DENSITY", L"star density particles editor live preview",
     L"Adjust the number of stars in the background.", {}, 5, true},
    {"game_controls", L"GAME CONTROL PRESETS", L"per game control presets keyboard controller bindings",
     L"Remember separate keyboard and gamepad bindings for each game. The launcher loads them when you pick a game from Play.",
     {L"Shared", L"Per game"}, 2},
    {"text_size", L"INTERFACE TEXT SIZE", L"larger text font accessibility captions labels",
     L"Enlarge launcher labels, menu controls and captions.",
     {L"Standard", L"Larger"}, 2},
    {"coldboot", L"STARTUP WAVE", L"coldboot startup intro chime wave",
     L"Show a short wave animation and play a soft chime when the launcher opens. Press any button to skip.",
     {L"Off", L"On"}, 2},
    {"quick_menu", L"IN-GAME QUICK MENU", L"quick menu in game guide screenshot quit launcher overlay",
     L"Add Screenshot, Launcher and Quit game keys to the Guide while a game is open (Ctrl+Shift+G). Screenshots go to Pictures\\OpenKai2.",
     {L"Off", L"On"}, 2},
    {"controller_glyphs", L"CONTROLLER BUTTON HINTS", L"gamepad hints controller icons xbox playstation keyboard glyphs",
     L"Switch from keyboard hints to your preferred controller symbols when you use the controller.",
     {L"Xbox", L"PlayStation", L"Keyboard only"}, 3},
    {"home_music", L"HOME MUSIC", L"home music ambient audio soundtrack wav mp3 loop",
     L"Play an ambient loop, your own WAV or MP3, or the soundtrack from your Budokai discs in the launcher. It pauses while you are in a game or another window and picks up where it left off. Use Choose audio to change the file.",
     {L"Off", L"Ambient", L"Custom audio", L"Game soundtrack"}, 4},
    {"music_tabs", L"MUSIC ON TABS", L"home music ambient audio every tab page background keep playing",
     L"Keep the launcher music going on every tab, or play it on Home only and pause it on other tabs.",
     {L"Every tab", L"Home only"}, 2},
    {"startup_track", L"PLAY TRACK AT STARTUP", L"coldboot launch intro soundtrack audio",
     L"Play the opening of your Home track at sign-in or when the launcher starts on another page.",
     {L"Home only", L"Also at startup"}, 2},
    {"clean_feed", L"CLEAN GAME CAPTURE", L"clean feed stream record guide launcher notifications popups",
     L"Keep the in-game Guide and launcher desktop alerts off screen while a game is open. Alerts stay in Notifications.",
     {L"Off", L"On"}, 2},
};

inline constexpr std::size_t feature_count = sizeof(feature_switches) / sizeof(feature_switches[0]);

inline constexpr std::size_t feature_index(std::string_view key) {
    for (std::size_t i = 0; i < feature_count; ++i)
        if (feature_switches[i].key == key) return i;
    return feature_count;
}

}
