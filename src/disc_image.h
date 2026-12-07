// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace openkai2 {

inline constexpr const char* retail_elf_sha256 =
    "431568221bb744a6affc47dc91144b24892839d4d1ab8236bee1e03d83e6b898";

struct DiscFile {
    std::filesystem::path path;
    uint64_t size;
    std::string sha256;
};

struct DiscMount {
    std::filesystem::path root;
    std::filesystem::path executable;
    std::string image_sha256;
    std::vector<DiscFile> files;
    uint64_t bytes_verified = 0;
    size_t files_repaired = 0;
};

inline constexpr const char* budokai3_elf_sha256 =
    "c9e0dc83c434edd6021d88ab38f1b5d2c3cdc2f34e4f438c658e34259699d1b1";
inline constexpr const char* budokai1_elf_sha256 =
    "d1bb8ab8063ae97ec05fa2fe52f173b8d944805e500094ed1082b8176dc4bd9b";

struct DiscOptions {
    std::string expected_executable_sha256 = retail_elf_sha256;
    std::string executable_name = "SLUS_207.79";
    std::string game_name = "Budokai 2";
    std::function<void(const std::string&)> progress;
};

struct IsoEntry {
    std::filesystem::path path;
    uint32_t sector;
    uint64_t size;
    bool directory;
    std::array<uint8_t,7> recording_date{};
    uint8_t flags=0;
    std::string identifier;
    uint64_t record_offset=0;
    bool multi_extent=false;
};

class IsoIndex {
    std::filesystem::path image_;
    std::vector<IsoEntry> entries_;
    std::map<std::string, size_t> lookup_;
public:
    explicit IsoIndex(const std::filesystem::path& image);
    const IsoEntry* find(std::string relative_path) const;
    const std::vector<IsoEntry>& entries() const { return entries_; }
    static std::optional<std::string> key(std::string relative_path);
};

DiscMount prepare_disc(const std::filesystem::path& image,
                       const std::filesystem::path& cache,
                       const DiscOptions& options = {});

bool recomplauncher_data();
std::filesystem::path data_directory();
std::filesystem::path default_cache_directory();
std::filesystem::path memory_card_directory(const DiscMount& disc);
std::string sha256_file(const std::filesystem::path& file);
std::string sha256_text(const std::string& text);

}
