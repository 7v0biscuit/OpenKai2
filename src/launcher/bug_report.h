#pragma once

#include <algorithm>
#include <cctype>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

// Builds the text that goes into a local bug report. Nothing here sends anything anywhere:
// the launcher writes the report to a zip on this computer and the player decides who sees it.
namespace openkai2::launcher::report {

inline bool starts_with(std::string_view text, std::string_view lead) {
    return text.size() >= lead.size() && text.compare(0, lead.size(), lead) == 0;
}

// Replaces every quoted value on a settings line with a placeholder.
inline std::string mask_quoted(std::string_view line) {
    std::string out;
    out.reserve(line.size());
    for (size_t i = 0; i < line.size(); ++i) {
        if (line[i] != '"') {
            out.push_back(line[i]);
            continue;
        }
        size_t end = i + 1;
        while (end < line.size() && line[end] != '"') {
            if (line[end] == '\\' && end + 1 < line.size()) ++end;
            ++end;
        }
        const bool empty = end == i + 1;
        out += empty ? "\"\"" : "\"[text]\"";
        i = std::min(end, line.size() - 1);
    }
    return out;
}

// Returns settings.ini with sign-in tokens, online keys, room passwords, addresses, friends,
// notes, profile details and file paths removed, keeping the options that help find a bug.
inline std::string redact_settings(std::string_view text) {
    static constexpr std::string_view removed[] = {"online", "retroachievements", "profile_", "saved_profile"};
    static constexpr std::string_view paths[] = {"iso", "import_iso", "budokai1_iso", "game_cover", "home_music_file"};
    static constexpr std::string_view kept[] = {"renderer", "game_preset"};
    std::string out;
    size_t begin = 0;
    while (begin <= text.size()) {
        const auto end = text.find('\n', begin);
        auto line = text.substr(begin, end == std::string_view::npos ? text.size() - begin : end - begin);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        const auto keyEnd = line.find(' ');
        const auto key = line.substr(0, keyEnd);
        std::string lower(key);
        std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        const bool secret = std::any_of(std::begin(removed), std::end(removed),
                                        [&](std::string_view lead) { return starts_with(lower, lead); }) ||
                            lower.find("token") != std::string::npos || lower.find("password") != std::string::npos;
        if (line.empty()) {
        } else if (secret) {
            out.append(key).append(" [removed]");
        } else if (std::find(std::begin(paths), std::end(paths), lower) != std::end(paths)) {
            out.append(key).append(line.find("\"\"") != std::string_view::npos || keyEnd == std::string_view::npos ? " [empty]" : " [set]");
        } else if (lower == "game_tile_cover") {
            const auto value = line.find('"');
            out.append(line.substr(0, value == std::string_view::npos ? line.size() : value)).append("[set]");
        } else if (std::find(std::begin(kept), std::end(kept), lower) != std::end(kept)) {
            out.append(line);
        } else {
            out += mask_quoted(line);
        }
        if (!line.empty()) out.push_back('\n');
        if (end == std::string_view::npos) break;
        begin = end + 1;
    }
    return out;
}

// Replaces each private folder (such as the Windows user folder) with a neutral marker,
// matching letters in any case and either kind of slash.
inline std::string scrub_folders(std::string text, const std::vector<std::pair<std::string, std::string>> &folders) {
    const auto same = [](char a, char b) {
        if ((a == '\\' || a == '/') && (b == '\\' || b == '/')) return true;
        return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
    };
    for (const auto &[folder, marker] : folders) {
        if (folder.size() < 3) continue;
        for (size_t at = 0; at + folder.size() <= text.size();) {
            if (std::equal(folder.begin(), folder.end(), text.begin() + std::ptrdiff_t(at), same)) {
                text.replace(at, folder.size(), marker);
                at += marker.size();
            } else {
                ++at;
            }
        }
    }
    return text;
}

// Keeps the end of a long log, starting on a whole line, so the newest lines survive.
inline std::string tail(std::string text, size_t limit) {
    if (text.size() <= limit) return text;
    auto start = text.size() - limit;
    const auto line = text.find('\n', start);
    if (line != std::string::npos && line + 1 < text.size()) start = line + 1;
    return "[earlier lines left out]\n" + text.substr(start);
}

} // namespace openkai2::launcher::report
