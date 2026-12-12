// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace openkai2::mods {

struct ModInfo {
    std::filesystem::path folder;
    std::string id;
    std::string name, author, version, description;
    bool enabled = true;
    size_t replaced_files = 0, archive_entries = 0;
};

struct ModProfile {
    static constexpr size_t max_profiles = 24, max_entries = 512;
    struct Entry {
        std::string id;
        bool enabled;
    };
    std::string name;
    std::vector<Entry> entries;
};
bool valid_mod_profile(const ModProfile &profile);
size_t apply_mod_profile(std::vector<ModInfo> &installed, const ModProfile &profile);

std::filesystem::path default_mods_directory();
std::vector<ModInfo> scan_mods(const std::filesystem::path &directory);
void save_load_order(const std::filesystem::path &directory, const std::vector<ModInfo> &mods);
std::vector<std::filesystem::path> enabled_mod_folders(const std::filesystem::path &directory);
std::filesystem::path create_mod(const std::filesystem::path &directory, const std::string &name,
                                 const std::string &author, const std::string &description);
void rename_mod(const std::filesystem::path &folder, const std::string &name);
void delete_mod(const std::filesystem::path &directory, const std::string &id);
inline constexpr const char *reports_folder = "reports";

}
