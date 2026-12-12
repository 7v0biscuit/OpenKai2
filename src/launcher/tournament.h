#pragma once
// A local single elimination bracket for couch tournaments. Nothing here goes online.
#include <cstddef>
#include <sstream>
#include <string>
#include <vector>

namespace openkai2::launcher::bracket {

inline constexpr std::size_t min_players = 2, max_players = 16, name_limit = 24;

struct Bracket {
    // Round one in order, padded to a power of two; an empty slot is a bye.
    std::vector<std::string> slots;
    // One pick per match per round: -1 none, 0 top, 1 bottom.
    std::vector<std::vector<int>> picks;

    std::size_t rounds() const {
        std::size_t count = 0;
        for (std::size_t size = slots.size(); size > 1; size /= 2) ++count;
        return count;
    }
    std::size_t matches(std::size_t round) const { return slots.size() >> (round + 1); }
    std::string player(std::size_t round, std::size_t match, int side) const {
        if (round == 0) return slots.at(match * 2 + std::size_t(side));
        return winner(round - 1, match * 2 + std::size_t(side));
    }
    // A bye sends the other player through; a match with two players waits for a pick.
    std::string winner(std::size_t round, std::size_t match) const {
        const auto top = player(round, match, 0), bottom = player(round, match, 1);
        if (top.empty() || bottom.empty()) return round == 0 ? (top.empty() ? bottom : top) : std::string();
        const int pick = picks.at(round).at(match);
        return pick == 0 ? top : pick == 1 ? bottom : std::string();
    }
    bool open(std::size_t round, std::size_t match) const {
        return !player(round, match, 0).empty() && !player(round, match, 1).empty();
    }
    // Picks or clears a winner. Later picks that relied on the old winner are cleared too.
    bool choose(std::size_t round, std::size_t match, int side) {
        if (round >= rounds() || match >= matches(round) || side < 0 || side > 1 || !open(round, match)) return false;
        auto &pick = picks[round][match];
        pick = pick == side ? -1 : side;
        for (std::size_t later = round + 1, index = match / 2; later < rounds(); ++later, index /= 2) picks[later][index] = -1;
        return true;
    }
    std::string champion() const { return rounds() ? winner(rounds() - 1, 0) : std::string(); }
    std::size_t entrants() const {
        std::size_t count = 0;
        for (const auto &slot : slots) count += !slot.empty();
        return count;
    }
};

inline std::string trim(const std::string &value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    return value.substr(first, value.find_last_not_of(" \t\r\n") - first + 1);
}

// Names separated by commas or new lines. Blank names are skipped; long names are cut on a character boundary.
inline std::vector<std::string> parse_names(const std::string &text) {
    std::vector<std::string> names;
    std::string current;
    const auto finish = [&] {
        auto name = trim(current);
        current.clear();
        if (name.empty() || names.size() >= max_players) return;
        if (name.size() > name_limit) {
            std::size_t cut = name_limit;
            while (cut > 0 && (static_cast<unsigned char>(name[cut]) & 0xC0) == 0x80) --cut;
            name = trim(name.substr(0, cut));
        }
        names.push_back(name);
    };
    for (const char c : text) {
        if (c == ',' || c == '\n') finish();
        else current += c;
    }
    finish();
    return names;
}

// Pairs the first name with the last and so on, so any byes go to the first names and no match has two byes.
inline Bracket make(const std::vector<std::string> &names) {
    Bracket made;
    if (names.size() < min_players || names.size() > max_players) return made;
    std::size_t size = 2;
    while (size < names.size()) size *= 2;
    made.slots.assign(size, {});
    for (std::size_t i = 0; i < size / 2; ++i) {
        made.slots[i * 2] = names[i];
        if (size - 1 - i < names.size()) made.slots[i * 2 + 1] = names[size - 1 - i];
    }
    for (std::size_t round = 0; round < made.rounds(); ++round) made.picks.emplace_back(made.matches(round), -1);
    return made;
}

inline std::string save(const Bracket &bracket) {
    std::ostringstream out;
    out << "openkai2_bracket 1\n";
    for (const auto &slot : bracket.slots) out << "slot " << (slot.empty() ? std::string("-") : "+" + slot) << '\n';
    for (std::size_t round = 0; round < bracket.picks.size(); ++round)
        for (std::size_t match = 0; match < bracket.picks[round].size(); ++match)
            if (bracket.picks[round][match] >= 0) out << "pick " << round << ' ' << match << ' ' << bracket.picks[round][match] << '\n';
    return out.str();
}

inline Bracket load(const std::string &text) {
    std::istringstream in(text);
    std::string line;
    if (!std::getline(in, line) || trim(line) != "openkai2_bracket 1") return {};
    Bracket read;
    std::vector<std::vector<int>> picks;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("slot ", 0) == 0) {
            const auto value = line.substr(5);
            if (read.slots.size() >= max_players) return {};
            read.slots.push_back(value.size() > 1 && value[0] == '+' ? value.substr(1, name_limit) : std::string());
        } else if (line.rfind("pick ", 0) == 0) {
            std::istringstream row(line.substr(5));
            std::size_t round = 0, match = 0;
            int side = -1;
            if (row >> round >> match >> side) picks.push_back({int(round), int(match), side});
        }
    }
    const auto count = read.slots.size();
    if (count < 2 || (count & (count - 1)) != 0 || read.entrants() < min_players) return {};
    for (std::size_t round = 0; round < read.rounds(); ++round) read.picks.emplace_back(read.matches(round), -1);
    for (const auto &pick : picks) {
        const auto round = std::size_t(pick[0]), match = std::size_t(pick[1]);
        if (round < read.rounds() && match < read.matches(round) && (pick[2] == 0 || pick[2] == 1) && read.open(round, match))
            read.picks[round][match] = pick[2];
    }
    return read;
}

} // namespace openkai2::launcher::bracket
