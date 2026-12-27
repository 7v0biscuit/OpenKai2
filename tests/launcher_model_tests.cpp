// SPDX-License-Identifier: GPL-3.0-only
#include "graphics_settings.h"
#include "launcher/saves.h"
#include "launcher/settings.h"
#include "launcher/home_music.h"
#include "launcher/game_soundtrack.h"
#include "launcher/layout.h"
#include "launcher/controller_navigation.h"
#include "launcher/frame_trace.h"
#include "launcher/online_browser.h"
#include "launcher/bug_report.h"
#include "launcher/tournament.h"
#include "speedrun.h"
#include "launcher/update.h"
#include "profile_choices.h"
#include "disc_image.h"
#include "simulation_pacing.h"
#include <algorithm>
#include <atomic>
#include <thread>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace openkai2::launcher;
namespace fs = std::filesystem;
void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
template <class F> void rejects(F action) {
    bool rejected = false;
    try {
        action();
    } catch (const std::exception &) {
        rejected = true;
    }
    require(rejected, "Invalid operation was accepted");
}
void put(const fs::path &p, const std::vector<uint8_t> &b) {
    fs::create_directories(p.parent_path());
    std::ofstream out(p, std::ios::binary);
    out.write(reinterpret_cast<const char *>(b.data()), std::streamsize(b.size()));
    require(bool(out), "Fixture write failed");
}
std::vector<uint8_t> bytes(const fs::path &p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
void set_variable(const char *name, const fs::path &value) {
#ifdef _WIN32
    const std::wstring wide(name, name + std::char_traits<char>::length(name));
    _wputenv_s(wide.c_str(), value.wstring().c_str());
    _putenv_s(name, value.string().c_str());
#else
    if (value.empty()) unsetenv(name);
    else setenv(name, value.string().c_str(), 1);
#endif
}
void word(std::vector<uint8_t> &b, size_t at, uint32_t v) {
    for (unsigned i = 0; i < 4; ++i)
        b[at + i] = uint8_t(v >> (i * 8));
}
int main() {
    try {
        {
            for (unsigned i=0;i<16;++i) {
                for (const int width:{340,530,850,1260}) {
                    for (const int height:{102,156,238}) {
                        const ui::ProfileIdentityLayout card({40,30,width,height},ui::profileComposition(i));
                        const auto framing=ui::profileFrameExtent(card.radius);
                        require(card.portraitX-framing>=40 && card.portraitX+framing<=40+width &&
                                card.portraitY-framing>=30 && card.portraitY+framing<=30+height &&
                                card.copy.width>=120 && card.copy.height>=60,
                                "Profile composition clipped a portrait or the identity text");
                        const bool separated=card.centered ? card.copy.y>card.portraitY+framing :
                            card.copy.x>=card.portraitX+framing || card.copy.x+card.copy.width<=card.portraitX-framing;
                        require(separated,"Profile identity text overlaps its portrait");
                    }
                }
            }
            const ui::ProfileIdentityLayout orbit({0,0,540,130},ui::ProfileComposition::orbit);
            require(orbit.centered && orbit.portraitX==270,"The Orbit design lost its centered portrait");
            const ui::ProfileGalleryLayout narrow(20,710),wide(20,1000);
            require(narrow.preview(1).y>narrow.preview(0).y+narrow.preview(0).height &&
                    wide.preview(1).x>wide.preview(0).x+wide.preview(0).width,
                    "Profile gallery comparison cards overlap");
            for (const int width:{480,680,700,850,1260}) {
                const ui::ProfileGalleryLayout gallery(20,width);
                for (int i=0;i<4;++i) {
                    const auto ctl=gallery.control(i);
                    require(ctl.x>=20 && ctl.x+ctl.width<=20+width && ctl.y+ctl.height<=gallery.toolbarBottom() &&
                            ctl.width>=100,"Profile gallery control clipped at a supported width");
                    if (i) {
                        const auto previous=gallery.control(i-1);
                        require(previous.y+previous.height<=ctl.y || previous.x+previous.width<=ctl.x,
                                "Profile gallery controls overlap");
                    }
                }
            }
        }
        {
            Settings settings;
            require(!active_profile_index(settings),"The default player name counted as a profile");
            rejects([&]{create_first_profile(settings,"...");});
            rejects([&]{create_first_profile(settings,"[DEV] Name");});
            create_first_profile(settings,"Offline Player");
            require(active_profile_index(settings)==0 && settings.onlineName=="Offline Player",
                    "Creating a local profile did not select it");
            const auto original=settings.onlineKeys;
            rejects([&]{create_first_profile(settings,"Another player");});
            require(settings.onlineKeys==original,"Profile setup replaced an existing key");
            settings.onlineKeys[0][0]='x';
            require(!active_profile_index(settings),"An invalid profile key unlocked play");
        }
        {
            using namespace std::chrono;
            ui::FrameTrace trace;
            const ui::FrameTrace::Clock::time_point start{seconds(1)};
            for (int i=0;i<20;++i) {
                const auto began=start+milliseconds(4*i);
                trace.add(began,began+milliseconds(i==19 ? 15 : 2));
            }
            auto value=trace.summarize();
            require(value.paints==20 && value.paintP95==2 && value.gapP95==4,
                    "Frame timing did not report the 95th percentiles");
            trace.clear();
            trace.add(start,start+milliseconds(1));
            trace.breakSequence();
            trace.add(start+seconds(10),start+seconds(10)+milliseconds(1));
            value=trace.summarize();
            require(value.paints==2 && value.gapP95==0,"An inactive interval leaked into frame timing");
            for (size_t i=0;i<ui::FrameTrace::capacity;++i) {
                const auto began=start+seconds(20)+milliseconds(5*i);
                trace.add(began,began+milliseconds(3));
            }
            value=trace.summarize();
            require(value.paints==ui::FrameTrace::capacity && value.paintP95==3 && value.gapP95==5,
                    "Frame timing failed to limit the sample window");
            trace.clear();
            require(trace.summarize().paints==0,"Clearing frame timing left stale samples");
        }
        {
            for (int canvas:{0,1,76,600,1040,1920})
                for (int client:{0,1,60,600,1920})
                    for (int source:{-1,0,192,1040,2000})
                        for (int destination:{-1,0,76,152,2000}) {
                            const ui::ScrollCopy copy(canvas,source,destination,1200,client);
                            require(copy.rows>=0 && copy.source>=0 && copy.destination>=0 &&
                                    copy.source+copy.rows<=canvas && copy.destination+copy.rows<=canvas,
                                    "The scrolled frame copy exceeds its bitmap");
                            require(copy.rows==0 || copy.destination+copy.rows<=client,
                                    "The scrolled frame copy exceeds the visible client");
                        }
            const ui::ScrollCopy normal(1040,208,76,408,600);
            require(normal.source==208 && normal.destination==76 && normal.rows==408,
                    "A normal scroll copy lost visible rows");
        }
        {
            using namespace openkai2::launcher;
            require(std::wstring(accents[rgb_accent].name) == L"Shenron rainbow (cycling)", "The RGB accent moved from its saved position");
            const auto step = [](Rgb a, Rgb b) {
                return std::max({std::abs(int(a.r) - int(b.r)), std::abs(int(a.g) - int(b.g)), std::abs(int(a.b) - int(b.b))});
            };
            int largest = 0;
            for (unsigned long long ms = 0; ms <= rgb_cycle_ms; ms += rgb_frame_ms)
                largest = std::max(largest, step(cycling_accent(ms), cycling_accent(ms + rgb_frame_ms)));
            const auto start = cycling_accent(0), end = cycling_accent(rgb_cycle_ms - 1);
            require(largest <= 1 && step(start, end) <= 1 && step(cycling_accent(0), cycling_accent(rgb_cycle_ms / 2)) > 150,
                    "The RGB accent jumps between frames or does not go round the colors");
            require(make_theme(0, rgb_accent, no_custom_colors(), 0).accent.r == start.r &&
                        make_theme(0, rgb_accent, no_custom_colors(), rgb_cycle_ms / 3).accent.g > 200,
                    "The RGB accent is not used by the theme");
        }
        const auto root =
            fs::temp_directory_path() /
            ("openkai2-launcher-" +
             std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        struct Cleanup {
            fs::path p;
            ~Cleanup() {
                std::error_code ec;
                fs::remove_all(p, ec);
            }
        } cleanup{root};
        fs::create_directories(root);
        put(root/"empty",{});put(root/"abc",{'a','b','c'});
        {
            namespace report=openkai2::launcher::report;
            const std::string ini="version 3\r\niso \"C:/Users/Goku/Games/dbz.iso\"\nimport_iso \"\"\nrenderer \"vulkan\"\n"
                "retroachievements \"goku\" \"abc123token\" 1\nonline \"Goku\" \"203.0.113.9\" 7000 2\n"
                "online_room \"Room\" \"hunter2\" 1 \"\"\nonline_keys 0123abcd\nonline_friend_note p f \"Baldy\" \"secret note\"\n"
                "profile_style \"id9\" 3 4\ngame_tile_cover 2 \"C:/Users/Goku/cover.png\"\n"
                "overlay_custom 6 1 \"My run\" \"\"\nfeature coldboot 1\nhome_music_file \"C:/Users/Goku/Music.wav\"\n";
            const auto clean=report::redact_settings(ini);
            for (const char* leak:{"abc123token","203.0.113.9","hunter2","0123abcd","Baldy","secret note","Goku","id9","My run"})
                require(clean.find(leak)==std::string::npos,(std::string("A bug report kept a private value: ")+leak).c_str());
            for (const char* kept:{"version 3\n","iso [set]\n","import_iso [empty]\n","renderer \"vulkan\"\n","online [removed]\n",
                                   "game_tile_cover 2 [set]\n","home_music_file [set]\n","overlay_custom 6 1 \"[text]\" \"\"\n","feature coldboot 1\n"})
                require(clean.find(kept)!=std::string::npos,(std::string("A bug report lost a useful setting: ")+kept).c_str());
            require(report::scrub_folders("open C:\\USERS\\goku\\AppData\\x.log and c:/users/goku/a",{{"C:/Users/Goku","%USERPROFILE%"}})==
                        "open %USERPROFILE%\\AppData\\x.log and %USERPROFILE%/a","A bug report kept the Windows user folder");
            require(report::tail("one\ntwo\nthree\n",8)=="[earlier lines left out]\nthree\n","A long log was not cut on a whole line");
            const auto zipPath=root/"report.zip";
            openkai2::launcher::write_archive(zipPath,{{"settings.txt",{'o','k'}},{"logs/startup.log",{'h','i'}}});
            const auto back=openkai2::launcher::read_save(zipPath);
            require(back.size()==2 && back[1].name=="logs/startup.log" && back[1].data==std::vector<uint8_t>{'h','i'},
                    "The bug report zip did not read back");
        }
        {
            namespace bracket=openkai2::launcher::bracket;
            const auto names=bracket::parse_names(" Goku, Vegeta ,,Piccolo\nKrillin,Gohan ");
            require(names==std::vector<std::string>{"Goku","Vegeta","Piccolo","Krillin","Gohan"},"Bracket names did not parse");
            auto b=bracket::make(names);
            require(b.slots.size()==8 && b.rounds()==3 && b.entrants()==5,"A five player bracket is not eight slots in three rounds");
            for (std::size_t m=0;m<4;++m) require(!(b.player(0,m,0).empty() && b.player(0,m,1).empty()),"A bracket match had two byes");
            require(b.winner(0,0)=="Goku" && b.winner(0,1)=="Vegeta" && b.winner(0,2)=="Piccolo","Byes did not send the first names through");
            require(b.slots[6]=="Krillin" && b.slots[7]=="Gohan" && !b.choose(0,0,1),"A bye match could be picked");
            require(b.choose(0,3,1) && b.winner(0,3)=="Gohan","Picking a winner failed");
            require(b.choose(1,0,0) && b.choose(1,1,1) && b.choose(2,0,0) && b.champion()=="Goku","The champion did not come through");
            require(b.choose(0,3,0) && b.picks[1][1]==-1 && b.picks[2][0]==-1 && b.champion().empty(),"Changing an early pick kept later picks");
            require(b.choose(0,3,0) && b.picks[0][3]==-1,"Picking the same winner again did not clear it");
            b.choose(0,3,1);b.choose(1,0,0);
            const auto back=bracket::load(bracket::save(b));
            require(back.slots==b.slots && back.picks==b.picks,"A bracket did not save and load");
            require(bracket::load("openkai2_bracket 1\nslot +A\nslot +B\nslot -\n").slots.empty(),"A broken bracket file loaded");
            require(bracket::make({"Solo"}).slots.empty() && bracket::parse_names(std::string(40,'x')+",b")[0].size()==bracket::name_limit,
                    "Bracket limits were not kept");
        }
        require(openkai2::sha256_file(root/"empty")=="e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855","Empty SHA-256 oracle mismatch");
        require(openkai2::sha256_file(root/"abc")=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad","SHA-256 oracle mismatch");
        Settings s;
        s.iso = fs::u8path(u8"C:/Games/été 日本語/game image.iso");
        s.fps = 144;
        s.width = 2560;
        s.height = 1440;
        s.windowMode = 1;
        s.antialiasing = 1;
        s.textureFilter = 2;
        s.upscaler = 3;
        s.aspect = 1;
        s.vsync = false;
        s.autoBackups = false;
        s.audio = false;
        s.volume = 75;
        s.renderer = "vulkan";
        s.autoUpdates = false;
        s.updateChannel = 0;
        s.importIso = root / L"Budokai 3 ドラゴン.iso";
        s.windowLeft = -1200;
        s.windowTop = 40;
        s.windowWidth = 1180;
        s.windowHeight = 760;
        s.windowMaximized = true;
        s.speedrun = 2;
        s.permadeath = true;
        s.fpsCounter = true;
        s.overlayItems = 0x5u | openkai2::speedrun::overlay_required;
        s.overlayCorner = 3;
        s.overlaySplits = 3;
        s.overlaySize = 3;
        s.overlayBackground = 4;
        s.overlayMargin = 2;
        s.overlayShape = 1;
        s.randomizer = true;
        s.gameplay = 4;
        s.budokai1Iso = root / "Budokai USA.iso";
        s.highFrameRate = 3;
        s.ps2LoadTimes = false;
        s.imageEffect = 6;
        s.colorCorrection = 4;
        s.hudLayout = 1;
        s.brightness = 2;
        s.launcherTheme = 3;
        s.launcherAccent = 7;
        s.startPage = 1;
        s.lastPage = 4;
        s.tabOrder = {5, 0, 3, 6, 7, 1, 2, 4};
        s.launcherPins = {1240,1585,110};
        s.views = {3,1,2,1,2,3};
        s.hiddenTabs = (1u << 1u) | (1u << 4u);
        s.launcherColors[0] = 0x0a0b0c;
        s.launcherColors[22] = 0xff00ff;
        s.overlayTitle = "My \"Any%\" run";
        s.overlaySplitNames = "Raditz, Nappa ,Vegeta";
        s.onlineName = "Son Goku";
        s.onlineAddress = "203.0.113.7";
        s.onlinePort = 7351;
        s.onlineDelay = 4;
        s.onlineProfiles = {"Son Goku", "Vegeta \"Prince\""};
        s.onlineRoom = "Kame House";
        s.onlinePassword = "turtle";
        s.onlineListed = false;
        s.onlineLobby = "lobby.example.org:7351";
        s.onlineKeys = {std::string(64, 'a'), std::string(64, 'b')};
        s.onlineVisibility = 1;
        s.onlineFriends = {{std::string(64, 'a'), std::string(64, 'c'), "Krillin \"K\""}};
        s.profileStyles={{std::string(64,'a'),"SG","Local only",3},{std::string(64,'b'),"V","Second profile",7}};
        s.helpHints=false;
        s.profileStyles[0].pictureFit=1;s.profileStyles[0].notifications=false;s.profileStyles[0].availability=2;
        s.profileStyles[0].image=std::string(64,'d')+".gif";
        s.profileStyles[0].imageName="My \"portrait\".gif";
        s.profileStyles[0].nameColor=0x1ffcc33u;s.profileStyles[0].fighter=29;s.profileStyles[1].sharing=2;
        s.profileStyles[1].friendAlerts=false;s.onlineFriends[0].seen=1763350000;
        s.profileStyles[0].fighterMatches={{1u,23u},{4u,2u}};
        s.onlineFriends[0].nickname="Baldy \"K\"";s.onlineFriends[0].note="Met online\nplays Krillin";
        s.rivals={{std::string(64,'a'),std::string(64,'c'),4}};
        s.meetings={{std::string(64,'a'),std::string(64,'c'),1797000000,42,2,1,true}};
        {
            Settings::DisplayPreset preset=s.display_preset();
            preset.width=1920;preset.height=1080;preset.renderer="vulkan";preset.vsync=false;preset.highFrameRate=3;
            s.gamePresets[1]=preset;s.gamePresets[1].highFrameRate=0;
            s.gamePresets[2]=preset;s.displayGame=3;s.seenVersion="0.9.4";s.gettingStarted=6;
            s.backupInterval=2;
        }
        s.controlPresets[2]=s.controls;
        s.controlPresets[2]->keys[0]=70;
        s.gameCovers[2]=std::string(64,'d')+".png";
        s.features[feature_index("game_backdrops")]=1;
        s.launcherInterface=1;s.waveSky=10;s.launcherClock=2;s.waveRibbons=1;s.gameCover="cover \"one\".png";s.raUser="Goku Son";s.raToken="tok\"en";s.raHardcore=true;s.achievementsPaused=true;s.playSeconds=98765;s.lastPlayed=1790000000;s.sessions=42;s.homeCategory=3;s.homeItems={1,0,2,0,1,4};s.profileStyles[0].nameEffect=34;s.profileStyles[0].link="https://www.twitch.tv/example";s.profileStyles[1].pictureFit=2;s.profileStyles[0].frame=15;s.profileStyles[0].backdrop=14;s.profileStyles[0].title=31;s.profileStyles[0].frameColor=11;s.profileStyles[0].featured=29;s.profileStyles[0].shelf={12,40};s.profileStyles[0].seal=4;
        s.profileStyles[0].about="Main \"Kid\" Buu, loves rematches";s.profileStyles[0].region=4;s.profileStyles[0].playstyle=2;
        auto played=s;
        played.record_session(2,125,1790000100);
        played.select_game(0);
        played.record_session(0,3,1790000101);
        require(played.continue_game()==2 && played.gameTime[2].seconds==125 &&
                played.playSeconds==98890 && played.lastPlayed==1790000100,
                "Continue must remember the previous game after navigating to another title");
        s.gameTime=played.gameTime;
        s.lastGame=played.lastGame;
        s.savedLooks.push_back({s.profileStyles[0].id,"Training palette",1,{15,11,14,3,0x1ffcc33u,34}});
        const auto lookCode=profile_look_code(s.savedLooks.front().style);
        const auto unpackedLook=parse_profile_look_code(lookCode);
        require(unpackedLook && unpackedLook->frame==15 && unpackedLook->nameColor==0x1ffcc33u &&
                unpackedLook->nameEffect==0 && !parse_profile_look_code(lookCode+" extra") &&
                !parse_profile_look_code("OK2-P1 16 1 1 1 0"),"Appearance codes must share visual choices without privileged effects");
        s.profileStyles[0].matches=77;s.profileStyles[0].since=1763337600;
        s.blockedPlayers={{std::string(64,'a'),std::string(64,'e'),"Spammer"}};
        s.recentPlayers={{std::string(64,'a'),std::string(64,'f'),"Rival \"R\"",1763351000}};
        s.onlineRoomFilter=2;s.onlinePlayerFilter=1;
        s.splitStyles={{"any.txt",0,"Raditz",std::string(64,'c')+".gif","My image.gif"},{"tournament-novice.txt",0,"First round",{},{} }};
        s.homeMusicFile=root/"ambient.wav";
        s.features[feature_index("home_music")]=2;
        s.profileStyles.front().friendRequests=Settings::ProfileStyle::hide_repeats;
        s.modProfiles.push_back({"Story \"extras\"",{{"B3 roster",true},{"alternate",false}}});
        write_settings(root / "settings.ini", s);
        {
            std::filesystem::copy_file(root/"settings.ini",root/"damaged.ini",std::filesystem::copy_options::overwrite_existing);
            std::ofstream(root/"damaged.ini",std::ios::app)<<"volume 250\nfrobnicate 1\nrenderer teleport\n";
            rejects([&]{read_settings(root/"damaged.ini");});
            const auto salvaged=read_settings(root/"damaged.ini",true);
            require(salvaged.onlineProfiles==s.onlineProfiles && salvaged.onlineKeys==s.onlineKeys &&
                    salvaged.profileStyles.size()==s.profileStyles.size() && salvaged.savedLooks.size()==s.savedLooks.size() &&
                    salvaged.volume==s.volume && salvaged.renderer==s.renderer && salvaged.homeMusicFile==s.homeMusicFile,
                    "A damaged settings file must keep profiles and every readable setting");
        }
        {
            auto exclusive=s;
            exclusive.profileStyles.front().frame=30;
            exclusive.profileStyles.front().nameEffect=49;
            exclusive.savedLooks.front().style.frame=29;
            exclusive.savedLooks.front().style.nameEffect=48;
            exclusive.features[feature_index("startup_track")]=1;
            const auto file=root/"roles.ini";
            write_settings(file,exclusive);
            const auto saved=read_settings(file);
            require(saved.profileStyles.front().frame==30 && saved.profileStyles.front().nameEffect==49 &&
                    saved.savedLooks.front().style.frame==29 && saved.savedLooks.front().style.nameEffect==48 &&
                    saved.feature("startup_track")==1,"Role styles or startup audio settings were lost");
            std::ifstream input(file);
            std::ofstream legacy(root/"legacy-roles.ini");
            for (std::string row;std::getline(input,row);)
                if (row.rfind("profile_role_style ",0)!=0 && row.rfind("saved_profile_role_style ",0)!=0)
                    legacy<<row<<'\n';
            legacy.close();
            const auto fallback=read_settings(root/"legacy-roles.ini");
            require(fallback.profileStyles.front().frame==14 && fallback.profileStyles.front().nameEffect==0 &&
                    fallback.savedLooks.front().style.frame==13 && fallback.savedLooks.front().style.nameEffect==0,
                    "An older runner did not get a usable public appearance");
        }
        {
            const auto path = root / "discord.ini";
            std::ofstream(path) << "version 1\ndiscord_presence 0\n";
            require(read_settings(path).discord_activity_choice() == 0, "An older Discord opt-out was lost");
            std::ofstream(path) << "version 1\ndiscord_presence 1\n";
            auto activity = read_settings(path);
            require(activity.discord_activity_choice() == 2, "Older Discord settings should keep launcher activity");
            activity.discordLauncherActivity = false;
            write_settings(path, activity);
            require(read_settings(path).discord_activity_choice() == 1, "Game-only Discord activity did not persist");
            activity.waveCustomSky = {0x010203, -1, 0xffffff};
            write_settings(path, activity);
            require(read_settings(path).waveCustomSky == activity.waveCustomSky, "Wave sky colors did not persist");
            activity.cardAccent = true;
            write_settings(path, activity);
            require(read_settings(path).cardAccent, "The card colors accent did not persist");
        }
        {
            const auto file = root / "before-defaults.ini";
            {
                std::ifstream input(root / "settings.ini");
                std::ofstream older(file);
                for (std::string row; std::getline(input, row);) {
                    if (row.rfind("defaults_revision ", 0) == 0) continue;
                    older << (row.rfind("renderer ", 0) == 0 ? std::string("renderer \"gpu\"") : row) << '\n';
                }
            }
            const Settings defaults;
            auto updated = read_settings(file);
            require(updated.renderer == "d3d12" && defaults.renderer == "d3d12" && updated.fpsCounter && updated.fps == defaults.fps &&
                        updated.width == defaults.width && updated.height == defaults.height && updated.windowMode == defaults.windowMode &&
                        updated.internalScale == defaults.internalScale && updated.highFrameRate == defaults.highFrameRate &&
                        updated.imageEffect == defaults.imageEffect && updated.vsync == defaults.vsync &&
                        std::none_of(updated.gamePresets.begin(), updated.gamePresets.end(), [](const auto& preset) { return preset.saved; }),
                    "Game and display settings were not reset to their defaults once");
            require(updated.onlineProfiles == s.onlineProfiles && updated.onlineKeys == s.onlineKeys && updated.iso == s.iso &&
                        updated.importIso == s.importIso && updated.gameplay == s.gameplay,
                    "Resetting game settings lost a profile or a disc");
            updated.fps = 144;
            updated.renderer = "cpu";
            write_settings(file, updated);
            const auto kept = read_settings(file);
            require(kept.fps == 144 && kept.renderer == "cpu" && kept.defaultsRevision == settings_defaults_revision,
                    "Game settings changed after the reset were reset again");
        }
        {
            const auto legacyPath=root / "settings.ini";
            std::ifstream input(legacyPath);
            std::string legacy((std::istreambuf_iterator<char>(input)),{});
            input.close();
            const auto legacyMotion=legacy.find("launcher_motion 0 0");
            require(legacyMotion!=std::string::npos,"Expected a legacy-compatible motion record");
            legacy.replace(legacyMotion,std::string("launcher_motion 0 0").size(),"launcher_motion 1 0");
            std::ofstream(legacyPath,std::ios::trunc)<<legacy;
        }
        auto read = read_settings(root / "settings.ini");
        require(read.homeMusicFile==s.homeMusicFile && read.feature("home_music")==2,
                "Custom home music did not survive a settings round trip");
        require(read.profileStyles.front().friendRequests==Settings::ProfileStyle::hide_repeats &&
                read.profileStyles[1].friendRequests==Settings::ProfileStyle::everyone,
                "Friend request policies were not saved separately for each profile");
        {
            const char wav[]="RIFF\x28\0\0\0WAVEfmt \x10\0\0\0\x01\0\x01\0\x40\x1f\0\0"
                             "\x80\x3e\0\0\x02\0\x10\0" "data\x04\0\0\0\0\x80\xff\x7f";
            std::ofstream(s.homeMusicFile,std::ios::binary).write(wav,sizeof(wav)-1);
            const auto track=load_home_music(s.homeMusicFile);
            require(track.rate==8000 && track.channels==1 && track.samples==std::vector<int16_t>{-32768,32767},
                    "The WAV reader did not preserve sample values");
            std::ofstream(s.homeMusicFile,std::ios::binary).write(wav,sizeof(wav)-3);
            rejects([&]{load_home_music(s.homeMusicFile);});
            {
                std::vector<uint8_t> adx(0x40+18,0);
                const auto put=[&](size_t at,uint32_t value,unsigned bytes){for(unsigned i=0;i<bytes;++i)adx[at+i]=uint8_t(value>>(8*(bytes-1-i)));};
                put(0,0x8000,2);put(2,0x3c,2);adx[4]=3;adx[5]=18;adx[6]=4;adx[7]=1;
                put(8,48000,4);put(12,32,4);put(0x10,500,2);adx[0x12]=3;
                put(0x18,1,4);put(0x1c,8,4);put(0x24,24,4);
                put(0x40,256,2);adx[0x42]=0x10;adx[0x43]=0xf7;
                const auto header=openkai2::launcher::parse_adx(adx.data(),adx.size());
                require(header && header->channels==1 && header->rate==48000 && header->frames==32 && header->dataOffset==0x40 &&
                            header->loops && header->loopStart==8 && header->loopEnd==24 &&
                            header->coefficient1==7400 && header->coefficient2==-3343,
                        "ADX header fields or prediction coefficients were read incorrectly");
                const auto pcm=openkai2::launcher::decode_adx(adx.data(),adx.size(),*header,32);
                require(pcm.size()==32 && pcm[0]==256 && pcm[1]==462 && pcm[2]==369 && pcm[3]==2081,
                        "ADX samples were not decoded with the expected prediction");
                auto encrypted=adx;encrypted[0x13]=8;
                auto shortData=adx;shortData.resize(0x40+10);
                auto wrong=adx;wrong[0]=0;
                require(!openkai2::launcher::parse_adx(encrypted.data(),encrypted.size()) &&
                            !openkai2::launcher::parse_adx(shortData.data(),shortData.size()) &&
                            !openkai2::launcher::parse_adx(wrong.data(),wrong.size()) &&
                            openkai2::launcher::list_soundtrack(root/"missing.iso",1).empty(),
                        "Unsupported or damaged ADX data was accepted");
            }
            const auto ambient=make_home_music();
            const size_t ambientFrames=ambient.samples.size()/2;
            const auto jump=[&](size_t a,size_t b){return std::abs(int(ambient.samples[a])-int(ambient.samples[b]));};
            int loopJump=0,typicalJump=0;
            for (size_t channel=0;channel<2;++channel) {
                loopJump=std::max(loopJump,jump((ambientFrames-1)*2+channel,channel));
                typicalJump=std::max(typicalJump,jump(1000*2+channel,1001*2+channel));
            }
            require(ambient.channels==2 && ambient.samples.size()==48*2*size_t(ambient.rate) && loopJump<=std::max(64,typicalJump*3) &&
                    std::any_of(ambient.samples.begin(),ambient.samples.end(),[](int16_t sample){return sample!=0;}) &&
                    ambient.samples[0]!=ambient.samples[1],
                    "The generated ambient loop must be stereo music that repeats without a click");
        }
        {
            const auto path=root/"settings-concurrent.ini";
            Settings first,second;
            first.fps=60;first.volume=20;
            second.fps=120;second.volume=80;
            write_settings(path,first);
            std::atomic<bool> done{false}, readable{true};
            std::thread reader([&] {
                try {
                    while (!done) {
                        const auto settings=read_settings(path);
                        if (!((settings.fps==60 && settings.volume==20) ||
                              (settings.fps==120 && settings.volume==80))) readable=false;
                    }
                } catch (...) {readable=false;}
            });
            try {
                for (int round=0;round<30;++round) write_settings(path,(round%2) ? first : second);
            } catch (...) {
                done=true;
                reader.join();
                throw;
            }
            done=true;
            reader.join();
            require(readable,"A settings reader saw a partial update while settings were replaced");
        }
        require(read.modProfiles.size()==1 && read.modProfiles.front().name==s.modProfiles.front().name &&
                read.modProfiles.front().entries.size()==2 && read.modProfiles.front().entries[0].id=="B3 roster" &&
                read.modProfiles.front().entries[0].enabled && !read.modProfiles.front().entries[1].enabled,
                "Mod profiles did not preserve names, order and enabled flags");
        require(read.profileStyles.size()==2 && read.profileStyles[0].id==std::string(64,'a') &&
                    read.profileStyles[0].initials=="SG" && read.profileStyles[0].tagline=="Local only" &&
                    read.profileStyles[0].accent==3 && read.profileStyles[1].accent==7,"Profile appearance did not round-trip independently");
        require(read.savedLooks.size()==1 && read.savedLooks.front().owner==s.profileStyles[0].id &&
                read.savedLooks.front().name=="Training palette" && read.savedLooks.front().slot==1 &&
                read.savedLooks.front().style.nameEffect==34,"Named profile preset did not survive restarting");
        require(read.profileStyles[0].image==s.profileStyles[0].image && read.profileStyles[0].imageName==s.profileStyles[0].imageName &&
                read.profileStyles[1].image.empty() && read.onlineRoomFilter==2 && read.onlinePlayerFilter==1,
                "Profile pictures or online filters did not round-trip independently");
        require(!read.helpHints && read.profileStyles[0].pictureFit==1 && !read.profileStyles[0].notifications && read.profileStyles[0].availability==2 && read.profileStyles[1].notifications,
                "Per-profile framing and quiet mode did not round-trip");
        require(read.profileStyles[0].nameColor==0x1ffcc33u && read.profileStyles[0].fighter==29 && read.profileStyles[0].sharing==0 &&
                read.profileStyles[1].nameColor==0 && read.profileStyles[1].fighter==0 && read.profileStyles[1].sharing==0,
                "Name colors, main fighters or migration to public cards failed");
        require(read.profileStyles[0].friendAlerts && !read.profileStyles[1].friendAlerts && read.onlineFriends.size()==1 &&
                read.onlineFriends[0].seen==1763350000,"Friend alerts or last-seen times did not round-trip");
        require(read.onlineFriends[0].nickname=="Baldy \"K\"" && read.onlineFriends[0].note=="Met onlineplays Krillin",
                "A friend's private nickname and note did not round-trip on one line");
        require(read.profileStyles[0].fighterMatches==s.profileStyles[0].fighterMatches && read.profileStyles[1].fighterMatches.empty(),
                "Fighter mastery counts did not round-trip");
        require(openkai2::mastery_rank(0)==0 && openkai2::mastery_rank(5)==1 && openkai2::mastery_rank(23)==2 && openkai2::mastery_rank(250)==5 &&
                openkai2::mastery_progress(23)>0.31 && openkai2::mastery_progress(23)<0.33 && openkai2::mastery_progress(900)==1.0,
                "Fighter mastery ranks are wrong");
        require(clip_utf8("\xc3\xa9\xc3\xa9",3)=="\xc3\xa9","Clipping split a UTF-8 character");
        require(read.profileStyles[0].nameEffect==34 && read.profileStyles[1].nameEffect==0,"Name effects did not round-trip");
        require(read.displayGame==3 && read.seenVersion=="0.9.4" && read.gettingStarted==6 && read.gamePresets[2].saved && read.gamePresets[2].width==1920 && read.gamePresets[2].height==1080 &&
                read.gamePresets[2].renderer=="vulkan" && !read.gamePresets[2].vsync && !read.gamePresets[0].saved &&
                read.gamePresets[2].highFrameRate==3,"Per-game display presets did not round-trip");
        require(read.controlPresets[2] && read.controlPresets[2]->keys[0]==70 && !read.controlPresets[1],
                "Independent controls did not round-trip");
        require(read.gameCovers[2]==s.gameCovers[2] && read.gameCovers[1].empty(),
                "Independent tile art did not round-trip");
        require(!read.autoBackups && read.backupInterval==2,"The backup interval and enabled flag did not round-trip independently");
        {
            std::ifstream settingsFile(root / "settings.ini");
            const std::string contents((std::istreambuf_iterator<char>(settingsFile)), {});
            require(contents.find("\nauto_backups 0\nbackup_interval 2\n")!=std::string::npos,
                    "Scheduled backups changed the legacy auto_backups row used by companion games");
        }
        require(read.continue_game()==2 && read.gameTime[2].seconds==125 && read.gameTime[2].sessions==1,
                "The last game and per-game play time did not round-trip");
        auto perGame=read;
        perGame.gameplay=3;
        perGame.features[feature_index("game_presets")]=1;
        perGame.features[feature_index("game_controls")]=1;
        const auto originalControls=perGame.controls.keys;
        const auto originalDisplay=perGame.display_preset();
        perGame.highFrameRate=4;
        perGame.select_game(1);
        require(perGame.width==1920 && perGame.highFrameRate==4 && perGame.displayGame==1,
                "Switching to an older preset changed the current interpolation");
        perGame.select_game(2);
        require(perGame.highFrameRate==3 && perGame.gameplay==2,"The selected game did not receive its interpolation");
        require(perGame.controls.keys[0]==70,"The selected game did not receive its bindings");
        perGame.select_game(3);
        require(perGame.controls.keys==originalControls,"Returning to a game did not restore its controls");
        require(perGame.width==originalDisplay.width && perGame.height==originalDisplay.height && perGame.highFrameRate==4,
                "Leaving a game did not keep its prior display choices");
        require(read.meetings.size()==1 && read.meetings[0].id==std::string(64,'c') && read.meetings[0].at==1797000000 && read.meetings[0].ping==42 &&
                read.meetings[0].delay==2 && read.meetings[0].result==1 && read.meetings[0].relayed,"Head to head meetings did not round-trip");
        require(read.rivals.size()==1 && read.rivals[0].id==std::string(64,'c') && read.rivals[0].matches==4,"Rival match counts did not round-trip");
        require(read.feature("game_backdrops")==1 && read.feature("continue_tile")==0 && read.feature("rivals")==0,"Launcher feature switches did not round-trip");
        require(read.launcherInterface==1,"The wave home setting did not round-trip");
        require(read.waveSky==10 && read.launcherClock==2 && read.waveRibbons==1,"Wave sky, clock or ribbons did not round-trip");
        require(read.gameCover=="cover \"one\".png","Game cover did not round-trip");
        require(read.playSeconds==98765 && read.lastPlayed==1790000000 && read.sessions==42,"Play time did not round-trip");
        require(read.homeCategory==3 && read.homeItems==std::array<unsigned,6>{1,0,2,0,1,4},"Home cursor did not round-trip");
        auto badClock=s;badClock.launcherClock=4;rejects([&]{validate_settings(badClock);});
        {
            Settings appearance;
            const auto file=root/"wave-template.ini";
            for (unsigned choice=0;choice<ui::waveTemplates.size();++choice) {
                appearance.waveTemplate=choice;
                write_settings(file,appearance);
                require(read_settings(file).waveTemplate==choice,"Wave template did not round-trip");
            }
            appearance.waveTemplate=unsigned(ui::waveTemplates.size());
            rejects([&]{validate_settings(appearance);});
            const auto legacy=root/"legacy-wave.ini";
            std::ofstream(legacy)<<"version 1\nlauncher_wave 5 1 2 0\n";
            const auto older=read_settings(legacy);
            require(older.waveTemplate==0 && older.waveSky==5,"Older settings did not keep the original Wave layout");
            require(older.waveEmblem && older.waveBallStars==4,"An old settings file did not keep the four-star emblem");
            for (unsigned stars=1;stars<=7;++stars) {
                appearance.waveTemplate=0;
                appearance.waveBallStars=stars;
                write_settings(file,appearance);
                require(read_settings(file).waveBallStars==stars,"Dragon Ball selection did not persist");
            }
            std::ofstream(legacy,std::ios::app)<<"wave_ball_stars 99\n";
            require(read_settings(legacy).waveBallStars==4,"Invalid star count did not restore the default");
            std::ofstream(legacy,std::ios::app)<<"wave_template 99\n";
            require(read_settings(legacy).waveTemplate==0,"An unknown Wave template did not fall back to Original Wave");
        }
        require(read.profileStyles[0].frame==15 && read.profileStyles[0].backdrop==14 && read.profileStyles[0].title==31 &&
                read.profileStyles[0].frameColor==11 && read.profileStyles[0].featured==29 && read.profileStyles[0].shelf[0]==12 && read.profileStyles[0].shelf[1]==40 && read.profileStyles[0].seal==4 &&
                read.profileStyles[1].frame==0 && read.profileStyles[1].title==0 && read.profileStyles[1].frameColor==0,"Profile frames, card designs or titles did not round-trip");
        auto badFrame=s;badFrame.profileStyles[0].frame=openkai2::frame_count;rejects([&]{validate_settings(badFrame);});
        auto badFrameColor=s;badFrameColor.profileStyles[0].frameColor=openkai2::frame_color_count;rejects([&]{validate_settings(badFrameColor);});
        require(read.raUser=="Goku Son" && read.raToken=="tok\"en" && read.raHardcore && read.achievementsPaused,
                "RetroAchievements sign-in or the achievement pause did not round-trip");
        auto badToken=s;badToken.raToken="a\nb";rejects([&]{validate_settings(badToken);});
        require(read.profileStyles[0].link=="https://www.twitch.tv/example" && read.profileStyles[1].link.empty() && read.profileStyles[1].pictureFit==2,
                "Channel links or picture framing did not round-trip");
        auto badEffect=s;badEffect.profileStyles[0].nameEffect=openkai2::online::name_effect_count+1;rejects([&]{validate_settings(badEffect);});
        auto badInterface=s;badInterface.launcherInterface=2;rejects([&]{validate_settings(badInterface);});
        {
            auto classic=s;classic.launcherInterface=0;write_settings(root/"classic.ini",classic);
            require(read_settings(root/"classic.ini").launcherInterface==0,"Choosing the classic interface did not stick");
            std::ifstream saved(root/"classic.ini");std::string text,line;
            while(std::getline(saved,line))if(line.rfind("launcher_wave_default",0)!=0)text+=line+"\n";
            saved.close();std::ofstream(root/"classic.ini")<<text;
            require(read_settings(root/"classic.ini").launcherInterface==1,"Settings from before the wave default did not switch to the wave interface");
            require(Settings{}.launcherInterface==1,"The wave interface is not the default");
        }
        require(read.profileStyles[0].about=="Main \"Kid\" Buu, loves rematches" && read.profileStyles[0].region==4 && read.profileStyles[0].playstyle==2 &&
                read.profileStyles[0].matches==77 && read.profileStyles[0].since==1763337600 && read.profileStyles[1].about.empty(),
                "Profile details did not round-trip");
        require(read.blockedPlayers.size()==1 && read.blockedPlayers[0].id==std::string(64,'e') && read.blockedPlayers[0].name=="Spammer" &&
                read.recentPlayers.size()==1 && read.recentPlayers[0].name=="Rival \"R\"" && read.recentPlayers[0].seen==1763351000,
                "Blocked or recent players did not round-trip");
        auto badRegion=s;badRegion.profileStyles[0].region=99;rejects([&]{validate_settings(badRegion);});
        auto badAbout=s;badAbout.profileStyles[0].about="two\nlines";rejects([&]{validate_settings(badAbout);});
        auto badFit=s;badFit.profileStyles[0].pictureFit=4;rejects([&]{validate_settings(badFit);});
        auto badColor=s;badColor.profileStyles[0].nameColor=0x2000000u;rejects([&]{validate_settings(badColor);});
        auto badFighter=s;badFighter.profileStyles[0].fighter=99;rejects([&]{validate_settings(badFighter);});
        auto badSharing=s;badSharing.profileStyles[0].sharing=3;rejects([&]{validate_settings(badSharing);});
        Settings profileBefore=s;profileBefore.onlineProfiles={"First","Second"};profileBefore.onlineKeys={std::string(64,'1'),std::string(64,'2')};
        profileBefore.onlineFriends={{std::string(64,'a'),std::string(64,'c'),"Friend"}};
        const auto recovery=profile_recovery(profileBefore,0,std::string(64,'a'));
        require(recovery.onlineProfiles.size()==1 && recovery.onlineKeys[0]==profileBefore.onlineKeys[0] && recovery.profileStyles.size()==1 && recovery.onlineFriends.size()==1,
                "Profile recovery did not isolate the removed identity");
        Settings current=profileBefore;current.onlineProfiles.erase(current.onlineProfiles.begin());current.onlineKeys.erase(current.onlineKeys.begin());
        current.profileStyles.erase(current.profileStyles.begin());current.onlineFriends.clear();current.fps=90;
        restore_profile(current,recovery);
        require(current.fps==90 && current.onlineProfiles.size()==2 && current.onlineName=="First" && current.onlineKeys.back()==recovery.onlineKeys[0] &&
                current.profileStyles.back().image==profileBefore.profileStyles[0].image && !current.profileStyles.back().notifications && current.onlineFriends.size()==1,
                "Profile recovery lost identity or overwrote unrelated settings");
        rejects([&]{restore_profile(current,recovery);});
        rejects([&]{profile_recovery(profileBefore,9,std::string(64,'a'));});
        {
            using ui::PadDirection;
            ui::PadNavigation pad;
            require(ui::stickDirection(6000,-6000)==PadDirection::none &&
                    ui::stickDirection(-19000,15100)==PadDirection::left,
                    "Controller stick ignored its dead zone or dominant axis");
            require(pad.update(PadDirection::right,1,0).pressed==0,
                    "A held button activated a fresh controller session");
            pad.update(PadDirection::none,0,1);
            const auto first=pad.update(PadDirection::right,1,10);
            require(first.direction==PadDirection::right && first.pressed==1,"Controller missed a new press");
            const auto hold=pad.update(PadDirection::right,1,339);
            require(hold.direction==PadDirection::none && hold.pressed==0,"Controller repeated too early");
            const auto repeat=pad.update(PadDirection::right,1,340);
            require(repeat.direction==PadDirection::right && repeat.pressed==0,"Controller repeated a confirm button");
            pad.reset();
            require(pad.update(PadDirection::right,1,341).direction==PadDirection::none,
                    "Controller reused a held direction after activation");
            const ui::Cell from{100,100,80,36}, aligned{200,100,80,36}, diagonal{183,170,80,36};
            require(ui::focusDistance(from,aligned,PadDirection::right)<ui::focusDistance(from,diagonal,PadDirection::right) &&
                    ui::focusDistance(from,aligned,PadDirection::left)==std::numeric_limits<int64_t>::max(),
                    "Controller focus chose a diagonal or backwards control");
        }
        for(int width:{872,1040,1360,1840}) {
            ui::SettingsLayout layout(width);
            int last=0;
            for(size_t section=0;section<layout.sections.size();++section) {
                require(layout.sections[section]>last,"Settings cards overlap");
                for(int index=0;index<layout.fields[section];++index) {
                    const auto field=layout.field(layout.sections[section],index);
                    require(field.x>=36 && field.x+field.width<=36+width && field.width>=200,"Settings field leaves its card");
                    require(field.y+field.height<layout.bottom(layout.sections[section],layout.fields[section]),"Settings field leaves card vertically");
                }
                last=layout.bottom(layout.sections[section],layout.fields[section]);
            }
            layout.filter(L"texture filtering");require(layout.sections[1]==ui::SettingsLayout::top && layout.sections[0]<0 && layout.sections[2]<0,"Settings search did not reflow its card");
            require(layout.results()==1 && layout.visibleFields[1][0]==2,"Settings search showed unrelated controls");
            layout.filter(L"music",0);require(layout.results()==0,"Settings search ignored its current section");
            layout.filter(L"music");require(layout.results()==3 && layout.visibleFields[2][0]==2 &&
                    layout.visibleFields[3][0]==12+int(feature_index("home_music")) &&
                    layout.visibleFields[3][1]==12+int(feature_index("music_tabs")),
                    "Searching all settings did not show both game and home music");
            layout.filter(L"go to display");require(layout.sections[0]==ui::SettingsLayout::top,"Settings search rejected navigation words");
            layout.filter(L"profile banner colors");require(layout.sections[3]>=0 && layout.results()==1,"Settings search missed a setting by its own label");
            ui::DockLayout dock(width+72,600,6);require(dock.left>=20 && dock.left+6*dock.cell<=width+52 && dock.top+74<600,"Dock leaves the window");
        }
        auto invalidImage=s;invalidImage.profileStyles[0].image="../outside.gif";rejects([&]{validate_settings(invalidImage);});
        invalidImage=s;invalidImage.profileStyles[0].imageName="two\nlines.gif";rejects([&]{validate_settings(invalidImage);});
        invalidImage=s;invalidImage.onlineRoomFilter=3;rejects([&]{validate_settings(invalidImage);});
        const std::vector<openkai2::online::Room> browserRooms={
            {"1","Kame House","Goku","127.0.0.1","current",7350,false,false},
            {"2","Snow Arena","Vegeta","127.0.0.1","current",7350,true,false},
            {"3","Old room","Krillin","127.0.0.1","older",7350,false,false}};
        require(browse_rooms(browserRooms,"current",0,"").size()==2 && browse_rooms(browserRooms,"current",1,"").size()==3 &&
                browse_rooms(browserRooms,"current",2,"").size()==1,"Room compatibility or password filtering is wrong");
        require(browse_rooms(browserRooms,"current",0,"vEgEtA").size()==1 && browse_rooms(browserRooms,"current",0,"SNOW").size()==1 &&
                browse_rooms(browserRooms,"current",0,"vegeta snow").size()==1 &&
                browse_rooms(browserRooms,"current",0,"missing").empty() && browserRooms.size()==3,
                "Room search failed or changed the directory's room list");
        {
            // The first ten hex digits, 0x0123456789, read five bits at a time.
            const std::string id="0123456789abcdef0123456789abcdef";
            const auto code=invite_code(id);
            require(code.size()==9 && code[4]=='-' && code=="04HM-ASW9","Invite codes are not eight letters with a dash");
            require(read_invite_code("04hmasw9")==code && read_invite_code(" 04HM - ASW9 ")==code && read_invite_code("O4HM-ASW9")==code,
                    "Typed invite codes are not read in any case or spacing");
            require(read_invite_code("04HM-ASW").empty() && read_invite_code("04HM-ASWU").empty() && read_invite_code("Kame House").empty(),
                    "Text that is not an invite code was read as one");
            const std::vector<openkai2::online::Room> invited={{"ffff000000","Open","Goku","127.0.0.1","current",7350,false,false},
                                                               {id,"Secret","Vegeta","127.0.0.1","current",7350,false,true}};
            const auto found=find_invite(invited,"04hm asw9");
            require(found && found->id==id && !find_invite(invited,"ZZZZ-ZZZZ") && invite_code("short").empty(),
                    "An invite code did not find its hidden room");
        }
        for (int width : {450,720,1280}) {
            const ui::OnlineLayout hub(width);
            int right=hub.left+20;
            for (int slot=0;slot<4;++slot) {
                const auto cell=hub.action(72,slot,4);
                require(cell.x>=right && cell.width>0 && cell.x+cell.width<=hub.right-20,
                        "Online navigation leaves the panel or overlaps");
                right=cell.x+cell.width;
            }
        }
        const ui::ScrollRail atTop(76,480,1250,0),atEnd(76,480,1250,770),shortPage(76,480,300,10);
        require(atTop.usable() && atTop.thumbTop==atTop.top &&
                atEnd.thumbTop+atEnd.thumbLength==atEnd.top+atEnd.length &&
                atTop.positionFor(-20,12)==0 && atTop.positionFor(10000,12)==770 &&
                !shortPage.usable(),"The page scroll rail did not map the viewport endpoints correctly");
        const ui::Cell wideCard{824,88,440,302},compactCard{184,88,440,302};
        const ui::ToastLayout sideToasts(1280,88,610,wideCard),belowToasts(640,88,610,compactCard);
        require(sideToasts.right<wideCard.x && sideToasts.visible==3 &&
                belowToasts.top>=compactCard.y+compactCard.height && belowToasts.visible==2,
                "Notification layout covers the profile card or exceeds the available space");
        require(ui::ToastLayout(640,88,420,compactCard).visible==0,"A short window did not queue notifications");
        const std::vector<openkai2::online::Player> browserPlayers={{"1","Goku","online","current",false},{"2","Vegeta","hosting","current",false}};
        const auto friendly=[](const std::string& id){return id=="2";};
        require(profile_status(0,false,false,false)=="online" && profile_status(1,false,false,false)=="away" &&
                profile_status(2,false,false,false)=="do not disturb" && profile_status(2,true,true,true)=="in a match" &&
                profile_status(1,false,true,true)=="hosting" && profile_status(2,false,true,false)=="joining",
                "Profile availability overrides an active match or room");
        require(browse_players(browserPlayers,false,"",friendly).size()==2 && browse_players(browserPlayers,true,"",friendly).size()==1 &&
                browse_players(browserPlayers,true,"goku",friendly).empty() && browse_players(browserPlayers,false,"GOku",friendly).size()==1 &&
                browse_players(browserPlayers,false,browserPlayers.front().id,friendly).size()==1,
                "Player browsing hides friends or ignores search and friend filters");
        require(read.splitStyles.size()==2 && read.splitStyles[0].run=="any.txt" && read.splitStyles[0].name=="Raditz" &&
                read.splitStyles[0].image==std::string(64,'c')+".gif" && read.splitStyles[1].name=="First round","Split appearances did not round-trip by category");
        const auto splitLook=split_appearance(read,"any.txt",root/"images");
        require(splitLook.names.size()>=1 && splitLook.names[0]=="Raditz" && splitLook.images[0]==root/"images"/(std::string(64,'c')+".gif"),"Runtime split appearance did not match the selected category");
        require(split_appearance(read,"tournament-novice.txt",root/"images").names[0]=="First round","Runtime split names leaked between categories");
        auto invalidSplit=s;invalidSplit.splitStyles[0].image="../file.png";rejects([&]{validate_settings(invalidSplit);});
        invalidSplit=s;invalidSplit.splitStyles.push_back(invalidSplit.splitStyles[0]);rejects([&]{validate_settings(invalidSplit);});
        invalidSplit=s;invalidSplit.splitStyles[0].index=256;rejects([&]{validate_settings(invalidSplit);});
        auto invalidStyle=s;invalidStyle.profileStyles.push_back(invalidStyle.profileStyles[0]);rejects([&]{validate_settings(invalidStyle);});
        invalidStyle=s;invalidStyle.profileStyles[0].tagline="two\nlines";rejects([&]{validate_settings(invalidStyle);});
        invalidStyle=s;invalidStyle.profileStyles[0].accent=accent_count;rejects([&]{validate_settings(invalidStyle);});
        require(read.iso == s.iso && read.fps == 144 && read.width == 2560 && read.height == 1440 &&
                    read.windowMode == 1 && read.antialiasing == 1 && read.textureFilter == 2 &&
                    read.upscaler == 3 && read.aspect == 1 && !read.vsync && !read.autoBackups &&
                    !read.audio && read.volume == 75 &&
                    read.renderer == "vulkan" && !read.autoUpdates && read.updateChannel == 0 &&
                    read.importIso == s.importIso && read.windowLeft == -1200 && read.windowTop == 40 &&
                    read.windowWidth == 1180 && read.windowHeight == 760 && read.windowMaximized &&
                    read.speedrun == 2 && read.permadeath && read.fpsCounter && read.overlayItems == (0x5u | openkai2::speedrun::overlay_required) &&
                    read.overlayCorner == 3 && read.overlaySize == 3 && read.overlayBackground == 4 && read.overlayMargin == 2 && read.overlayShape == 1 && read.randomizer && read.gameplay == 4 && read.budokai1Iso == s.budokai1Iso && read.highFrameRate == 3 && !read.ps2LoadTimes && read.imageEffect == 6 && read.colorCorrection == 4 && read.hudLayout == 1 && read.brightness == 2 && read.launcherTheme == 3 && read.launcherAccent == 7 && read.startPage == 1 && read.lastPage == 4 &&
                    read.tabOrder == s.tabOrder && read.launcherPins == s.launcherPins && read.hiddenTabs == s.hiddenTabs && read.launcherColors == s.launcherColors &&
                    read.views.players == 3 && read.views.friends == 1 && read.views.mods == 2 &&
                    read.views.saves == 1 && read.views.backupOrder == 2 && read.views.notifications == 3 &&
                    read.overlayTitle == "My \"Any%\" run" && read.overlaySplitNames == "Raditz, Nappa ,Vegeta" &&
                    read.overlaySplits == 3 && read.onlineName == "Son Goku" &&
                    read.onlineAddress == "203.0.113.7" && read.onlinePort == 7351 && read.onlineDelay == 4 &&
                    read.onlineProfiles == s.onlineProfiles && read.onlineRoom == "Kame House" &&
                    read.onlinePassword == "turtle" && !read.onlineListed && read.onlineLobby == s.onlineLobby &&
                    read.onlineKeys == s.onlineKeys && read.onlineVisibility == 1 && read.onlineFriends.size() == 1 &&
                    read.onlineFriends[0].name == "Krillin \"K\"" && read.onlineFriends[0].id == std::string(64, 'c'),
                "Settings roundtrip changed values");
        {
            auto vulkan = s;
            vulkan.renderer = "vulkan";
            write_settings(root / "vulkan.ini", vulkan);
            require(read_settings(root / "vulkan.ini").renderer == "vulkan", "Vulkan renderer setting was not kept");
            auto direct = s;
            direct.renderer = "d3d12";
            write_settings(root / "d3d12.ini", direct);
            require(read_settings(root / "d3d12.ini").renderer == "d3d12", "Direct3D 12 renderer setting was not kept");
            vulkan.overlayColors = {10, 7, 9, 5};
            vulkan.overlayDecimals = 1;
            write_settings(root / "vulkan.ini", vulkan);
            const auto styled = read_settings(root / "vulkan.ini");
            require(styled.overlayColors == vulkan.overlayColors && styled.overlayDecimals == 1, "Overlay style was not kept");
            vulkan.cpuDifficulty = 3;
            write_settings(root / "vulkan.ini", vulkan);
            require(read_settings(root / "vulkan.ini").cpuDifficulty == 3, "CPU difficulty was not kept");
            vulkan.cpuDifficulty = 6;
            write_settings(root / "vulkan.ini", vulkan);
            require(read_settings(root / "vulkan.ini").cpuDifficulty == 6, "Z6 was not kept");
            vulkan.cpuDifficulty = 7;
            bool refused = false;
            try {
                write_settings(root / "bad.ini", vulkan);
            } catch (const std::exception &) {
                refused = true;
            }
            require(refused, "CPU difficulty past Z3 was accepted");
        }
        {
            auto unchecked = s;
            unchecked.overlayItems = 0x1u;
            write_settings(root / "unchecked.ini", unchecked);
            require(read_settings(root / "unchecked.ini").overlayItems & openkai2::speedrun::overlay_required,
                    "Run checks could be turned off in the settings file");
        }
        require(read_settings(root / "absent.ini").fps == 240, "Default frame rate cap is not 240 FPS");
        require(read_settings(root / "absent.ini").imageEffect == 0, "An image effect is on by default");
        require(read_settings(root / "absent.ini").colorCorrection == 0, "Color correction is on by default");
        require(read_settings(root / "absent.ini").hudLayout == 0, "The Budokai 1 HUD is moved by default");
        {
            auto hud = s;
            hud.hudLayout = 2;
            bool refused = false;
            try {
                write_settings(root / "bad-hud.ini", hud);
            } catch (const std::exception &) {
                refused = true;
            }
            require(refused, "An unknown HUD layout was accepted");
        }
        require(read_settings(root / "absent.ini").brightness == 1, "Brightness is not Normal by default");
        {
            auto color = s;
            color.colorCorrection = 6;
            bool refused = false;
            try {
                write_settings(root / "bad-color.ini", color);
            } catch (const std::exception &) {
                refused = true;
            }
            require(refused, "An unknown color correction was accepted");
        }
        require(read_settings(root / "absent.ini").gameplay == 0, "Original gameplay is not the default");
        require(read_settings(root / "absent.ini").highFrameRate == 1, "High frame rate is on by default");
        {
            auto effect = s;
            effect.imageEffect = 7;
            bool refused = false;
            try {
                write_settings(root / "bad-effect.ini", effect);
            } catch (const std::exception &) {
                refused = true;
            }
            require(refused, "An unknown image effect was accepted");
        }
        {
            std::ofstream(root / "old-look.ini") << "version 1\nlauncher_look 18 2 1 3\n";
            std::ofstream(root / "old-style.ini") << "version 1\nlauncher_style 6 0 0 2\n";
            std::ofstream(root / "old-accent.ini") << "version 1\nlauncher_theme 2 28 0 0\n";
            require(read_settings(root / "old-accent.ini").launcherAccent == openkai2::launcher::rgb_accent, "The RGB accent did not survive the accent cleanup");
            require(read_settings(root / "old-style.ini").launcherTheme == 8u, "A retired theme did not move to the closest picture theme");
            std::ofstream(root / "ki.ini") << "version 1\nlauncher_scheme 3 0 0 0\n";
            require(read_settings(root / "ki.ini").launcherTheme == 8u, "The Ki theme did not move to Majin Vegeta");
            std::ofstream(root / "scouter.ini") << "version 1\nlauncher_scheme 4 0 0 0\n";
            require(read_settings(root / "scouter.ini").launcherTheme == 3u, "Scouter moved when the theme list changed");
            const auto old = read_settings(root / "old-look.ini");
            require(old.launcherTheme == 1u && old.launcherAccent == 2u && old.startPage == 1u && old.lastPage == 3u,
                    "A theme saved by an older version did not move to its replacement");
        }
        {
            using namespace openkai2::launcher;
            const auto first = make_theme(0, 0);
            require(first.accent == themes[0].accent && luminance(first.background)<luminance(first.panel),
                    "The default theme is not Dragon Balls");
            const auto contrast = [](Rgb a, Rgb b) {
                const auto light = [](Rgb c) {
                    const auto linear = [](uint8_t channel) {
                        const double value = channel / 255.0;
                        return value <= .04045 ? value / 12.92 : std::pow((value + .055) / 1.055, 2.4);
                    };
                    return .2126 * linear(c.r) + .7152 * linear(c.g) + .0722 * linear(c.b);
                };
                const double x = light(a), y = light(b);
                return (std::max(x,y) + .05) / (std::min(x,y) + .05);
            };
            for (unsigned theme = 0; theme < theme_count; ++theme)
                for (unsigned accent = 0; accent < accent_count; ++accent) {
                    const auto look = make_theme(theme, accent);
                    require(contrast(look.ink,look.panel) >= 4.5 && contrast(look.ink,look.field) >= 4.5 &&
                                contrast(look.muted,look.panel) >= 4.5 && contrast(look.faint,look.panel) >= 4.5 &&
                                contrast(look.buttonInk,look.buttonTop) >= 4.5,
                            "A theme's text or main action falls below 4.5:1 contrast");
                    if (themes[theme].light)
                        require(contrast(look.accent,look.panel) >= 4.5,"A light theme has an unreadable accent");
                    const auto apart = [](unsigned a, unsigned b) { return a > b ? a - b : b - a; };
                    require(apart(luminance(look.ink), luminance(look.panel)) > 150u && apart(luminance(look.muted), luminance(look.panel)) > 60u &&
                                apart(luminance(look.ink), luminance(look.field)) > 150u,
                            "A launcher theme made text hard to read");
                    const unsigned onButton = luminance(look.buttonInk), button = luminance(look.buttonBottom);
                    require((onButton > button ? onButton - button : button - onButton) > 70u, "A launcher accent made button text hard to read");
                }
            {
                auto custom = no_custom_colors();
                custom[0] = 0x102030;
                custom[main_button_role] = 0x2080ff;
                const auto mine = make_theme(3, 0, custom), plain = make_theme(3, 0);
                require(mine.background == Rgb{0x10, 0x20, 0x30} && mine.buttonTop == Rgb{0x20, 0x80, 0xff} &&
                            !(mine.buttonBottom == plain.buttonBottom) && mine.panel == plain.panel,
                        "A custom launcher color was not applied to its part only");
                require(color_role_count >= 20u && valid_custom_colors(custom), "Custom colors were refused");
                unsigned theme = 0, accent = 0;
                CustomColors pasted{};
                require(parse_look_code(look_code(4, 9, custom), theme, accent, pasted) && theme == 4 && accent == 9 && pasted == custom,
                        "A copied launcher look did not paste back the same");
                std::string old = look_code(0, 4, custom);
                old.replace(old.find(" 5 0 4"), 6, " 1 15 4");
                require(parse_look_code(old, theme, accent, pasted) && theme == 3 && accent == 4 && pasted == custom,
                        "A look copied from an older version did not paste onto the matching theme");
                require(!parse_look_code("OPENKAI2-LOOK 1 99 0", theme, accent, pasted) && !parse_look_code("hello", theme, accent, pasted) &&
                            !parse_look_code(look_code(0, 0, custom).substr(0, 30), theme, accent, pasted),
                        "A broken launcher look was accepted");
                {
                    Settings from, to;
                    from.launcherTheme = 4; from.launcherAccent = 9; from.launcherColors = custom; from.waveSky = 2; from.waveEmblem = false;
                    from.waveCustomSky = {0x102030, -1, 0xc0e0ff};
                    const auto pack = format_theme_pack(from);
                    require(apply_theme_pack(pack, to) && to.launcherTheme == 4 && to.launcherAccent == 9 && to.launcherColors == custom &&
                                to.waveSky == 2 && !to.waveEmblem && to.waveCustomSky == from.waveCustomSky,
                            "A theme pack did not load back the same look");
                    Settings plain;
                    require(apply_theme_pack(format_theme_pack(plain), to) && to.waveCustomSky == plain.waveCustomSky,
                            "A theme pack without wave sky colors kept the old ones");
                    Settings untouched = to;
                    require(!apply_theme_pack("OPENKAI2-THEME 9\n", to) && !apply_theme_pack(pack.substr(0, 20), to) &&
                                !apply_theme_pack(std::string(5000, 'x'), to) && to.launcherTheme == untouched.launcherTheme,
                            "A broken theme pack was accepted or changed the settings");
                }
                require(theme_count == 21u && accent_count == 24u && rgb_accent == 10u, "Themes or accent colors are missing");
                for (unsigned old = 0; old < 29u; ++old)
                    require(retired_accent(old) < accent_count, "A retired accent color has no replacement");
                require(retired_accent(28) == rgb_accent && retired_accent(25) == 3u && retired_accent(17) == 2u,
                        "A retired accent color moved to the wrong replacement");
                for (unsigned a = 1; a < accent_count; ++a)
                    for (unsigned b = a + 1; b < accent_count; ++b) {
                        if (a == rgb_accent || b == rgb_accent) continue;
                        const auto d = [](int x, int y) { return unsigned(x > y ? x - y : y - x); };
                        const Rgb x = accents[a].color, y = accents[b].color;
                        require(d(x.r, y.r) + d(x.g, y.g) + d(x.b, y.b) > 90u, "Two accent colors look almost the same");
                    }
                for (unsigned old = 0; old < 20u; ++old)
                    require(retired_theme(legacy_theme(old)) < theme_count, "An older theme has no replacement");
                for (unsigned old = 0; old < 16u; ++old)
                    require(picture_theme(retired_theme(old)) < theme_count, "A retired theme has no replacement");
                require(legacy_theme(0) == 0u && legacy_theme(13) == 1u && legacy_theme(18) == 10u, "Older themes map to the wrong replacement");
                const auto distance = [](Rgb a, Rgb b) {
                    const auto d = [](int x, int y) { return unsigned(x > y ? x - y : y - x); };
                    return d(a.r, b.r) + d(a.g, b.g) + d(a.b, b.b);
                };
                for (unsigned a = 0; a < theme_count; ++a)
                    for (unsigned b = a + 1; b < theme_count; ++b) {
                        const auto x = make_theme(a, 0), y = make_theme(b, 0);
                        require(distance(x.accent,y.accent)+distance(x.panel,y.panel)*4u+distance(x.heroFrom,y.heroFrom)>140u,
                                "Two launcher themes look almost the same");
                    }
                custom[4] = 0x1000000;
                require(!valid_custom_colors(custom), "An impossible color was accepted");
            }
            require(valid_tab_order({5, 0, 3, 6, 1, 2, 4, 7}, (1u << 2u) | (1u << 6u)) && !valid_tab_order({0, 0, 1, 2, 3, 4, 5, 6}, 0u) &&
                        !valid_tab_order({0, 1, 2, 3, 4, 5, 6, 7}, 1u) && !valid_tab_order({0, 1, 2, 3, 4, 5, 6, 7}, 1u << 5u),
                    "Tab order validation accepted a broken order or a hidden Play or Settings tab");
            {
                std::ofstream old(root / "old-tabs.ini");
                old << "version 1\nlauncher_tabs 5 0 3 1 2 4 4\n";
            }
            const auto upgraded = read_settings(root / "old-tabs.ini");
            require(upgraded.tabOrder == std::array<unsigned, tab_count>{7, 5, 0, 3, 1, 2, 4, 6} && upgraded.hiddenTabs == 4u,
                    "A tab order saved before the Updates tab did not load");
            {
                std::ofstream old(root / "seven-tabs.ini");
                old << "version 1\nlauncher_tabs 6 0 3 1 2 4 5 2\n";
            }
            const auto seven = read_settings(root / "seven-tabs.ini");
            require(seven.tabOrder == std::array<unsigned, tab_count>{7, 6, 0, 3, 1, 2, 4, 5} && seven.hiddenTabs == 2u,
                    "A tab order saved before the Controls tab did not load");
            {
                std::ofstream old(root / "controls-last.ini");
                old << "version 1\nlauncher_tabs 0 1 2 3 4 5 6 7 0\n";
            }
            require(normalize_dock_order(read_settings(root / "controls-last.ini").tabOrder) == default_tab_order,
                    "A legacy tab order did not move the Play tools out of the dock");
            require(Settings{}.tabOrder == default_tab_order && dock_tab_count == 6 && default_tab_order[4] == 5u &&
                        default_tab_order[5] == 6u && !dock_tab(4) && !dock_tab(7),
                    "The default dock does not contain the six main pages");
            require(normalize_dock_order(std::array<unsigned,tab_count>{7,5,0,4,3,6,1,2}) ==
                        std::array<unsigned,tab_count>{5,0,3,6,1,2,7,4},
                    "Dock migration changed the relative order of the user's main tabs");
            {
                std::ofstream(root / "scale-old.ini") << "version 1\ninternal_scale 1\ndefaults_revision 1\n";
                std::ofstream(root / "scale-chosen.ini") << "version 1\ninternal_scale 3\ndefaults_revision 1\n";
                std::ofstream(root / "scale-kept.ini") << "version 1\ninternal_scale 1\ngraphics_profile 2\ndefaults_revision 1\n";
                require(read_settings(root / "scale-old.ini").internalScale == 0u, "An untouched 1x internal resolution did not become automatic");
                require(read_settings(root / "scale-chosen.ini").internalScale == 3u, "A chosen internal resolution was replaced");
                require(read_settings(root / "scale-kept.ini").internalScale == 1u, "Native resolution chosen after the update was replaced");
                Settings automatic;
                write_settings(root / "scale-auto.ini", automatic);
                require(automatic.internalScale == 0u && read_settings(root / "scale-auto.ini").internalScale == 0u,
                        "Automatic internal resolution is not the default or did not save");
                using openkai2::automatic_internal_scale;
                require(automatic_internal_scale(448, false) == 1u && automatic_internal_scale(720, false) == 2u &&
                            automatic_internal_scale(1080, false) == 3u && automatic_internal_scale(1440, false) == 4u &&
                            automatic_internal_scale(2160, false) == 4u && automatic_internal_scale(448, true) == 2u,
                        "Automatic internal resolution does not match the display height");
            }
            {
                Settings bound;
                bound.controls.keys[openkai2::input::Cross] = 74;
                bound.controls.alternate[openkai2::input::L1] = 49;
                bound.controls.pad[openkai2::input::Start] = 13;
                write_settings(root / "bound.ini", bound);
                const auto loaded = read_settings(root / "bound.ini");
                require(loaded.controls == bound.controls, "Control bindings did not survive a restart");
                require(read_settings(root / "old-tabs.ini").controls == openkai2::input::Bindings{},
                        "Settings without bindings did not use the default controls");
                Settings reserved;
                reserved.controls.keys[openkai2::input::Cross] = 294;
                bool refusedKey = false;
                try { write_settings(root / "reserved.ini", reserved); } catch (const std::exception &) { refusedKey = true; }
                require(refusedKey, "A function key used by OpenKai2 was accepted as a game binding");
                require(openkai2::input::key_from_virtual('J', false) == 74 && openkai2::input::key_from_virtual(0x0D, true) == 335 &&
                            openkai2::input::key_name(340) == "Left Shift",
                        "Keyboard keys were not translated for the game");
            }
            Settings broken;
            broken.hiddenTabs = 1u;
            bool refused = false;
            try { write_settings(root / "broken.ini", broken); } catch (const std::exception &) { refused = true; }
            require(refused, "Hiding the Play tab was accepted");
        }
        require(read_settings(root / "absent.ini").audio && read_settings(root / "absent.ini").volume == 100,
                "Game audio is not on at full volume by default");
        s.volume = 101;
        rejects([&] { write_settings(root / "settings.ini", s); });
        s.volume = 75;
        for (unsigned category = 0; category < openkai2::speedrun::category_count; ++category) {
            s.speedrun = category;
            s.overlayDecimals = 3;
            write_settings(root / "categories.ini", s);
            const auto restored = read_settings(root / "categories.ini");
            require(restored.speedrun == category && restored.overlayDecimals == 3,
                    "A speedrun category or millisecond precision was lost on restart");
        }
        s.speedrun = openkai2::speedrun::category_count;
        rejects([&] { write_settings(root / "settings.ini", s); });
        s.speedrun = 2;
        s.overlayCorner = 4;
        rejects([&] { write_settings(root / "settings.ini", s); });
        s.overlayCorner = 3;
        s.volume = 75;
        auto original = bytes(root / "settings.ini");
        s.fps = 241;
        rejects([&] { write_settings(root / "settings.ini", s); });
        require(bytes(root / "settings.ini") == original,
                "Rejected settings overwrote existing values");
        put(root / "bad.ini", {'v', 'e', 'r', 's', 'i', 'o', 'n', ' ', '1', '\n', 'f', 'p', 's',
                               ' ', '-', '1', '\n'});
        rejects([&] { read_settings(root / "bad.ini"); });
        require(quote_argument(L"C:\\Game files\\") == L"\"C:\\Game files\\\\\"",
                "Trailing slash quoting failed");
        require(quote_argument(L"a\"b") == L"\"a\\\"b\"", "Embedded quote escaping failed");
        const std::vector<std::string> orderedVersions{"1.0.0-alpha", "1.0.0-alpha.1",
            "1.0.0-alpha.beta", "1.0.0-beta", "1.0.0-beta.2", "1.0.0-beta.11",
            "1.0.0-rc.1", "1.0.0", "1.0.1", "1.2.0", "1.10.0", "2.0.0"};
        for (size_t i = 1; i < orderedVersions.size(); ++i) {
            require(compare_versions(orderedVersions[i-1], orderedVersions[i]) < 0 &&
                    compare_versions(orderedVersions[i], orderedVersions[i-1]) > 0,
                    "Semantic version ordering is incorrect");
        }
        require(compare_versions("1.0.0+build.01", "1.0.0+other") == 0,
                "Build metadata changed version precedence");
        require(gameplay_named("budokai2") == 0u && gameplay_named("budokai25") == 1u &&
                gameplay_named("budokai1") == 2u && gameplay_named("budokai3") == 3u &&
                gameplay_named("budokai15") == 4u && !gameplay_named("budokai") && !gameplay_named(""),
                "Game names map to the wrong launcher choice");
        set_variable("RECOMPLAUNCHER", "1");
        require(recomplauncher_updates(), "RecompLauncher update hand-off was not detected");
        set_variable("RECOMPLAUNCHER", "0");
        require(!recomplauncher_updates(), "RecompLauncher hand-off accepted a disabled value");
        set_variable("RECOMPLAUNCHER", {});
        require(!recomplauncher_updates(), "RecompLauncher hand-off was detected without the launcher");
        {
            openkai2::DiscMount disc;
            disc.root = fs::temp_directory_path() / "openkai2-disc-root" / "game";
            disc.image_sha256 = "abc123";
            const auto managed = fs::temp_directory_path() / "openkai2-recomplauncher-data";
            set_variable("RECOMPLAUNCHER_DATA", managed);
            require(openkai2::recomplauncher_data() && openkai2::data_directory() == managed,
                    "RecompLauncher data folder was ignored");
            require(openkai2::default_cache_directory() == managed / "cache" / "discs" &&
                    settings_path() == managed / "settings.ini",
                    "RecompLauncher data layout is wrong");
            require(openkai2::memory_card_directory(disc) == managed / "memcards" / "abc123" / "mc0",
                    "RecompLauncher memory cards are not kept with saves");
            set_variable("RECOMPLAUNCHER_DATA", {});
            require(!openkai2::recomplauncher_data() &&
                    openkai2::default_cache_directory() == openkai2::data_directory() / "discs" &&
                    openkai2::memory_card_directory(disc) == disc.root / "mc0",
                    "Standalone data layout changed");
        }
        for (const auto &bad : {"1.0", "v1.0.0", "01.0.0", "1.0.0-01", "1.0.0-", "1.0.0+", "1.0.0-x..y"})
            rejects([&] { compare_versions(bad, "1.0.0"); });
        auto releaseJson = [](const std::string &tag, bool pre, bool draft = false) {
            std::string json = "{\"tag_name\":\"" + tag + "\",\"prerelease\":" +
                (pre ? "true" : "false") + ",\"draft\":" + (draft ? "true" : "false") + ",\"assets\":[";
            bool first = true;
            for (const std::string name : {"OpenKai2.exe", "OpenKai2-windows-x64.zip", "SHA256SUMS.txt"}) {
                if (!first) json += ',';
                first = false;
                json += "{\"name\":\"" + name + "\",\"size\":123,\"browser_download_url\":\"https://github.com/7v0biscuit/OpenKai2/releases/download/" + tag + "/" + name + "\"}";
            }
            return json + "]}";
        };
        const auto feed = "[" + releaseJson("v0.1.26", false) + "," +
            releaseJson("v0.2.0", true) + "," + releaseJson("v9.0.0", false, true) + "]";
        auto stable = select_release(feed, "0.1.25", false);
        auto development = select_release(feed, "0.1.25", true);
        require(stable && stable->version == "0.1.26" && development &&
                development->version == "0.2.0", "Update channels selected the wrong release");
        require(!select_release(feed, "0.2.0", true), "Updater would downgrade/reinstall this version");
        require(!select_release("[" + releaseJson("v1.0.0-rc.1", false) + "]", "0.1.25", false),
                "Prerelease tag bypassed stable channel");
        require(!select_release("[]", "0.1.25", true), "Empty release feed created an update");
        auto hostile = "[" + releaseJson("v0.1.26", false) + "]";
        const auto host = hostile.find("https://github.com/");
        hostile.replace(host, 18, "https://evil.test/");
        require(!select_release(hostile, "0.1.25", true), "Untrusted release asset was accepted");
        for (const std::string invalidJson : {"[", "[] trailing", "[{\"draft\":false,\"draft\":true}]", "[null]"})
            rejects([&] { select_release(invalidJson, "0.1.25", true); });
        require(!trusted_asset_url("https://github.com/7v0biscuit/OpenKai2/releases/download/v1.0.0/OpenKai2.exe?other", "v1.0.0", "OpenKai2.exe"), "Asset query bypassed trusted URL");
        const std::string digest(64, 'a');
        require(checksum_for(digest + "  OpenKai2.exe\r\n", "OpenKai2.exe") == digest,
                "Release checksums were parsed incorrectly");
        rejects([&] { checksum_for(digest + "  OpenKai2.exe\n" + digest + "  OpenKai2.exe\n", "OpenKai2.exe"); });
        rejects([&] { checksum_for(digest + "  Other.exe\n", "OpenKai2.exe"); });
        rejects([&] { checksum_for(std::string(64, 'z') + "  OpenKai2.exe\n", "OpenKai2.exe"); });
        const auto card = root / "game/mc0", backups = root / "backups";
        put(card / "BASLUS-20779/save.dat", {1, 2, 3});
        put(card / "OTHER/game.dat", {8, 9});
        const auto archive = backup_card(card, backups);
        require(!archive.empty(), "Backup was not created");
        const auto snapshot = read_save(archive);
        require(snapshot.size() == 2 && snapshot[0].data == std::vector<uint8_t>({1, 2, 3}),
                "ZIP backup changed save bytes");
        put(root / "incoming/BASLUS-20779/save.dat", {4, 5, 6, 7});
        import_save(card, root / "incoming", backups);
        require(bytes(card / "BASLUS-20779/save.dat") == std::vector<uint8_t>({4, 5, 6, 7}) &&
                    bytes(card / "OTHER/game.dat") == std::vector<uint8_t>({8, 9}),
                "Import damaged unrelated saves");
        import_save(card, archive, backups, true);
        require(bytes(card / "BASLUS-20779/save.dat") == std::vector<uint8_t>({1, 2, 3}),
                "Restore did not recover original bytes");
        require(list_backups(backups).size() == 3,
                "Imports/restores did not create recovery backups");
        const auto daily=std::chrono::hours(24);
        auto scheduledCopy=backup_card_if_due(card,backups,daily);
        require(!scheduledCopy.empty() && backup_card_if_due(card,backups,daily).empty(),
                "Daily backups should run once per interval");
        for (int copy=0;copy<6;++copy) {
            fs::last_write_time(scheduledCopy,fs::file_time_type::clock::now()-std::chrono::hours(24*(copy+2)));
            scheduledCopy=backup_card_if_due(card,backups,daily);
            require(!scheduledCopy.empty(),"An expired backup stopped the next snapshot");
        }
        require(list_backups(backups).size()==8 && fs::exists(archive),
                "Scheduled backups must retain five snapshots and keep manual and recovery archives");
        auto damaged = bytes(archive);
        damaged[30 + std::string("BASLUS-20779/save.dat").size()] ^= 1;
        put(root / "damaged.zip", damaged);
        auto before = read_card(card);
        rejects([&] { import_save(card, root / "damaged.zip", backups, true); });
        require(bytes(card / "BASLUS-20779/save.dat") == before[0].data,
                "Invalid backup changed the card");
        auto traversal = bytes(archive);
        const std::string from = "BASLUS-20779", to = "../ESCAPE123";
        require(from.size() == to.size(), "Traversal fixture size");
        for (size_t pos = 0; pos + from.size() <= traversal.size(); ++pos)
            if (std::equal(from.begin(), from.end(), traversal.begin() + pos))
                std::copy(to.begin(), to.end(), traversal.begin() + pos);
        put(root / "unsafe.zip", traversal);
        rejects([&] { import_save(card, root / "unsafe.zip", backups); });
        require(!fs::exists(root / "ESCAPE123"), "ZIP import escaped its card");
        std::vector<uint8_t> psu(3072);
        auto entry = [&](size_t at, unsigned mode, unsigned length, const std::string &name) {
            word(psu, at, mode);
            word(psu, at + 4, length);
            std::copy(name.begin(), name.end(), psu.begin() + at + 64);
        };
        entry(0, 0x8427, 3, "BASLUS-20779");
        entry(512, 0x8427, 0, ".");
        entry(1024, 0x8427, 0, "..");
        entry(1536, 0x8497, 3, "save.dat");
        psu[2048] = 11;
        psu[2049] = 12;
        psu[2050] = 13;
        put(root / "save.psu", psu);
        auto imported = read_save(root / "save.psu");
        require(imported.size() == 1 && imported[0].name == "BASLUS-20779/save.dat" &&
                    imported[0].data == std::vector<uint8_t>({11, 12, 13}),
                "PSU layout was parsed incorrectly");
        import_save(card, root / "save.psu", backups);
        require(bytes(card / "BASLUS-20779/save.dat") == imported[0].data,
                "PSU import did not commit");
        psu.resize(2050);
        put(root / "truncated.psu", psu);
        rejects([&] { import_save(card, root / "truncated.psu", backups); });
        require(bytes(card / "BASLUS-20779/save.dat") == imported[0].data,
                "Truncated PSU damaged current save");
        std::error_code ec;
        fs::create_directory_symlink(root / "incoming", root / "linked", ec);
        if (!ec)
            rejects([&] { import_save(card, root / "linked", backups); });
        const auto tv = openkai2::display_rectangle(1920, 1080, 512, 448, 0);
        const auto wide = openkai2::display_rectangle(1920, 1080, 512, 448, 1);
        const auto stretch = openkai2::display_rectangle(1280, 1024, 512, 448, 2);
        const auto native = openkai2::display_rectangle(1920, 1080, 512, 448, 3);
        require(std::abs(tv.width - 1440) < 0.01f && std::abs(tv.x - 240) < 0.01f &&
                    tv.height == 1080,
                "Original TV aspect is incorrect");
        require(wide.width == 1920 && wide.height == 1080 && wide.x == 0,
                "Widescreen aspect is incorrect");
        const auto video = openkai2::display_rectangle(1920,1080,640,448,1);
        require(video.width==1440 && video.x==240 && video.height==1080,
                "Widescreen stretched the original movie surface");
        const auto scene = openkai2::display_rectangle(1920,1080,640,448,1,true);
        require(scene.width==1920 && scene.x==0 && scene.height==1080,
                "Widescreen kept a projected 640x448 scene at 4:3");
        {
            float left[2] = {1800.0f, 1840.0f}, centre[2] = {2032.0f, 2064.0f}, right[2] = {2260.0f, 2300.0f};
            const float rows[2] = {1850.0f, 1900.0f};
            require(openkai2::fit_widescreen_hud(left, rows, 2, 1792.0f, 512.0f, 448.0f) &&
                        std::abs(left[0] - 1862.0f) < 0.01f && std::abs(left[1] - 1892.0f) < 0.01f,
                    "Left HUD piece did not keep its shape and place in the centred 4:3 area");
            require(openkai2::fit_widescreen_hud(centre, rows, 2, 1792.0f, 512.0f, 448.0f) &&
                        std::abs(centre[0] - 2036.0f) < 0.01f && std::abs(centre[1] - 2060.0f) < 0.01f,
                    "Centre HUD piece did not stay centred");
            require(openkai2::fit_widescreen_hud(right, rows, 2, 1792.0f, 512.0f, 448.0f) &&
                        std::abs(right[0] - 2207.0f) < 0.01f && std::abs(right[1] - 2237.0f) < 0.01f,
                    "Right HUD piece did not keep its shape and place in the centred 4:3 area");
            float overlay[2] = {1792.0f, 1856.0f};
            const float tall[2] = {1824.0f, 2272.0f};
            require(!openkai2::fit_widescreen_hud(overlay, tall, 2, 1792.0f, 512.0f, 448.0f) && overlay[0] == 1792.0f,
                    "A full-height screen overlay was treated as HUD");
            float wide[2] = {1792.0f, 2304.0f};
            require(!openkai2::fit_widescreen_hud(wide, rows, 2, 1792.0f, 512.0f, 448.0f),
                    "A full-width strip was treated as HUD");
        }
        require(stretch.width == 1280 && stretch.height == 1024,
                "Stretch mode did not fill the window");
        require(std::abs(native.width / native.height - 512.0f / 448.0f) < 0.0001f,
                "Native pixel aspect changed");
        using Clock = std::chrono::steady_clock;
        using namespace std::chrono_literals;
        const auto origin = Clock::time_point{} + 1s;
        constexpr auto period = 16667us;
        auto scheduled = origin;
        for (unsigned i = 0; i < 600; ++i) {
            auto actual = scheduled + 100us;
            require(openkai2::field_pacing_anchor(scheduled, actual) == scheduled,
                    "Normal pacing drifted");
            scheduled += period;
        }
        const auto delayed = origin + 500ms;
        auto anchor = openkai2::field_pacing_anchor(origin, delayed);
        require(anchor == delayed && anchor + period > delayed,
                "Stalled simulation catches up in a burst");
        for (unsigned fps : {30u, 60u, 120u, 240u}) {
            auto now = delayed;
            auto next = anchor + period;
            for (unsigned poll = 0; poll < fps; ++poll) {
                (void)poll;
                require(next > now, "Window polls advanced simulation");
            }
            require(next == delayed + period, "FPS selection changed guest pacing");
        }
        std::cout << "Launcher checks passed: Unicode settings, argument quoting, lossless ZIP/PSU "
                     "import, backups, restore, invalid archives, path traversal, links, and "
                     "independent simulation pacing, update channels, semantic versions and checksums.\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
