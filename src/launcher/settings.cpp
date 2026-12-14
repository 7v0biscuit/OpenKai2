// SPDX-License-Identifier: GPL-3.0-only
#include "launcher/settings.h"
#include "launcher/layout.h"
#include "speedrun.h"
#include "speedrun_images.h"
#include "disc_image.h"
#include "launcher/paths.h"
#include "profile_choices.h"
#include "online.h"
#include <array>
#include <atomic>
#include <memory>
#include <system_error>
#include <tuple>
#include <map>
#include <algorithm>
#include <cctype>
#include <set>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <chrono>
#include <random>
#include <thread>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace openkai2::launcher {
SplitAppearance split_appearance(const Settings& settings, const std::string& run, const std::filesystem::path& image_directory) {
    SplitAppearance result;
    size_t start = 0;
    while (start <= settings.overlaySplitNames.size() && result.names.size() < 256) {
        const auto end = settings.overlaySplitNames.find(',', start);
        const auto name = settings.overlaySplitNames.substr(start, end == std::string::npos ? end : end-start);
        const auto first = name.find_first_not_of(" \t"), last = name.find_last_not_of(" \t");
        result.names.push_back(first == std::string::npos ? std::string() : name.substr(first,last-first+1));
        if (end == std::string::npos) break;
        start = end + 1;
    }
    while (!result.names.empty() && result.names.back().empty()) result.names.pop_back();
    for (const auto& style : settings.splitStyles) {
        if (style.run != run || style.index >= 256 || !speedrun::valid_image_file(style.image)) continue;
        if (result.names.size() <= style.index) result.names.resize(style.index+1);
        if (result.images.size() <= style.index) result.images.resize(style.index+1);
        result.names[style.index] = style.name;
        result.images[style.index] = style.image.empty() ? std::filesystem::path() : image_directory/style.image;
    }
    return result;
}

std::filesystem::path textures_directory() {
    return data_directory() / "textures";
}
std::optional<unsigned> gameplay_named(const std::string &name) {
    static const std::array<const char *, 5> names{"budokai2", "budokai25", "budokai1", "budokai3", "budokai15"};
    for (unsigned i = 0; i < names.size(); ++i)
        if (name == names[i]) return i;
    return std::nullopt;
}
std::string clip_utf8(const std::string& value,size_t limit) {
    std::string clean;
    for (const unsigned char c : value) if (c>=32 && c!=127) clean.push_back(char(c));
    if (clean.size()<=limit) return clean;
    size_t end=limit;
    while (end>0 && (static_cast<unsigned char>(clean[end])&0xC0)==0x80) --end;
    return clean.substr(0,end);
}
std::filesystem::path settings_path() {
    return data_directory() / "settings.ini";
}
std::optional<size_t> active_profile_index(const Settings& settings) {
    const auto count=std::min(settings.onlineProfiles.size(),settings.onlineKeys.size());
    if (settings.onlineName.empty()) return std::nullopt;
    for (size_t i=0;i<count;++i) {
        if (settings.onlineProfiles[i]!=settings.onlineName) continue;
        const auto& key=settings.onlineKeys[i];
        if (key.size()==64 && std::all_of(key.begin(),key.end(),[](unsigned char c){return std::isxdigit(c)!=0;}))
            return i;
    }
    return std::nullopt;
}

void create_first_profile(Settings& settings,const std::string& name) {
    if (!settings.onlineProfiles.empty())
        throw std::runtime_error("A local profile already exists. Use Manage profiles in the launcher to make changes.");
    if (name.empty() || name.size()>24 || name.front()==' ' || name.back()==' ' ||
        std::any_of(name.begin(),name.end(),[](unsigned char c){return c<32 || c==127 || c=='[' || c==']';}) ||
        !std::any_of(name.begin(),name.end(),[](unsigned char c){return std::isalnum(c) || c>=128;}))
        throw std::runtime_error("Choose a profile name of up to 24 UTF-8 bytes with at least one letter or number.");
    std::random_device entropy;
    constexpr char digits[]="0123456789abcdef";
    std::string key;
    key.reserve(64);
    for (int i=0;i<32;++i) {
        const auto byte=entropy()&255u;
        key.push_back(digits[byte>>4]);
        key.push_back(digits[byte&15u]);
    }
    settings.onlineProfiles={name};
    settings.onlineKeys={std::move(key)};
    settings.onlineName=name;
}

std::string current_renderer(const std::string& renderer) {
    return renderer == "auto" || renderer == "gpu" || renderer == "opengl" ? "d3d12" : renderer;
}

void reset_game_display(Settings& s) {
    const Settings defaults;
    s.fps = defaults.fps; s.width = defaults.width; s.height = defaults.height; s.windowMode = defaults.windowMode;
    s.antialiasing = defaults.antialiasing; s.textureFilter = defaults.textureFilter; s.upscaler = defaults.upscaler;
    s.aspect = defaults.aspect; s.internalScale = defaults.internalScale; s.hdTextures = defaults.hdTextures;
    s.vsync = defaults.vsync; s.renderer = defaults.renderer; s.highFrameRate = defaults.highFrameRate;
    s.imageEffect = defaults.imageEffect; s.colorCorrection = defaults.colorCorrection; s.hudLayout = defaults.hudLayout;
    s.brightness = defaults.brightness; s.runAhead = defaults.runAhead; s.randomizer = defaults.randomizer;
    s.permadeath = defaults.permadeath; s.cpuDifficulty = defaults.cpuDifficulty; s.ps2LoadTimes = defaults.ps2LoadTimes;
    s.fpsCounter = defaults.fpsCounter; s.audio = defaults.audio; s.volume = defaults.volume;
    s.gamePresets = defaults.gamePresets; s.displayGame = s.gameplay < s.gamePresets.size() ? s.gameplay : 0;
}

void validate_settings(const Settings &s) {
    if (s.fps > 240 || s.width < 640 || s.width > 7680 || s.height < 448 || s.height > 4320 ||
        s.windowMode > 1 || s.antialiasing > 5 || s.textureFilter > 2 || s.upscaler > 7 ||
        s.aspect > 3 || s.internalScale > 4 || s.hdTextures > 4 || s.volume > 100 || s.cpuDifficulty > 6 || s.windowWidth < 0 || s.windowHeight < 0 ||
        s.windowWidth > 32768 || s.windowHeight > 32768 || s.updateChannel > 1 || s.speedrun >= speedrun::category_count || s.overlayItems > speedrun::overlay_all || s.overlayCorner > 3 ||
        s.overlaySize > 3 || s.overlayBackground > 4 || s.overlayMargin > 2 || s.overlayShape > 1 || s.overlayTitle.size() > 192 || s.overlaySplitNames.size() > 2400 || s.overlaySplits > 3 || s.overlayDecimals > 3 ||
        std::any_of(s.overlayColors.begin(), s.overlayColors.end(), [](unsigned c) { return c >= speedrun::overlay_color_count; }) || (s.renderer != "vulkan" && s.renderer != "d3d12" && s.renderer != "cpu"))
        throw std::runtime_error("Invalid graphics settings");
    if (s.raUser.size() > 64 || s.raToken.size() > 128 || s.raUser.find_first_of("\r\n") != std::string::npos || s.raToken.find_first_of("\r\n") != std::string::npos)
        throw std::runtime_error("Invalid RetroAchievements sign-in");
    if (s.onlinePort < 1 || s.onlinePort > 65535 || s.onlineDelay > 8 || s.runAhead > 2 || s.highFrameRate < 1 || s.highFrameRate > 4 || s.imageEffect > 6 || s.colorCorrection > 5 || s.hudLayout > 1 || s.brightness > 3 || s.onlineVisibility > 2 || s.onlineKeys.size() > 32 || s.onlineName.size() > 64 ||
        s.onlineAddress.size() > 255 || s.onlineRoom.size() > 64 || s.onlinePassword.size() > 64 ||
        s.onlineLobby.size() > 255 || s.onlineProfiles.size() > 32 || s.onlineRoomFilter > 2 || s.onlinePlayerFilter > 3 || s.homeFriendScope > 3)
        throw std::runtime_error("Invalid online settings");
    if (s.launcherTheme >= theme_count || s.launcherAccent >= accent_count || s.startPage > 1 || s.lastPage >= tab_count || s.launcherInterface > 1 || s.waveSky > 11 || s.waveBallStars < 1 || s.waveBallStars > 7 || s.launcherClock > 3 || s.waveRibbons > 4 || s.waveTemplate >= ui::waveTemplates.size() ||
        !valid_tab_order(s.tabOrder, s.hiddenTabs) || !valid_custom_colors(s.launcherColors) ||
        std::any_of(s.waveCustomSky.begin(), s.waveCustomSky.end(), [](int32_t value) { return value < -1 || value > 0xffffff; }))
        throw std::runtime_error("Invalid launcher appearance settings");
    for (const auto& cover : s.gameCovers)
        if (!cover.empty() && !speedrun::valid_image_file(cover))
            throw std::runtime_error("Invalid game tile cover");
    for (const auto& preset : s.controlPresets)
        if (preset && !input::valid(*preset))
            throw std::runtime_error("Invalid per-game control bindings");
    if (s.backupInterval > 2) throw std::runtime_error("Invalid backup interval");
    if (s.modProfiles.size() > mods::ModProfile::max_profiles)
        throw std::runtime_error("Too many mod profiles");
    std::set<std::string> modProfileNames;
    for (const auto &profile : s.modProfiles)
        if (!mods::valid_mod_profile(profile) || !modProfileNames.insert(profile.name).second)
            throw std::runtime_error("Invalid mod profile");
    std::set<std::string> profileIds;
    if (s.profileStyles.size() > 32) throw std::runtime_error("Too many profile appearances");
    for (const auto& style : s.profileStyles) {
        if (style.id.size()!=64 || !std::all_of(style.id.begin(),style.id.end(),[](unsigned char c){return std::isxdigit(c)!=0;}) ||
            !profileIds.insert(style.id).second || style.accent>=accent_count || style.pictureFit>3 || style.availability>2 || (style.nameColor && (style.nameColor>>24)!=1u) || style.fighter>fighter_count || style.sharing>2 || style.nameEffect>online::name_effect_count || style.friendRequests>Settings::ProfileStyle::nobody || style.frame>=frame_count || style.backdrop>=backdrop_count || style.title>=title_count || style.frameColor>=frame_color_count || style.featured>63 || style.shelf[0]>63 || style.shelf[1]>63 || style.seal>=trophy_seal_count || style.link.size()>120 || style.link.find_first_of("\r\n\" ")!=std::string::npos || style.region>region_count || style.playstyle>playstyle_count || style.about.size()>480 || style.about.find_first_of("\r\n")!=std::string::npos || style.since<0 || style.initials.size()>8 || style.tagline.size()>192 ||
            style.initials.find_first_of("\r\n")!=std::string::npos || style.tagline.find_first_of("\r\n")!=std::string::npos ||
            !speedrun::valid_image_file(style.image) || style.imageName.size()>1024 || style.imageName.find_first_of("\r\n")!=std::string::npos)
            throw std::runtime_error("Invalid profile appearance");
    }
    if (s.savedLooks.size()>32*Settings::profile_look_slots)
        throw std::runtime_error("Too many saved profile looks");
    std::set<std::pair<std::string,unsigned>> lookSlots;
    for (const auto& look:s.savedLooks) {
        if (look.owner.size()!=64 || !std::all_of(look.owner.begin(),look.owner.end(),[](unsigned char c){return std::isxdigit(c)!=0;}) ||
            look.slot>=Settings::profile_look_slots || !lookSlots.emplace(look.owner,look.slot).second ||
            look.name.size()>96 || look.name.find_first_of("\r\n")!=std::string::npos ||
            !look.style.valid() || look.style.nameEffect>online::name_effect_count)
            throw std::runtime_error("Invalid saved profile look");
    }
    if (s.splitStyles.size() > 2048)
        throw std::runtime_error("Too many split appearance entries");
    std::set<std::pair<std::string,unsigned>> splitRows;
    for (const auto& style : s.splitStyles) {
        if (style.run.empty() || style.run.size() > 128 || !std::all_of(style.run.begin(), style.run.end(), [](unsigned char c) {
                return std::isalnum(c) || c == '-' || c == '_' || c == '.';
            }) || style.index >= 256 || !splitRows.emplace(style.run, style.index).second ||
            style.name.size() > 192 || style.imageName.size() > 1024 ||
            style.name.find_first_of("\r\n") != std::string::npos || style.imageName.find_first_of("\r\n") != std::string::npos ||
            !speedrun::valid_image_file(style.image))
            throw std::runtime_error("Invalid split appearance");
    }
    if (!input::valid(s.controls))
        throw std::runtime_error("Invalid control bindings");
}
std::string format_theme_pack(const Settings &s) {
    std::ostringstream out;
    out << "OPENKAI2-THEME 1\nlook " << look_code(s.launcherTheme, s.launcherAccent, s.launcherColors) << "\nwave "
        << s.waveSky << ' ' << s.waveEmblem << ' ' << s.launcherClock << ' ' << s.waveRibbons << ' ' << s.waveTemplate
        << ' ' << s.waveBallStars << '\n';
    if (std::any_of(s.waveCustomSky.begin(), s.waveCustomSky.end(), [](int32_t value) { return value >= 0; }))
        out << "wave_sky " << s.waveCustomSky[0] << ' ' << s.waveCustomSky[1] << ' ' << s.waveCustomSky[2] << '\n';
    return out.str();
}

bool apply_theme_pack(const std::string &text, Settings &s) {
    if (text.size() > 4096) return false;
    std::istringstream in(text);
    std::string line;
    if (!std::getline(in, line) || line.rfind("OPENKAI2-THEME 1", 0) != 0) return false;
    Settings next = s;
    bool look = false;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("look ", 0) == 0) {
            unsigned theme = 0, accent = 0;
            CustomColors colors{};
            if (!parse_look_code(line.substr(5), theme, accent, colors)) return false;
            next.launcherTheme = theme; next.launcherAccent = accent; next.launcherColors = colors;
            look = true;
        } else if (line.rfind("wave ", 0) == 0) {
            std::istringstream row(line.substr(5));
            unsigned sky = 0, clock = 0, ribbons = 0, layout = 0, stars = 0;
            bool emblem = true;
            if (!(row >> sky >> emblem >> clock >> ribbons >> layout >> stars)) return false;
            next.waveSky = sky; next.waveEmblem = emblem; next.launcherClock = clock;
            next.waveRibbons = ribbons; next.waveTemplate = layout; next.waveBallStars = stars;
            next.waveCustomSky = {-1, -1, -1};
        } else if (line.rfind("wave_sky ", 0) == 0) {
            std::istringstream row(line.substr(9));
            std::array<int32_t, 3> sky{};
            if (!(row >> sky[0] >> sky[1] >> sky[2])) return false;
            next.waveCustomSky = sky;
        }
    }
    if (!look) return false;
    try { validate_settings(next); } catch (const std::exception &) { return false; }
    s = std::move(next);
    return true;
}

Settings kept_profiles(const Settings &from) {
    Settings kept;
    kept.iso=from.iso;
    kept.importIso=from.importIso;
    kept.budokai1Iso=from.budokai1Iso;
    kept.onlineName=from.onlineName;
    kept.onlineProfiles=from.onlineProfiles;
    kept.onlineKeys=from.onlineKeys;
    kept.profileStyles=from.profileStyles;
    kept.savedLooks=from.savedLooks;
    kept.onlineFriends=from.onlineFriends;
    for (int attempt=0;attempt<3;++attempt) {
        try {
            validate_settings(kept);
            return kept;
        } catch (const std::exception &) {
            if (attempt==0) {kept.profileStyles.clear();kept.savedLooks.clear();}
            else if (attempt==1) kept.onlineFriends.clear();
        }
    }
    Settings names;
    names.onlineName=kept.onlineName;
    names.onlineProfiles=kept.onlineProfiles;
    names.onlineKeys=kept.onlineKeys;
    if (names.onlineProfiles.size()>32) names.onlineProfiles.resize(32);
    if (names.onlineKeys.size()>32) names.onlineKeys.resize(32);
    return names;
}
Settings read_settings(const std::filesystem::path &file, bool salvage) {
    Settings s;
    std::vector<std::array<std::string,3>> profileImages;
    std::map<std::string,std::pair<unsigned,bool>> profileOptions;
    std::map<std::string,unsigned> profileAvailability;
    std::map<std::string,std::array<unsigned,3>> profileCards;
    std::map<std::string,int64_t> friendSeen;
    std::map<std::string,std::pair<std::string,std::string>> friendNotes;
    std::map<std::string,bool> profileAlerts;
    std::map<std::string,unsigned> profileRequests;
    std::map<std::string,std::pair<unsigned,unsigned>> roleStyles;
    std::map<std::pair<std::string,unsigned>,std::pair<unsigned,unsigned>> savedRoleStyles;
    std::map<std::string,unsigned> profileEffects;
    std::map<std::string,std::string> profileLinks;
    std::map<std::string,std::tuple<unsigned,unsigned,uint32_t,int64_t,std::string>> profileMore;
    std::map<std::string,std::map<unsigned,uint32_t>> profileMastery;
    std::map<std::string,std::array<unsigned,8>> profileLooks;
    bool tabLayout = false, graphicsProfile = false, waveDefault = false;
#ifdef _WIN32
    const HANDLE opened=CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                                   nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (opened==INVALID_HANDLE_VALUE) {
        const auto reason=GetLastError();
        if (reason==ERROR_FILE_NOT_FOUND || reason==ERROR_PATH_NOT_FOUND) return s;
        throw std::system_error(int(reason),std::system_category(),"Cannot read settings");
    }
    std::unique_ptr<void,decltype(&CloseHandle)> handle(opened,CloseHandle);
    std::string contents;
    std::array<char,8192> block;
    DWORD count=0;
    do {
        if (!ReadFile(handle.get(),block.data(),DWORD(block.size()),&count,nullptr))
            throw std::system_error(int(GetLastError()),std::system_category(),"Cannot read settings");
        contents.append(block.data(),count);
    } while (count);
    handle.reset();
    std::istringstream in(std::move(contents));
#else
    std::ifstream in(file);
    for (int attempt = 0; !in && attempt < 50 && std::filesystem::exists(file); ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        in.clear();
        in.open(file);
    }
    if (!in) {
        if (std::filesystem::exists(file))
            throw std::runtime_error("Cannot read settings");
        return s;
    }
#endif
    std::string line;
    bool version = false;
    s.defaultsRevision = 0;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::optional<Settings> before;
        if (salvage) before=s;
        try {
            std::istringstream row(line);
            std::string key;
            row >> key;
            bool known = true;
            if (key == "version") {
                unsigned v = 0;
                row >> v;
                if (v != 1)
                    throw std::runtime_error("Unsupported settings version");
                version = true;
            } else if (key == "iso") {
                std::string p;
                row >> std::quoted(p);
                s.iso = std::filesystem::u8path(p);
            } else if (key == "import_iso") {
                std::string p;
                row >> std::quoted(p);
                s.importIso = std::filesystem::u8path(p);
            } else if (key == "budokai1_iso") {
                std::string p;
                row >> std::quoted(p);
                s.budokai1Iso = std::filesystem::u8path(p);
            } else if (key == "launcher_motion") {
                bool legacyMotion;
                row >> legacyMotion >> s.helpHints;
            } else if (key == "launcher_interface")
                row >> s.launcherInterface;
            else if (key == "launcher_wave_default") {
                unsigned marker = 0;
                row >> marker;
                waveDefault = marker == 1;
            }
            else if (key == "launcher_card_accent") {
                unsigned value = 0;
                row >> value;
                s.cardAccent = value == 1;
            }
            else if (key == "launcher_wave_custom") {
                for (auto &value : s.waveCustomSky) {
                    int32_t read = -1;
                    row >> read;
                    value = row.fail() || read < -1 || read > 0xffffff ? -1 : read;
                }
            }
            else if (key == "launcher_wave") {
                row >> s.waveSky >> s.waveEmblem;
                if (!row.fail() && (row >> std::ws, !row.eof()))
                    row >> s.launcherClock >> s.waveRibbons;
            }
            else if (key == "home_music_file") {
                std::string path;
                row >> std::quoted(path);
                s.homeMusicFile=std::filesystem::u8path(path);
            }
            else if (key == "feature") {
                std::string name;
                unsigned value = 0;
                if (row >> name >> value) {
                    const auto index = feature_index(name);
                    if (index < feature_count && value < feature_switches[index].count) s.features[index] = value;
                }
            }
            else if (key == "mod_profile") {
                mods::ModProfile profile;
                size_t count = 0;
                if (!(row >> std::quoted(profile.name) >> count) || count > mods::ModProfile::max_entries ||
                    s.modProfiles.size() >= mods::ModProfile::max_profiles)
                    throw std::runtime_error("Invalid mod profile size");
                for (size_t index = 0; index < count; ++index) {
                    mods::ModProfile::Entry entry{};
                    row >> std::quoted(entry.id) >> entry.enabled;
                    profile.entries.push_back(std::move(entry));
                }
                s.modProfiles.push_back(std::move(profile));
            }
            else if (key == "wave_ball_stars") {
                unsigned stars = 0;
                if (row >> stars && stars >= 1 && stars <= 7)
                    s.waveBallStars = stars;
            }
            else if (key == "wave_template") {
                unsigned choice = 0;
                if (row >> choice) s.waveTemplate = unsigned(ui::waveTemplateIndex(choice));
            }
            else if (key == "game_cover")
                row >> std::quoted(s.gameCover);
            else if (key == "game_tile_cover") {
                unsigned game=0; std::string file;
                if (row >> game >> std::quoted(file); row && game<s.gameCovers.size() && speedrun::valid_image_file(file))
                    s.gameCovers[game]=std::move(file);
            }
            else if (key == "retroachievements")
                row >> std::quoted(s.raUser) >> std::quoted(s.raToken) >> s.raHardcore;
            else if (key == "achievements_paused")
                row >> s.achievementsPaused >> s.achievementsPausedAt;
            else if (key == "home_cursor") {
                row >> s.homeCategory;
                for (auto &item : s.homeItems) row >> item;
                if (!row || s.homeCategory > 5) { s.homeCategory = 0; s.homeItems = {}; }
                for (auto &item : s.homeItems) if (item > 15) item = 0;
            }
            else if (key == "play_time") {
                row >> s.playSeconds >> s.lastPlayed >> s.sessions;
                if (s.playSeconds < 0 || s.lastPlayed < 0 || s.sessions < 0) s.playSeconds = s.lastPlayed = s.sessions = 0;
            }
            else if (key == "last_game") {
                unsigned game;
                if (row >> game && game<s.gameTime.size()) s.lastGame=game;
            }
            else if (key == "game_time") {
                size_t game;
                Settings::GameTime time;
                if (row >> game >> time.seconds >> time.lastPlayed >> time.sessions &&
                    game<s.gameTime.size() && time.seconds>=0 && time.lastPlayed>=0 && time.sessions>=0)
                    s.gameTime[game]=time;
            }
            else if (key == "fps")
                row >> s.fps;
            else if (key == "width")
                row >> s.width;
            else if (key == "height")
                row >> s.height;
            else if (key == "window_mode")
                row >> s.windowMode;
            else if (key == "antialiasing")
                row >> s.antialiasing;
            else if (key == "texture_filter")
                row >> s.textureFilter;
            else if (key == "upscaler")
                row >> s.upscaler;
            else if (key == "aspect")
                row >> s.aspect;
            else if (key == "internal_scale")
                row >> s.internalScale;
            else if (key == "hd_textures")
                row >> s.hdTextures;
            else if (key == "music")
                row >> s.music;
            else if (key == "vsync")
                row >> s.vsync;
            else if (key == "audio")
                row >> s.audio;
            else if (key == "cpu_difficulty")
                row >> s.cpuDifficulty;
            else if (key == "volume")
                row >> s.volume;
            else if (key == "auto_backups") {
                row >> s.autoBackups;
                if (row && !row.eof() && (row >> std::ws, !row.eof()))
                    row >> s.backupInterval;
            }
            else if (key == "backup_interval")
                row >> s.backupInterval;
            else if (key == "auto_updates")
                row >> s.autoUpdates;
            else if (key == "discord_presence")
                row >> s.discordPresence;
            else if (key == "discord_launcher_activity")
                row >> s.discordLauncherActivity;
            else if (key == "update_channel")
                row >> s.updateChannel;
            else if (key == "renderer") {
                row >> std::quoted(s.renderer);
                s.renderer = current_renderer(s.renderer);
            }
            else if (key == "defaults_revision")
                row >> s.defaultsRevision;
            else if (key == "launcher_window")
                row >> s.windowLeft >> s.windowTop >> s.windowWidth >> s.windowHeight >> s.windowMaximized;
            else if (key == "launcher_look" || key == "launcher_style" || key == "launcher_theme" || key == "launcher_scheme" || key == "launcher_skin") {
                row >> s.launcherTheme >> s.launcherAccent >> s.startPage >> s.lastPage;
                if (key == "launcher_look")
                    s.launcherTheme = legacy_theme(s.launcherTheme);
                if (key == "launcher_look" || key == "launcher_style")
                    s.launcherTheme = retired_theme(s.launcherTheme);
                if (key != "launcher_skin")
                    s.launcherTheme = picture_theme(s.launcherTheme);
                if (key != "launcher_scheme" && key != "launcher_skin")
                    s.launcherAccent = retired_accent(s.launcherAccent);
            }
            else if (key == "launcher_colors") {
                for (unsigned role = 0; role < color_role_count; ++role) {
                    int32_t value = -1;
                    if (!(row >> value))
                        break;
                    s.launcherColors[role] = value;
                }
                row.clear();
            }
            else if (key == "launcher_views") {
                auto &view=s.views;
                row >> view.players >> view.friends >> view.mods >> view.saves >> view.backupOrder >> view.notifications;
                if (!row)
                    throw std::runtime_error("Invalid settings value: " + key);
                view.players=std::min(view.players,4u);
                view.friends=std::min(view.friends,1u);
                view.mods=std::min(view.mods,3u);
                view.saves=std::min(view.saves,1u);
                view.backupOrder=std::min(view.backupOrder,2u);
                view.notifications=std::min(view.notifications,3u);
            }
            else if (key == "launcher_pins") {
                for (unsigned pin=0;row>>pin;) {
                    if (pin>0 && pin<=65535 && s.launcherPins.size()<Settings::launcher_pin_limit &&
                        std::find(s.launcherPins.begin(),s.launcherPins.end(),pin)==s.launcherPins.end())
                        s.launcherPins.push_back(pin);
                }
                row.clear();
            }
            else if (key == "launcher_tabs") {
                std::vector<unsigned> values;
                for (unsigned value = 0; row >> value;)
                    values.push_back(value);
                row.clear();
                while (values.size() >= 2u && values.size() < tab_count + 1u)
                    values.insert(values.end() - 1, unsigned(values.size() - 1u));
                if (values.size() != tab_count + 1u)
                    throw std::runtime_error("Invalid settings value: " + key);
                std::copy(values.begin(), values.begin() + tab_count, s.tabOrder.begin());
                s.hiddenTabs = values.back();
            }
            else if (key == "controls_keys" || key == "controls_alternate" || key == "controls_pad") {
                auto &target = key == "controls_keys" ? s.controls.keys : key == "controls_alternate" ? s.controls.alternate : s.controls.pad;
                for (auto &value : target)
                    row >> value;
            }
            else if (key == "game_controls") {
                unsigned game=0;
                input::Bindings preset;
                row >> game;
                for (auto* codes:{&preset.keys,&preset.alternate,&preset.pad})
                    for (auto& value:*codes) row >> value;
                if (row && game<s.controlPresets.size() && input::valid(preset))
                    s.controlPresets[game]=preset;
            }
            else if (key == "graphics_profile") {
                unsigned profile = 0;
                row >> profile;
                graphicsProfile = profile >= 2u;
            }
            else if (key == "launcher_tab_layout") {
                unsigned layout = 0;
                row >> layout;
                tabLayout = layout >= 2u;
            }
            else if (key == "speedrun")
                row >> s.speedrun >> s.permadeath;
            else if (key == "fps_counter")
                row >> s.fpsCounter;
            else if (key == "randomizer")
                row >> s.randomizer;
            else if (key == "gameplay")
                row >> s.gameplay;
            else if (key == "ps2_load_times")
                row >> s.ps2LoadTimes;
            else if (key == "run_ahead")
                row >> s.runAhead;
            else if (key == "high_frame_rate")
                row >> s.highFrameRate;
            else if (key == "image_effect")
                row >> s.imageEffect;
            else if (key == "color_correction")
                row >> s.colorCorrection;
            else if (key == "hud_layout")
                row >> s.hudLayout;
            else if (key == "brightness")
                row >> s.brightness;
            else if (key == "seen_version") {
                row >> s.seenVersion;
                if (s.seenVersion.size() > 32 || s.seenVersion.find_first_not_of("0123456789.") != std::string::npos) s.seenVersion.clear();
            }
            else if (key == "getting_started") {
                row >> s.gettingStarted;
                if (row.fail()) s.gettingStarted = 0;
                s.gettingStarted &= 15u;
            }
            else if (key == "display_game") {
                row >> s.displayGame;
                if (row.fail() || s.displayGame > 4) s.displayGame = 0;
            }
            else if (key == "game_preset") {
                unsigned game = 0;
                Settings::DisplayPreset p;
                p.saved = true;
                row >> game >> p.fps >> p.width >> p.height >> p.windowMode >> p.antialiasing >> p.textureFilter >> p.upscaler >>
                    p.aspect >> p.internalScale >> p.hdTextures >> p.imageEffect >> p.colorCorrection >> p.brightness >> p.vsync >>
                    std::quoted(p.renderer);
                p.renderer = current_renderer(p.renderer);
                if (!row.fail() && !row.eof() && (row >> std::ws, !row.eof())) row >> p.highFrameRate;
                if (!row.fail() && game < s.gamePresets.size()) {
                    Settings check;
                    check.apply_display(p);
                    try { validate_settings(check); s.gamePresets[game] = p; } catch (const std::exception &) {}
                }
            }
            else if (key == "overlay")
            {
                row >> s.overlayItems >> s.overlayCorner >> s.overlaySize >> s.overlayBackground >> s.overlaySplits;
                s.overlayItems |= speedrun::overlay_required;
            }
            else if (key == "overlay_custom")
                row >> s.overlayMargin >> s.overlayShape >> std::quoted(s.overlayTitle) >> std::quoted(s.overlaySplitNames);
            else if (key == "split_style") {
                Settings::SplitStyle style;
                row >> std::quoted(style.run) >> style.index >> std::quoted(style.name) >> std::quoted(style.image) >> std::quoted(style.imageName);
                s.splitStyles.push_back(std::move(style));
            }
            else if (key == "overlay_style") {
                for (auto &color : s.overlayColors)
                    row >> color;
                row >> s.overlayDecimals;
            }
            else if (key == "online")
                row >> std::quoted(s.onlineName) >> std::quoted(s.onlineAddress) >> s.onlinePort >> s.onlineDelay;
            else if (key == "online_room")
                row >> std::quoted(s.onlineRoom) >> std::quoted(s.onlinePassword) >> s.onlineListed >> std::quoted(s.onlineLobby);
            else if (key == "online_visibility")
                row >> s.onlineVisibility;
            else if (key == "home_friend_scope")
                row >> s.homeFriendScope;
            else if (key == "online_filters")
                row >> s.onlineRoomFilter >> s.onlinePlayerFilter;
            else if (key == "profile_availability") {
                std::string id;unsigned availability;row >> std::quoted(id) >> availability;
                if(!profileAvailability.emplace(id,availability).second)throw std::runtime_error("Duplicate profile availability");
            }
            else if (key == "profile_options") {
                std::string id;unsigned fit;bool notifications;
                row >> std::quoted(id) >> fit >> notifications;
                if (!profileOptions.emplace(id,std::make_pair(fit,notifications)).second)
                    throw std::runtime_error("Duplicate profile options");
            }
            else if (key == "profile_card") {
                std::string id;std::array<unsigned,3> card{};row >> std::quoted(id) >> card[0] >> card[1] >> card[2];
                if(!row || !profileCards.emplace(id,card).second)throw std::runtime_error("Duplicate profile card");
            }
            else if (key == "profile_image") {
                std::array<std::string,3> image;
                row >> std::quoted(image[0]) >> std::quoted(image[1]) >> std::quoted(image[2]);
                profileImages.push_back(std::move(image));
            }
            else if (key == "profile_style") {
                Settings::ProfileStyle style;
                row >> std::quoted(style.id) >> style.accent >> std::quoted(style.initials) >> std::quoted(style.tagline);
                s.profileStyles.push_back(std::move(style));
            }
            else if (key == "online_friend_note") {
                std::string owner,id,nickname,note;row >> owner >> id >> std::quoted(nickname) >> std::quoted(note);
                if(!row.fail())friendNotes[owner+' '+id]={clip_utf8(nickname,Settings::friend_nickname_limit),clip_utf8(note,Settings::friend_note_limit)};
            }
            else if (key == "online_friend_seen") {
                std::string owner,id;int64_t seen=0;row >> owner >> id >> seen;
                if(!row.fail() && seen>0)friendSeen[owner+' '+id]=seen;
            }
            else if (key == "profile_mastery") {
                std::string id;row >> std::quoted(id);
                auto& counts=profileMastery[id];
                unsigned fighter=0;uint32_t matches=0;
                while (row >> fighter >> matches) if (fighter && fighter<=fighter_count && matches) counts[fighter]=matches;
                row.clear();
            }
            else if (key == "profile_more") {
                std::string id;std::tuple<unsigned,unsigned,uint32_t,int64_t,std::string> more;
                row >> std::quoted(id) >> std::get<0>(more) >> std::get<1>(more) >> std::get<2>(more) >> std::get<3>(more) >> std::quoted(std::get<4>(more));
                if(row.fail() || !profileMore.emplace(id,more).second)throw std::runtime_error("Duplicate profile details");
            }
            else if (key == "saved_profile_look") {
                Settings::SavedLook look;
                row>>std::quoted(look.owner)>>look.slot>>std::quoted(look.name)
                   >>look.style.frame>>look.style.frameColor>>look.style.backdrop>>look.style.accent
                   >>look.style.nameColor>>look.style.nameEffect;
                if (!row) throw std::runtime_error("Invalid saved profile look");
                s.savedLooks.push_back(std::move(look));
            }
            else if (key=="profile_role_style" || key=="saved_profile_role_style") {
                std::string owner;
                unsigned slot=0,frame=0,effect=0;
                row >> std::quoted(owner);
                if (key=="saved_profile_role_style") row >> slot;
                row >> frame >> effect;
                if (row.fail() || (frame && !frame_role(frame)) ||
                    (effect && (effect<=online::legacy_name_effect_count || effect>online::name_effect_count)))
                    throw std::runtime_error("Invalid role style");
                if (key=="saved_profile_role_style") savedRoleStyles[{owner,slot}]={frame,effect};
                else roleStyles[owner]={frame,effect};
            }
            else if (key == "profile_look") {
                std::string id;std::array<unsigned,8> look{};
                row >> std::quoted(id) >> look[0] >> look[1] >> look[2];
                if(!row.fail() && (row >> std::ws, !row.eof()))row >> look[3] >> look[4];
                if(!row.fail() && (row >> std::ws, !row.eof()))row >> look[5] >> look[6];
                if(!row.fail() && (row >> std::ws, !row.eof()))row >> look[7];
                if(row.fail() || !profileLooks.emplace(id,look).second)throw std::runtime_error("Duplicate profile look");
            }
            else if (key == "online_rival") {
                Settings::Rival entry;
                row >> entry.owner >> entry.id >> entry.matches;
                if (!row.fail() && entry.matches && s.rivals.size() < 2000)
                    s.rivals.push_back(entry);
            }
            else if (key == "online_meeting") {
                Settings::Meeting entry;
                row >> entry.owner >> entry.id >> entry.at >> entry.ping >> entry.delay >> entry.relayed >> entry.result;
                if (!row.fail() && entry.result <= 2 && entry.ping < 100000 && entry.delay < 1000 && s.meetings.size() < Settings::meetings_limit)
                    s.meetings.push_back(entry);
            }
            else if (key == "online_blocked" || key == "online_recent") {
                Settings::Friend entry;
                if (key == "online_recent")
                    row >> entry.owner >> entry.id >> entry.seen >> std::quoted(entry.name);
                else
                    row >> entry.owner >> entry.id >> std::quoted(entry.name);
                auto& list = key == "online_blocked" ? s.blockedPlayers : s.recentPlayers;
                if (!row.fail() && list.size() < 2000)
                    list.push_back(entry);
            }
            else if (key == "profile_link") {
                std::string id,link;row >> std::quoted(id) >> std::quoted(link);
                if(row.fail() || !profileLinks.emplace(id,link).second)throw std::runtime_error("Duplicate profile link");
            }
            else if (key == "profile_effect") {
                std::string id;unsigned effect=0;row >> std::quoted(id) >> effect;
                if(row.fail() || !profileEffects.emplace(id,effect).second)throw std::runtime_error("Duplicate profile effect");
            }
            else if (key == "profile_friend_requests") {
                std::string id;unsigned policy=0;
                row >> std::quoted(id) >> policy;
                if (row.fail() || !profileRequests.emplace(id,policy).second)
                    throw std::runtime_error("Invalid friend request policy");
            }
            else if (key == "profile_alerts") {
                std::string id;bool alerts=true;row >> std::quoted(id) >> alerts;
                if(row.fail() || !profileAlerts.emplace(id,alerts).second)throw std::runtime_error("Duplicate profile alerts");
            }
            else if (key == "online_friend") {
                Settings::Friend entry;
                row >> entry.owner >> entry.id >> std::quoted(entry.name);
                if (!row.fail() && s.onlineFriends.size() < 2000)
                    s.onlineFriends.push_back(entry);
            } else if (key == "online_keys") {
                s.onlineKeys.clear();
                std::string rest;
                std::getline(row, rest);
                row.clear();
                std::istringstream keys(rest);
                std::string value;
                while (keys >> value)
                    s.onlineKeys.push_back(value);
                row.setstate(std::ios::eofbit);
            }
            else if (key == "online_profiles") {
                s.onlineProfiles.clear();
                std::string rest;
                std::getline(row, rest);
                row.clear();
                std::istringstream names(rest);
                std::string name;
                while (names >> std::quoted(name))
                    s.onlineProfiles.push_back(name);
                if (!names.eof())
                    throw std::runtime_error("Invalid settings value: " + key);
                row.setstate(std::ios::eofbit);
            }
            else
                known = false;
            if (known) {
                if (row.fail())
                    throw std::runtime_error("Invalid settings value: " + key);
                row >> std::ws;
                if (!row.eof())
                    throw std::runtime_error("Invalid settings row: " + key);
            }
            if (salvage) validate_settings(s);
        } catch (const std::exception &) {
            if (!salvage) throw;
            s=std::move(*before);
        }
    }
    if (!version && !salvage)
        throw std::runtime_error("Missing settings version");
    if (!tabLayout) {
        auto &order = s.tabOrder;
        const auto controls = std::find(order.begin(), order.end(), 7u);
        if (controls != order.end()) {
            std::rotate(controls, controls + 1, order.end());
            const auto before = std::find_if(order.begin(), order.end() - 1, [](unsigned tab) { return tab == 5u || tab == 6u; });
            std::rotate(before, order.end() - 1, order.end());
        }
    }
    std::set<std::string> imageIds;
    for (const auto& image : profileImages) {
        if(!imageIds.insert(image[0]).second) {
            if (salvage) continue;
            throw std::runtime_error("Duplicate profile image");
        }
        auto found=std::find_if(s.profileStyles.begin(),s.profileStyles.end(),[&](const auto& style){return style.id==image[0];});
        if(found==s.profileStyles.end()) {
            s.profileStyles.push_back({image[0],{},{},0,{},{}});
            found=std::prev(s.profileStyles.end());
        }
        found->image=image[1];found->imageName=image[2];
    }
    for (const auto& [id,options] : profileOptions) {
        auto found=std::find_if(s.profileStyles.begin(),s.profileStyles.end(),[&](const auto& style){return style.id==id;});
        if(found==s.profileStyles.end()) {
            s.profileStyles.push_back({id,{},{},0,{},{}});found=std::prev(s.profileStyles.end());
        }
        found->pictureFit=options.first;found->notifications=options.second;
    }
    for(auto& entry:s.onlineFriends)if(const auto seen=friendSeen.find(entry.owner+' '+entry.id);seen!=friendSeen.end())entry.seen=seen->second;
    for(auto& entry:s.onlineFriends)if(const auto notes=friendNotes.find(entry.owner+' '+entry.id);notes!=friendNotes.end()) {
        entry.nickname=notes->second.first;entry.note=notes->second.second;
    }
    for(const auto& [id,more]:profileMore) {
        auto found=std::find_if(s.profileStyles.begin(),s.profileStyles.end(),[&](const auto& style){return style.id==id;});
        if(found==s.profileStyles.end()) {s.profileStyles.push_back({id,{},{},0,{},{}});found=std::prev(s.profileStyles.end());}
        std::tie(found->region,found->playstyle,found->matches,found->since,found->about)=more;
    }
    for(auto& [id,counts]:profileMastery) {
        auto found=std::find_if(s.profileStyles.begin(),s.profileStyles.end(),[&](const auto& style){return style.id==id;});
        if(found!=s.profileStyles.end())found->fighterMatches=std::move(counts);
    }
    for(const auto& [id,look]:profileLooks) {
        auto found=std::find_if(s.profileStyles.begin(),s.profileStyles.end(),[&](const auto& style){return style.id==id;});
        if(found==s.profileStyles.end()) {s.profileStyles.push_back({id,{},{},0,{},{}});found=std::prev(s.profileStyles.end());}
        found->frame=look[0];found->backdrop=look[1];found->title=look[2];found->frameColor=look[3];found->featured=look[4];found->shelf={look[5],look[6]};found->seal=look[7];
    }
    for(const auto& [id,link]:profileLinks) {
        auto found=std::find_if(s.profileStyles.begin(),s.profileStyles.end(),[&](const auto& style){return style.id==id;});
        if(found==s.profileStyles.end()) {s.profileStyles.push_back({id,{},{},0,{},{}});found=std::prev(s.profileStyles.end());}
        found->link=link;
    }
    for(const auto& [id,effect]:profileEffects) {
        auto found=std::find_if(s.profileStyles.begin(),s.profileStyles.end(),[&](const auto& style){return style.id==id;});
        if(found==s.profileStyles.end()) {s.profileStyles.push_back({id,{},{},0,{},{}});found=std::prev(s.profileStyles.end());}
        found->nameEffect=effect;
    }
    for (const auto &[id,policy]:profileRequests) {
        auto found=std::find_if(s.profileStyles.begin(),s.profileStyles.end(),[&](const auto& style){return style.id==id;});
        if (found==s.profileStyles.end()) {
            s.profileStyles.push_back({id,{},{},0,{},{}});
            found=std::prev(s.profileStyles.end());
        }
        found->friendRequests=policy;
    }
    for(const auto& [id,alerts]:profileAlerts) {
        auto found=std::find_if(s.profileStyles.begin(),s.profileStyles.end(),[&](const auto& style){return style.id==id;});
        if(found==s.profileStyles.end()) {s.profileStyles.push_back({id,{},{},0,{},{}});found=std::prev(s.profileStyles.end());}
        found->friendAlerts=alerts;
    }
    for(const auto& [id,card]:profileCards) {
        auto found=std::find_if(s.profileStyles.begin(),s.profileStyles.end(),[&](const auto& style){return style.id==id;});
        if(found==s.profileStyles.end()) {s.profileStyles.push_back({id,{},{},0,{},{}});found=std::prev(s.profileStyles.end());}
        found->nameColor=card[0];found->fighter=card[1];
    }
    for(const auto& [id,availability]:profileAvailability) {
        auto found=std::find_if(s.profileStyles.begin(),s.profileStyles.end(),[&](const auto& style){return style.id==id;});
        if(found==s.profileStyles.end()) {s.profileStyles.push_back({id,{},{},0,{},{}});found=std::prev(s.profileStyles.end());}
        found->availability=availability;
    }
    if (!waveDefault)
        s.launcherInterface = 1;
    for (auto& style:s.profileStyles)
        if (const auto role=roleStyles.find(style.id);role!=roleStyles.end()) {
            if (role->second.first) style.frame=role->second.first;
            if (role->second.second) style.nameEffect=role->second.second;
        }
    for (auto& look:s.savedLooks)
        if (const auto role=savedRoleStyles.find({look.owner,look.slot});role!=savedRoleStyles.end()) {
            if (role->second.first) look.style.frame=role->second.first;
            if (role->second.second) look.style.nameEffect=role->second.second;
        }
    if (salvage) {
        try {
            validate_settings(s);
        } catch (const std::exception &) {
            s = kept_profiles(s);
        }
    } else {
        validate_settings(s);
    }
    if (s.defaultsRevision < settings_defaults_revision) {
        reset_game_display(s);
        s.defaultsRevision = settings_defaults_revision;
    }
    if (s.hdTextures && s.internalScale == 1)
        s.internalScale = 2;
    if (!graphicsProfile && s.internalScale == 1 && !s.hdTextures)
        s.internalScale = 0;
    return s;
}
void write_settings(const std::filesystem::path &file, const Settings &s) {
    validate_settings(s);
    std::filesystem::create_directories(file.parent_path());
    static const auto processSuffix=std::to_string(std::random_device{}());
    static std::atomic<unsigned long long> sequence{0};
    auto temporary = file;
    temporary += ".tmp."+processSuffix+"."+std::to_string(sequence++);
    struct TemporarySettings {
        const std::filesystem::path &path;
        ~TemporarySettings() {
            std::error_code ignored;
            std::filesystem::remove(path,ignored);
        }
    } cleanup{temporary};
    std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
    if (!out)
        throw std::runtime_error("Cannot save settings");
    out << "# OpenKai2\nversion 1\niso " << std::quoted(path_utf8(s.iso)) << "\nfps " << s.fps
        << "\nwidth " << s.width << "\nheight " << s.height << "\nwindow_mode " << s.windowMode
        << "\nantialiasing " << s.antialiasing << "\ntexture_filter " << s.textureFilter
        << "\nupscaler " << s.upscaler << "\naspect " << s.aspect << "\ninternal_scale " << s.internalScale << "\ngraphics_profile 2" << "\nhd_textures " << s.hdTextures << "\nmusic " << s.music << "\nvsync " << s.vsync
        << "\naudio " << s.audio << "\nvolume " << s.volume << "\ncpu_difficulty " << s.cpuDifficulty
        << "\nauto_backups " << s.autoBackups << "\nbackup_interval " << s.backupInterval << "\nauto_updates " << s.autoUpdates
        << "\nupdate_channel " << s.updateChannel << "\nrenderer " << std::quoted(s.renderer) << "\ndefaults_revision " << s.defaultsRevision
        << "\ndiscord_presence " << s.discordPresence
        << "\ndiscord_launcher_activity " << s.discordLauncherActivity
        << "\nimport_iso " << std::quoted(path_utf8(s.importIso))
        << "\nbudokai1_iso " << std::quoted(path_utf8(s.budokai1Iso))
        << "\nlauncher_window " << s.windowLeft << ' ' << s.windowTop << ' ' << s.windowWidth << ' '
        << s.windowHeight << ' ' << s.windowMaximized << "\nlauncher_skin " << s.launcherTheme << ' ' << s.launcherAccent << ' ' << s.startPage << ' ' << s.lastPage
        << "\nlauncher_motion 0 " << s.helpHints << "\nlauncher_interface " << s.launcherInterface << "\nlauncher_wave_default 1\nlauncher_wave " << s.waveSky << ' ' << s.waveEmblem << ' ' << s.launcherClock << ' ' << s.waveRibbons
        << "\nlauncher_card_accent " << (s.cardAccent ? 1 : 0)
        << "\nlauncher_wave_custom " << s.waveCustomSky[0] << ' ' << s.waveCustomSky[1] << ' ' << s.waveCustomSky[2]
        << "\nwave_ball_stars " << s.waveBallStars
        << "\nwave_template " << s.waveTemplate
        << "\ngame_cover " << std::quoted(s.gameCover)
        << "\nretroachievements " << std::quoted(s.raUser) << ' ' << std::quoted(s.raToken) << ' ' << s.raHardcore
        << "\nachievements_paused " << s.achievementsPaused << ' ' << s.achievementsPausedAt
        << "\nplay_time " << s.playSeconds << ' ' << s.lastPlayed << ' ' << s.sessions
        << "\nhome_cursor " << s.homeCategory << ' ' << s.homeItems[0] << ' ' << s.homeItems[1] << ' ' << s.homeItems[2] << ' ' << s.homeItems[3] << ' ' << s.homeItems[4] << ' ' << s.homeItems[5]
        << "\nlauncher_tabs";
    for (unsigned tab : s.tabOrder)
        out << ' ' << tab;
    out << ' ' << s.hiddenTabs << "\nlauncher_tab_layout 2";
    if (!s.launcherPins.empty()) {
        out << "\nlauncher_pins";
        for (const auto pin:s.launcherPins) out << ' ' << pin;
    }
    for (std::size_t i = 0; i < feature_count; ++i)
        if (s.features[i]) out << "\nfeature " << feature_switches[i].key << ' ' << s.features[i];
    for (const auto &profile : s.modProfiles) {
        out << "\nmod_profile " << std::quoted(profile.name) << ' ' << profile.entries.size();
        for (const auto &entry : profile.entries)
            out << ' ' << std::quoted(entry.id) << ' ' << entry.enabled;
    }
    if (!s.homeMusicFile.empty()) out << "\nhome_music_file " << std::quoted(path_utf8(s.homeMusicFile));
    if (s.lastGame<s.gameTime.size()) out << "\nlast_game " << s.lastGame;
    for (size_t game=0;game<s.gameTime.size();++game) {
        const auto& time=s.gameTime[game];
        if (time.sessions) out << "\ngame_time " << game << ' ' << time.seconds << ' ' << time.lastPlayed << ' ' << time.sessions;
    }
    for (size_t game=0;game<s.gameCovers.size();++game)
        if (!s.gameCovers[game].empty()) out << "\ngame_tile_cover " << game << ' ' << std::quoted(s.gameCovers[game]);
    const auto &view=s.views;
    out << "\nlauncher_views " << view.players << ' ' << view.friends << ' ' << view.mods << ' '
        << view.saves << ' ' << view.backupOrder << ' ' << view.notifications;
    out << "\nlauncher_colors";
    for (int32_t value : s.launcherColors)
        out << ' ' << value;
    out << "\nspeedrun " << s.speedrun << ' ' << s.permadeath
        << "\nrandomizer " << s.randomizer << "\ngameplay " << s.gameplay << "\nps2_load_times " << s.ps2LoadTimes << "\nrun_ahead " << s.runAhead << "\nhigh_frame_rate " << s.highFrameRate << "\nimage_effect " << s.imageEffect << "\ncolor_correction " << s.colorCorrection << "\nhud_layout " << s.hudLayout << "\nbrightness " << s.brightness;
    if (s.displayGame) out << "\ndisplay_game " << s.displayGame;
    if (!s.seenVersion.empty()) out << "\nseen_version " << s.seenVersion;
    if (s.gettingStarted) out << "\ngetting_started " << s.gettingStarted;
    for (size_t game = 0; game < s.gamePresets.size(); ++game)
        if (const auto &p = s.gamePresets[game]; p.saved) {
            out << "\ngame_preset " << game << ' ' << p.fps << ' ' << p.width << ' ' << p.height << ' ' << p.windowMode << ' '
                << p.antialiasing << ' ' << p.textureFilter << ' ' << p.upscaler << ' ' << p.aspect << ' ' << p.internalScale << ' '
                << p.hdTextures << ' ' << p.imageEffect << ' ' << p.colorCorrection << ' ' << p.brightness << ' ' << p.vsync << ' '
                << std::quoted(p.renderer);
            if (p.highFrameRate) out << ' ' << p.highFrameRate;
        }
    for (const auto &[name, values] : {std::pair{"controls_keys", &s.controls.keys}, {"controls_alternate", &s.controls.alternate},
                                       {"controls_pad", &s.controls.pad}}) {
        out << '\n' << name;
        for (int value : *values)
            out << ' ' << value;
    }
    for (size_t game=0;game<s.controlPresets.size();++game) {
        const auto& preset=s.controlPresets[game];
        if (!preset) continue;
        out << "\ngame_controls " << game;
        for (const auto* codes:{&preset->keys,&preset->alternate,&preset->pad})
            for (int value:*codes) out << ' ' << value;
    }
    out << "\nfps_counter " << s.fpsCounter << "\noverlay " << s.overlayItems << ' ' << s.overlayCorner << ' '
        << s.overlaySize << ' ' << s.overlayBackground << ' ' << s.overlaySplits << "\noverlay_style "
        << s.overlayColors[0] << ' ' << s.overlayColors[1] << ' ' << s.overlayColors[2] << ' ' << s.overlayColors[3] << ' '
        << s.overlayDecimals << "\noverlay_custom " << s.overlayMargin << ' ' << s.overlayShape << ' '
        << std::quoted(s.overlayTitle) << ' ' << std::quoted(s.overlaySplitNames) << "\nonline "
        << std::quoted(s.onlineName) << ' ' << std::quoted(s.onlineAddress) << ' ' << s.onlinePort << ' '
        << s.onlineDelay << "\nonline_room " << std::quoted(s.onlineRoom) << ' ' << std::quoted(s.onlinePassword) << ' '
        << s.onlineListed << ' ' << std::quoted(s.onlineLobby) << "\nonline_profiles";
    for (const auto &name : s.onlineProfiles)
        out << ' ' << std::quoted(name);
    out << "\nonline_keys";
    for (const auto &value : s.onlineKeys)
        out << ' ' << value;
    out << "\nonline_visibility " << s.onlineVisibility << '\n';
    for (const auto &entry : s.onlineFriends)
        out << "online_friend " << entry.owner << ' ' << entry.id << ' ' << std::quoted(entry.name) << '\n';
    for (const auto &entry : s.blockedPlayers)
        out << "online_blocked " << entry.owner << ' ' << entry.id << ' ' << std::quoted(entry.name) << '\n';
    for (const auto &entry : s.recentPlayers)
        out << "online_recent " << entry.owner << ' ' << entry.id << ' ' << entry.seen << ' ' << std::quoted(entry.name) << '\n';
    for (const auto &entry : s.rivals)
        out << "online_rival " << entry.owner << ' ' << entry.id << ' ' << entry.matches << '\n';
    for (const auto &entry : s.meetings)
        out << "online_meeting " << entry.owner << ' ' << entry.id << ' ' << entry.at << ' ' << entry.ping << ' ' << entry.delay << ' '
            << entry.relayed << ' ' << entry.result << '\n';
    for (const auto &entry : s.onlineFriends)
        if (entry.seen > 0)
            out << "online_friend_seen " << entry.owner << ' ' << entry.id << ' ' << entry.seen << '\n';
    for (const auto &entry : s.onlineFriends)
        if (!entry.nickname.empty() || !entry.note.empty())
            out << "online_friend_note " << entry.owner << ' ' << entry.id << ' ' << std::quoted(clip_utf8(entry.nickname,Settings::friend_nickname_limit))
                << ' ' << std::quoted(clip_utf8(entry.note,Settings::friend_note_limit)) << '\n';
    out << "online_filters " << s.onlineRoomFilter << ' ' << s.onlinePlayerFilter << '\n';
    out << "home_friend_scope " << s.homeFriendScope << '\n';
    for (const auto& style : s.profileStyles) {
        out << "profile_availability " << std::quoted(style.id) << ' ' << style.availability << '\n';
        if (style.friendRequests)
            out << "profile_friend_requests " << std::quoted(style.id) << ' ' << style.friendRequests << '\n';
        out << "profile_alerts " << std::quoted(style.id) << ' ' << style.friendAlerts << '\n';
        if (style.nameEffect && style.nameEffect<=online::legacy_name_effect_count)
            out << "profile_effect " << std::quoted(style.id) << ' ' << style.nameEffect << '\n';
        if (style.frame>=public_frame_count || style.nameEffect>online::legacy_name_effect_count)
            out << "profile_role_style " << std::quoted(style.id) << ' '
                << (frame_role(style.frame) ? style.frame : 0u) << ' '
                << (style.nameEffect>online::legacy_name_effect_count ? style.nameEffect : 0u) << '\n';
        if (!style.link.empty())
            out << "profile_link " << std::quoted(style.id) << ' ' << std::quoted(style.link) << '\n';
        out << "profile_more " << std::quoted(style.id) << ' ' << style.region << ' ' << style.playstyle << ' ' << style.matches << ' ' << style.since << ' ' << std::quoted(style.about) << '\n';
        out << "profile_card " << std::quoted(style.id) << ' ' << style.nameColor << ' ' << style.fighter << " 0\n";
        if (!style.fighterMatches.empty()) {
            out << "profile_mastery " << std::quoted(style.id);
            for (const auto& [fighter,matches] : style.fighterMatches) out << ' ' << fighter << ' ' << matches;
            out << '\n';
        }
        if (style.frame || style.backdrop || style.title || style.frameColor || style.featured || style.shelf[0] || style.shelf[1] || style.seal)
            out << "profile_look " << std::quoted(style.id) << ' ' << style.frame%public_frame_count << ' ' << style.backdrop << ' ' << style.title << ' '
                << style.frameColor << ' ' << style.featured << ' ' << style.shelf[0] << ' ' << style.shelf[1] << ' ' << style.seal << '\n';
        out << "profile_options " << std::quoted(style.id) << ' ' << style.pictureFit << ' ' << style.notifications << '\n';
        if(!style.image.empty())out << "profile_image " << std::quoted(style.id) << ' ' << std::quoted(style.image) << ' ' << std::quoted(style.imageName) << '\n';
        out << "profile_style " << std::quoted(style.id) << ' ' << style.accent << ' ' << std::quoted(style.initials) << ' ' << std::quoted(style.tagline) << '\n';
    }
    for (const auto& look:s.savedLooks) {
        const auto& style=look.style;
        const bool roleEffect=style.nameEffect>online::legacy_name_effect_count;
        out << "saved_profile_look " << std::quoted(look.owner) << ' ' << look.slot << ' ' << std::quoted(look.name) << ' '
            << style.frame%public_frame_count << ' ' << style.frameColor << ' ' << style.backdrop << ' ' << style.accent << ' '
            << style.nameColor << ' ' << (roleEffect ? 0u : style.nameEffect) << '\n';
        if (style.frame>=public_frame_count || roleEffect)
            out << "saved_profile_role_style " << std::quoted(look.owner) << ' ' << look.slot << ' '
                << (frame_role(style.frame) ? style.frame : 0u) << ' ' << (roleEffect ? style.nameEffect : 0u) << '\n';
    }
    for (const auto& style : s.splitStyles)
        out << "split_style " << std::quoted(style.run) << ' ' << style.index << ' ' << std::quoted(style.name) << ' '
            << std::quoted(style.image) << ' ' << std::quoted(style.imageName) << '\n';
    out.close();
    if (!out)
        throw std::runtime_error("Cannot finish saving settings");
#ifdef _WIN32
    DWORD reason=ERROR_SUCCESS;
    for (int attempt=0;attempt<50;++attempt) {
        if (MoveFileExW(temporary.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
            return;
        reason=GetLastError();
        if (reason!=ERROR_SHARING_VIOLATION && reason!=ERROR_ACCESS_DENIED && reason!=ERROR_LOCK_VIOLATION)
            break;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    throw std::system_error(int(reason),std::system_category(),"Cannot replace settings file");
#else
    std::filesystem::rename(temporary, file);
#endif
}
Settings profile_recovery(const Settings& settings, size_t index, const std::string& id) {
    if(index>=settings.onlineProfiles.size() || index>=settings.onlineKeys.size() || id.empty())
        throw std::runtime_error("This profile has no recoverable identity");
    Settings recovery;
    recovery.onlineName=settings.onlineProfiles[index];
    recovery.onlineProfiles={recovery.onlineName};
    recovery.onlineKeys={settings.onlineKeys[index]};
    for(const auto& style:settings.profileStyles)if(style.id==id)recovery.profileStyles.push_back(style);
    for (const auto& look:settings.savedLooks) if (look.owner==id) recovery.savedLooks.push_back(look);
    for(const auto& entry:settings.onlineFriends)if(entry.owner==id)recovery.onlineFriends.push_back(entry);
    validate_settings(recovery);
    return recovery;
}
void restore_profile(Settings& settings, const Settings& recovery) {
    validate_settings(recovery);
    if(recovery.onlineProfiles.size()!=1 || recovery.onlineKeys.size()!=1)
        throw std::runtime_error("This file is not a profile recovery backup");
    if(settings.onlineProfiles.size()>=32)throw std::runtime_error("Remove a profile before restoring another");
    for(size_t i=0;i<settings.onlineProfiles.size();++i) {
        const auto key=[](const std::string& name) {
            std::string result;
            for(unsigned char c:name) {
                if(c>='A' && c<='Z')result.push_back(char(c+32));
                else if((c>='a' && c<='z') || (c>='0' && c<='9') || c>=0x80)result.push_back(char(c));
            }
            return result;
        };
        const auto a=key(settings.onlineProfiles[i]),b=key(recovery.onlineProfiles[0]);
        if(a==b || (i<settings.onlineKeys.size() && settings.onlineKeys[i]==recovery.onlineKeys[0]))
            throw std::runtime_error("That profile is already available on this PC");
    }
    Settings next=settings;
    next.onlineKeys.resize(next.onlineProfiles.size());
    next.onlineProfiles.push_back(recovery.onlineProfiles[0]);
    next.onlineKeys.push_back(recovery.onlineKeys[0]);
    next.onlineName=recovery.onlineProfiles[0];
    for (const auto& look:recovery.savedLooks) {
        next.savedLooks.erase(std::remove_if(next.savedLooks.begin(),next.savedLooks.end(),[&](const auto& existing){
            return existing.owner==look.owner && existing.slot==look.slot;
        }),next.savedLooks.end());
        next.savedLooks.push_back(look);
    }
    for(const auto& style:recovery.profileStyles) {
        if(std::none_of(next.profileStyles.begin(),next.profileStyles.end(),[&](const auto& existing){return existing.id==style.id;}))
            next.profileStyles.push_back(style);
    }
    for(const auto& entry:recovery.onlineFriends) {
        if(std::none_of(next.onlineFriends.begin(),next.onlineFriends.end(),[&](const auto& existing){return existing.id==entry.id && existing.owner==entry.owner;}))
            next.onlineFriends.push_back(entry);
    }
    validate_settings(next);settings=std::move(next);
}
std::wstring quote_argument(const std::wstring &v) {
    std::wstring result = L"\"";
    size_t slashes = 0;
    for (wchar_t c : v) {
        if (c == L'\\') {
            ++slashes;
            continue;
        }
        if (c == L'\"') {
            result.append(slashes * 2 + 1, L'\\');
            result += c;
        } else {
            result.append(slashes, L'\\');
            result += c;
        }
        slashes = 0;
    }
    result.append(slashes * 2, L'\\');
    result += L'\"';
    return result;
}
}
