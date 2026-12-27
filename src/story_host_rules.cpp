// SPDX-License-Identifier: GPL-3.0-only
#include "story_host.h"
#include "input_bindings.h"
#include <cstring>
#include <algorithm>
#include <sstream>
#include <stdexcept>

namespace openkai2::story_host {
namespace {
constexpr unsigned boot_wait = 90u, open_wait = 30u, pulse_period = 24u, pulse_frames = 6u;

bool pulse(unsigned frames, unsigned wait) {
    return frames >= wait && frames % pulse_period < pulse_frames;
}
}

Step advance(Stage stage, const View &view, unsigned frames, bool wanted) {
    Step step{stage};
    switch (stage) {
    case Stage::off:
        break;
    case Stage::booting:
        if (view.title || view.menu) step.stage = Stage::parked;
        else if (pulse(frames, boot_wait)) step.press = input::pad_masks[input::Start];
        break;
    case Stage::parked:
        if (wanted) step.stage = Stage::opening;
        break;
    case Stage::opening:
        if (view.dragon_world) step.stage = Stage::story;
        else if (view.press_start && !view.title && pulse(frames, 0)) step.press = input::pad_masks[input::Start];
        else if (view.menu && pulse(frames, open_wait)) step.press = input::pad_masks[input::Cross];
        break;
    case Stage::story:
        if ((view.menu || view.title || view.press_start) && !view.dragon_world) {
            step.stage = Stage::parked;
            step.announce = true;
        }
        break;
    }
    return step;
}

Trays read_trays(const uint8_t *memory, size_t bytes) {
    Trays trays;
    if (!memory || bytes < size_t(tray_skills) + tray_cell_count * tray_skill_slots * 2u || bytes < size_t(tray_cells) + tray_cell_count * 2u)
        return trays;
    for (uint32_t cell = 0; cell < tray_cell_count; ++cell) {
        int16_t character = 0;
        std::memcpy(&character, memory + tray_cells + cell * 2u, 2);
        if (character < 0) break;
        std::vector<int16_t> skills;
        for (uint32_t slot = 0; slot < tray_skill_slots; ++slot) {
            int16_t skill = 0;
            std::memcpy(&skill, memory + tray_skills + (cell * tray_skill_slots + slot) * 2u, 2);
            if (skill > 0) skills.push_back(skill);
        }
        if (!skills.empty() && !trays.count(character)) trays.emplace(character, std::move(skills));
    }
    return trays;
}

std::string format_trays(const Trays &trays) {
    std::string text = "trays";
    for (const auto &[character, skills] : trays) {
        if (skills.empty()) continue;
        text += ' ' + std::to_string(character) + '=';
        for (size_t i = 0; i < skills.size() && i < tray_skill_slots; ++i) text += (i ? "." : "") + std::to_string(skills[i]);
    }
    return text;
}

std::optional<Trays> parse_trays(const std::string &line) {
    std::istringstream words(line);
    std::string word;
    if (!(words >> word) || word != "trays") return std::nullopt;
    Trays trays;
    while (words >> word) {
        const auto equals = word.find('=');
        if (equals == std::string::npos || equals == 0) return std::nullopt;
        std::vector<int16_t> skills;
        int character = 0;
        try {
            size_t used = 0;
            character = std::stoi(word.substr(0, equals), &used);
            if (used != equals || character < 0 || character > 0x7fff) return std::nullopt;
            size_t at = equals + 1;
            while (at < word.size()) {
                const size_t end = std::min(word.find('.', at), word.size());
                const int skill = std::stoi(word.substr(at, end - at), &used);
                if (used != end - at || skill <= 0 || skill > 0x7fff || skills.size() >= tray_skill_slots) return std::nullopt;
                skills.push_back(int16_t(skill));
                at = end + 1;
            }
        } catch (const std::exception &) {
            return std::nullopt;
        }
        if (skills.empty()) return std::nullopt;
        trays[int16_t(character)] = std::move(skills);
    }
    return trays;
}

}
