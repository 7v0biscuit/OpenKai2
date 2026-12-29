// SPDX-License-Identifier: GPL-3.0-only
#include "cpu_difficulty.h"
#include "randomizer.h"
#include "fight_bridge.h"
#include "story_host.h"
#include "fight_screen.h"
#include "ee_disc_timing.h"
#include "discord_presence.h"
#include "host_audio.h"
#include "disc_image.h"
#include "mods/disc_overlay.h"
#include "mods/mod_library.h"
#include "mods/roster.h"
#include "mods/capsules.h"
#include "mods/stages.h"
#include "mods/select_alternates.h"
#include "mods/select_screen.h"
#include "display_settings.h"
#include "graphics_settings.h"
#include "launcher/settings.h"
#include "ed25519.h"
#include "launcher/session.h"
#include "launcher/speedrun_session.h"
#include "launcher/version.h"
#include "speedrun_host.h"
#include "speedrun_overlay.h"
#include "retroachievements.h"
#include "speedrun_items.h"
#include "machine_state.h"
#include "replay_camera.h"
#include "high_frame_rate.h"
#include "guest_random.h"
#include "netplay_game.h"
#include "runtime/ee_scheduler.h"
#ifdef _WIN32
#include "launcher/window.h"
#endif
#include "openkai2_build_revision.h"
#include "runtime_checks.h"
#include "render/async_backend.h"
#include "render/gpu_backend.h"
#include "render/gpu_checks.h"
#include "runtime_layout.h"
#include "host_session.h"
#include "ps2_runtime.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <exception>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <mutex>
#include <stdexcept>
#include <streambuf>
#include <thread>
#include <vector>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
extern "C" void *GetWindowHandle(void);
#endif

namespace {
PS2Runtime::RecompiledFunction originalAiInitializer = nullptr;
void initializeBattleAi(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    openkai2::cpu::prepare_installed_behavior(memory, PS2_RAM_SIZE);
    originalAiInitializer(memory, context, runtime);
}
openkai2::EeDiscClock eeDisc;
PS2Runtime::RecompiledFunction originalCdRead = nullptr, originalCdSeek = nullptr, originalCdSync = nullptr;
constexpr uint32_t set_view = 0x132680u;
constexpr uint32_t cd_read_entry = 0x117bf0u, cd_seek_entry = 0x117dd0u, cd_sync_entry = 0x1171e0u;
void timedCdRead(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const uint32_t lsn = getRegU32(context, 4), sectors = getRegU32(context, 5);
    originalCdRead(memory, context, runtime);
    if (getRegU32(context, 2) == 1u)
        eeDisc.read(runtime->eeScheduler().currentVSyncTick(), lsn, sectors);
}
void timedCdSeek(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const uint32_t lsn = getRegU32(context, 4);
    originalCdSeek(memory, context, runtime);
    if (getRegU32(context, 2) == 1u)
        eeDisc.seek(runtime->eeScheduler().currentVSyncTick(), lsn);
}
void timedCdSync(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const uint64_t tick = runtime->eeScheduler().currentVSyncTick();
    if (!eeDisc.busy(tick)) {
        originalCdSync(memory, context, runtime);
        return;
    }
    if (getRegU32(context, 4) & 1u) {
        setReturnS32(context, 1);
        return;
    }
    runtime->eeScheduler().waitVSync(eeDisc.ready() - 1u, 0);
}
PS2Runtime::RecompiledFunction originalBattleRequest = nullptr;
void requestBattle(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    if (openkai2::randomizer::active().prepare(memory, PS2_RAM_SIZE, getRegU32(context, 4)))
        std::cout << "[randomizer] player is " << openkai2::randomizer::display_name(openkai2::randomizer::active().last()) << std::endl;
    openkai2::fight_bridge::active().request(memory, PS2_RAM_SIZE, getRegU32(context, 4));
    originalBattleRequest(memory, context, runtime);
}
PS2Runtime::RecompiledFunction originalScheduler = nullptr;
constexpr uint32_t task_scheduler = 0x1483b0u, fighter_damage = 0x1f0ed0u, lethal_hit = 0u;
void strikeFighter(uint8_t *memory, R5900Context *context, PS2Runtime *runtime, uint32_t fighter) {
    const R5900Context saved = *context;
    context->r[4] = _mm_set_epi64x(0, int64_t(fighter));
    context->r[5] = _mm_set_epi64x(0, openkai2::fight_bridge::strike_damage);
    context->r[6] = _mm_set_epi64x(0, lethal_hit);
    context->r[31] = _mm_set_epi64x(0, task_scheduler);
    context->pc = fighter_damage;
    for (unsigned step = 0; step < 256u && context->pc != task_scheduler && runtime->hasFunction(context->pc); ++step)
        runtime->lookupFunction(context->pc)(memory, context, runtime);
    *context = saved;
}
void scheduleWithFightEngine(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    auto &bridge = openkai2::fight_bridge::active();
    auto &story = openkai2::story_host::active();
    const bool run = bridge.frame(memory, PS2_RAM_SIZE);
    const bool playing = story.frame(memory, PS2_RAM_SIZE);
    if (story.closed()) runtime->requestStop();
    for (const uint32_t fighter : bridge.take_strikes()) strikeFighter(memory, context, runtime, fighter);
    if (run && playing) originalScheduler(memory, context, runtime);
}

int createProfile(openkai2::launcher::Settings& preferences,const std::string& name) {
    openkai2::launcher::create_first_profile(preferences,name);
    openkai2::launcher::write_settings(openkai2::launcher::settings_path(),preferences);
    std::cout<<"Local profile created. The name will be checked when you connect to the online service.\n";
    return 0;
}

void usage() {
    std::cout << "Usage: OpenKai2 [--renderer=auto|gpu|vulkan|d3d12|cpu] [--fps-limit=0..240] <path-to-Budokai-2-USA.iso>\n"
              << "Host display limit defaults to 240; 0 is unlimited. Game timing stays at its original rate.\n"
              << "The original game ISO is required on every boot. A local profile is also required to play.\n"
              << "OpenKai2 --create-profile NAME creates the first local profile without a network connection.\n"
              << "OpenKai2 --self-test checks compiled callback dispatch without booting the game.\n"
              << "OpenKai2 --gpu-self-test checks GPU rendering without a game ISO.\n"
              << "OpenKai2 --display-self-test checks display filters without a game ISO.\n"
              << "OpenKai2 --audio-test checks the audio mixer without opening a playback device.\n";
#ifdef _WIN32
    std::cout << "Double-click OpenKai2.exe to open the launcher, choose an ISO, and manage settings and saves.\n";
    std::cout << "OpenKai2 --budokai2-iso=PATH --budokai1-iso=PATH --budokai3-iso=PATH opens the launcher with those discs chosen.\n";
    std::cout << "OpenKai2 --game=budokai2|budokai25|budokai1|budokai15|budokai3 opens the launcher with that game selected.\n";
#endif
}


}

int main(int argc, char* argv[]) {
#ifdef _WIN32
    // The single-file launcher extracts into a temporary folder. Use its outer path
    // so the marker and data travel with the executable on a removable drive.
    if (!openkai2::recomplauncher_data()) {
        std::wstring module(32768,L'\0');
        const auto size=GetModuleFileNameW(nullptr,module.data(),DWORD(module.size()));
        if (size && size<module.size()) {
            module.resize(size);
            const auto* outer=_wgetenv(L"OPENKAI2_PORTABLE_PATH");
            const auto directory=std::filesystem::path(outer && *outer ? outer : module.c_str()).parent_path();
            std::error_code ignored;
            if (std::filesystem::is_regular_file(directory/L"OpenKai2.portable",ignored)) {
                const auto path=directory/L"OpenKai2-data";
                _wputenv_s(L"RECOMPLAUNCHER_DATA",path.c_str());
                SetEnvironmentVariableW(L"RECOMPLAUNCHER_DATA",path.c_str());
            }
        }
    }
#endif
    openkai2::StartupLog log;
    bool interactive=false, restart=false;
    try {
        openkai2::launcher::Settings preferences;
        try { preferences=openkai2::launcher::read_settings(openkai2::launcher::settings_path(), true); }
        catch(const std::exception& e) {std::cerr<<"[settings] "<<e.what()<<"; using defaults\n";}
        openkai2::set_host_audio_options({preferences.audio, preferences.volume});
        openkai2::input::set_active(preferences.controls);
        const auto rendererEnvironment=std::getenv("OPENKAI2_RENDERER");
        std::string renderer=rendererEnvironment ? rendererEnvironment : preferences.renderer;
        const auto displayEnvironment=std::getenv("OPENKAI2_FPS_LIMIT");
        std::string fpsLimit=displayEnvironment ? displayEnvironment : std::to_string(preferences.fps);
        std::filesystem::path image;
        openkai2::fight_bridge::Engine fightEngine;
        bool budokai25=false;
        openkai2::netplay::Arguments online;
        unsigned loadState=0;
#ifdef _WIN32
        int count=0;
        auto arguments=CommandLineToArgvW(GetCommandLineW(),&count);
        if (!arguments) throw std::runtime_error("Cannot read command line");
        std::vector<std::wstring> positional;
        openkai2::launcher::LaunchDiscs discs;
        for(int i=1;i<count;++i)positional.emplace_back(arguments[i]);
        LocalFree(arguments);
        for(auto i=positional.begin();i!=positional.end();){
            if(i->rfind(L"--renderer=",0u)==0u){
                const auto value=i->substr(11u);renderer=std::string(value.begin(),value.end());i=positional.erase(i);
            }else if(i->rfind(L"--fps-limit=",0u)==0u){
                const auto value=i->substr(12u);
                fpsLimit=std::string(value.begin(),value.end());
                i=positional.erase(i);
            }else if(i->rfind(L"--budokai2-iso=",0u)==0u){
                discs.budokai2=i->substr(15u);i=positional.erase(i);
            }else if(i->rfind(L"--budokai1-iso=",0u)==0u){
                discs.budokai1=i->substr(15u);i=positional.erase(i);
            }else if(i->rfind(L"--budokai3-iso=",0u)==0u){
                discs.budokai3=i->substr(15u);i=positional.erase(i);
            }else if(i->rfind(L"--game=",0u)==0u){
                const auto value=i->substr(7u);
                discs.gameplay=openkai2::launcher::gameplay_named(std::string(value.begin(),value.end()));
                if(!discs.gameplay)throw std::runtime_error("unknown game "+std::string(value.begin(),value.end()));
                i=positional.erase(i);
            }else if(i->rfind(L"--load-state=",0u)==0u){
                loadState=unsigned(std::wcstoul(i->c_str()+13,nullptr,10));
                i=positional.erase(i);
            }else if(*i==L"--budokai2.5"){
                budokai25=true;i=positional.erase(i);
            }else if(i->rfind(L"--fight-engine=",0u)==0u){
                fightEngine.program=i->substr(15u);i=positional.erase(i);
            }else if(i->rfind(L"--fight-disc=",0u)==0u){
                fightEngine.disc=i->substr(13u);i=positional.erase(i);
            }else if(i->rfind(L"--netplay",0u)==0u){
                const int bytes=WideCharToMultiByte(CP_UTF8,0,i->c_str(),int(i->size()),nullptr,0,nullptr,nullptr);
                std::string value(size_t(std::max(bytes,0)),'\0');
                if(bytes>0)WideCharToMultiByte(CP_UTF8,0,i->c_str(),int(i->size()),value.data(),bytes,nullptr,nullptr);
                if(!openkai2::netplay::parse_argument(value,online))throw std::runtime_error("unknown option "+value);
                i=positional.erase(i);
            }else ++i;
        }
        openkai2::set_window_fps_limit(openkai2::parse_window_fps_limit(fpsLimit));
        count=int(positional.size())+1;
        const std::wstring argument=count==2 ? positional.front() : L"";
        if (count==2 && (argument==L"--help" || argument==L"-h")) { usage(); return 0; }
        if (count==2 && argument==L"--audio-test") { log.open("audio-test.log");return openkai2::test_host_audio(); }
        if (count==2 && argument==L"--self-test") return openkai2::run_runtime_checks();
        if (count==2 && argument==L"--gpu-self-test") {log.open("gpu-test.log");return openkai2::run_gpu_checks(true);}
        if (count==2 && argument==L"--display-self-test") {log.open("display-test.log");return openkai2::test_presentation_filters();}
        if (positional.size()==2 && positional[0]==L"--create-profile") {
            const auto name=std::filesystem::path(positional[1]).u8string();
            return createProfile(preferences,std::string(name.begin(),name.end()));
        }
        if (positional.size()==2 && positional[0]==L"--guide-host") {
            const auto &id=positional[1];
            if (id.empty() || id.size()>10 || id.find_first_not_of(L"0123456789")!=std::wstring::npos) return 2;
            const auto pid=std::wcstoull(id.c_str(),nullptr,10);
            if (!pid || pid>0xffffffffu || !openkai2::launcher::active_profile_index(preferences)) return 2;
            FreeConsole();
            return openkai2::launcher::run_window({},unsigned(pid));
        }
        if (count>2) { usage(); return 2; }
        interactive=count==1;
        if(interactive) {log.open("launcher.log");FreeConsole();return openkai2::launcher::run_window(discs);}
        if (!interactive) image=argument;
#else
        std::vector<std::string> positional;
        for(int i=1;i<argc;++i){
            const std::string argument=argv[i];
            if(argument.rfind("--renderer=",0u)==0u)renderer=argument.substr(11u);
            else if(argument.rfind("--fps-limit=",0u)==0u)
                fpsLimit=argument.substr(12u);
            else if(argument.rfind("--load-state=",0u)==0u)
                loadState=unsigned(std::strtoul(argument.c_str()+13,nullptr,10));
            else if(argument=="--budokai2.5")budokai25=true;
            else if(argument.rfind("--fight-engine=",0u)==0u)fightEngine.program=argument.substr(15u);
            else if(argument.rfind("--fight-disc=",0u)==0u)fightEngine.disc=argument.substr(13u);
            else if(openkai2::netplay::parse_argument(argument,online)){}
            else positional.push_back(argument);
        }
        openkai2::set_window_fps_limit(openkai2::parse_window_fps_limit(fpsLimit));
        if(positional.size()==1u && (positional[0]=="--help" || positional[0]=="-h")){usage();return 0;}
        if(positional.size()==1u && positional[0]=="--audio-test"){log.open("audio-test.log");return openkai2::test_host_audio();}
        if(positional.size()==1u && positional[0]=="--self-test")return openkai2::run_runtime_checks();
        if(positional.size()==1u && positional[0]=="--gpu-self-test"){log.open("gpu-test.log");return openkai2::run_gpu_checks(true);}
        if(positional.size()==1u && positional[0]=="--display-self-test"){log.open("display-test.log");return openkai2::test_presentation_filters();}
        if(positional.size()==2 && positional[0]=="--create-profile")
            return createProfile(preferences,positional[1]);
        if(positional.size()!=1u){usage();return 2;}
        image=positional[0];
#endif
        if (!openkai2::launcher::active_profile_index(preferences)) {
            log.open();
            throw std::runtime_error(openkai2::launcher::profile_required);
        }
        openkai2::GraphicsSettings display;
        display.width=preferences.width;display.height=preferences.height;
        display.textureFilter=preferences.textureFilter;display.upscaler=preferences.upscaler;
        display.antialiasing=preferences.antialiasing;display.aspect=preferences.aspect;display.internalScale=preferences.internalScale;
        display.automaticScale=display.internalScale==0u;
        display.effect=std::min(preferences.imageEffect,6u);display.color=std::min(preferences.colorCorrection,5u);display.brightness=std::min(preferences.brightness,3u);
        if(display.internalScale==0u){
            unsigned target=preferences.height;
#ifdef _WIN32
            if(preferences.windowMode!=0)target=unsigned(std::max(1,GetSystemMetrics(SM_CYSCREEN)));
#endif
            display.internalScale=openkai2::automatic_internal_scale(target,preferences.hdTextures!=0);
            std::cout << "[display] internal_scale=auto display_height=" << target << " chosen=" << display.internalScale << "x\n";
        }
        display.hdTextures=preferences.hdTextures;display.textureFolder=openkai2::launcher::textures_directory();
        display.borderless=preferences.windowMode!=0;display.vsync=preferences.vsync;
        openkai2::set_graphics_settings(display);
        openkai2::set_widescreen_hud(0u, 0u, true);
        openkai2::set_renderer_preference(renderer);
        openkai2::set_asynchronous_raster(true);
        openkai2::launcher::SessionLock gameSession;
        openkai2::DiscordPresence presence;
        using openkai2::discord::Scene;
        using openkai2::discord::Game;
        const bool hybridLaunch=budokai25 || (!fightEngine.program.empty() && !fightEngine.disc.empty());
        presence.set_game(hybridLaunch ? Game::budokai25 : Game::budokai2);
        presence.update(Scene::budokai2_start);
        presence.enable(preferences.discordPresence);
        presence.watch_enabled([]{return openkai2::launcher::read_settings(openkai2::launcher::settings_path(), true).discordPresence;});
        log.open();
        std::cout << "[build] source_revision=" OPENKAI2_SOURCE_REVISION " renderer="
                  << openkai2::renderer_preference() << " presentation=async" << std::endl;
        openkai2::use_full_host_performance();
        std::cout << "[display] fps_limit=" << openkai2::window_fps_limit() << " game_timing=original\n";
        std::cout << "[display:settings] size=" << display.width << 'x' << display.height
                  << " mode=" << (display.borderless ? "borderless" : "windowed")
                  << " vsync=" << display.vsync << " aspect=" << display.aspect
                  << " antialiasing=" << display.antialiasing << " texture_filter=" << display.textureFilter
                  << " upscaler=" << display.upscaler << " internal_scale=" << display.internalScale << " hd_textures=" << display.hdTextures << std::endl;
        openkai2::verify_runtime_layout(sizeof(VU1Interpreter),sizeof(PS2Runtime));
        std::cout << "[launcher] Startup log: " << log.path.string() << std::endl;

        openkai2::DiscOptions options;
        size_t verified=0;
        options.progress=[&verified](const std::string& message) {
            if (message.rfind("Verifying ",0)==0 && ++verified>1 && verified%128!=0) return;
            std::cout << "[disc] " << message << std::endl;
        };
        const auto disc=openkai2::prepare_disc(image,openkai2::default_cache_directory(),options);
        std::cout << "[disc] Verified " << disc.files.size() << " files (" << disc.bytes_verified
                  << " bytes); refreshed " << disc.files_repaired << " cached files.\n"
                  << "[disc] ISO SHA-256: " << disc.image_sha256 << std::endl;
        const auto category=online.enabled || hybridLaunch ? openkai2::speedrun::Category::off : openkai2::speedrun::Category(preferences.speedrun);
        const bool speedrun=category!=openkai2::speedrun::Category::off;
        const bool hardcore=!preferences.raToken.empty() && preferences.raHardcore && !online.enabled && !preferences.achievementsPaused && !budokai25;
        const auto runProfile=openkai2::speedrun::run_profile(category,online.enabled ? 0u : std::min(preferences.cpuDifficulty,6u));
        openkai2::launcher::SpeedrunCards runCards;
        PS2Runtime runtime;
        openkai2::set_machine_state_identity(std::string(OPENKAI2_SOURCE_REVISION)+":"+disc.image_sha256);
        EeScheduler::setStatePointHook([](EeScheduler &scheduler) {
            if (!openkai2::high_frame_rate_drawing()) openkai2::machine_state_point(scheduler);
        });
        {
            namespace run=openkai2::speedrun;
            run::OverlayOptions overlay;
            openkai2::crypto::Seed seed{};
            if (openkai2::crypto::from_hex(preferences.onlineKeys[*openkai2::launcher::active_profile_index(preferences)],seed.data(),seed.size())) {
                const auto key=openkai2::crypto::public_key(seed);
                overlay.profile=openkai2::crypto::to_hex(key.data(),key.size());
            }
            overlay.category=category;
            overlay.permadeath=speedrun && !run::tournament(category) && preferences.permadeath;
            overlay.fps_counter=preferences.fpsCounter;
            overlay.achievements_paused=preferences.achievementsPaused;
            overlay.ra_hardcore=hardcore;
            if (!preferences.raToken.empty() && !preferences.achievementsPaused && !budokai25) {
                overlay.ra_user=preferences.raUser;overlay.ra_token=preferences.raToken;
                overlay.ra_hash=openkai2::retro::disc_hash(image);
                std::cout << "[achievements] RetroAchievements hash " << (overlay.ra_hash.empty() ? std::string("unavailable") : overlay.ra_hash)
                          << (hardcore ? " hardcore" : " softcore") << std::endl;
            }
            if (preferences.achievementsPaused) std::cout << "[achievements] paused: Unlock all changed this memory card" << std::endl;
            overlay.load_state=speedrun || online.enabled || hardcore ? 0u : loadState;
            if (const char* menu=std::getenv("OPENKAI2_MAIN_MENU"); menu && *menu=='1') {
                overlay.skip_to_menu=true;
#ifdef _WIN32
                _putenv_s("OPENKAI2_MAIN_MENU","");
#else
                unsetenv("OPENKAI2_MAIN_MENU");
#endif
            }
            overlay.items=preferences.overlayItems|openkai2::speedrun::overlay_required;
            overlay.corner=preferences.overlayCorner;
            overlay.size=preferences.overlaySize;
            overlay.background=preferences.overlayBackground;
            overlay.margin=preferences.overlayMargin;overlay.shape=preferences.overlayShape;overlay.title=preferences.overlayTitle;
            overlay.split_rows=run::overlay_split_rows[std::min(preferences.overlaySplits,3u)];
            overlay.cpu=online.enabled || hardcore ? 0u : std::min(preferences.cpuDifficulty,6u);
            overlay.randomizer=preferences.randomizer && !online.enabled && !hardcore;
            overlay.decimals=run::tournament(category) ? 3u : std::min(preferences.overlayDecimals,3u);
            for (unsigned role=0;role<run::overlay_color_roles;++role) {
                const auto& c=run::overlay_colors[std::min(preferences.overlayColors[role],run::overlay_color_count-1u)];
                overlay.colors[role]={c.r,c.g,c.b};
            }
            overlay.logs=log.path.parent_path()/"speedruns";
            overlay.splits=log.path.parent_path().parent_path()/"splits"/run::splits_name(category,overlay.permadeath,overlay.cpu,overlay.randomizer);
            const auto appearance=openkai2::launcher::split_appearance(preferences,overlay.splits.filename().string(),
                openkai2::launcher::settings_path().parent_path()/"overlay"/"images");
            overlay.split_names=appearance.names;overlay.split_images=appearance.images;
            overlay.items|=run::overlay_bit(run::show_timer)|run::overlay_bit(run::show_splits);
            if (speedrun) {
                std::vector<run::DiscFileHash> hashes;
                for (const auto& file : disc.files) hashes.push_back({file.path.generic_string(),file.sha256});
                overlay.problems=run::check_game_files(hashes);
                const auto exe=run::executable_path();
                overlay.header={
                    std::string("OpenKai2 ")+openkai2::launcher::application_version+" source "+OPENKAI2_SOURCE_REVISION,
                    "executable sha256 "+(exe.empty() ? std::string("unknown") : openkai2::sha256_file(exe)),
                    "iso sha256 "+disc.image_sha256,
                    std::string("game executable sha256 ")+openkai2::retail_elf_sha256+" (US retail)",
                    std::string("game data ")+(overlay.problems.empty() ? "matches the US retail disc" : "differs from the US retail disc"),
                    "category "+run::category_label(category,overlay.cpu,overlay.randomizer)+(overlay.permadeath ? " permadeath" : ""),
                    std::string("cpu difficulty ")+openkai2::cpu::level_name(overlay.cpu),
                    "timing: starts when Dragon World starts, ends on the last hit of Kid Buu",
                    "renderer "+openkai2::renderer_preference()+" fps_limit "+std::to_string(openkai2::window_fps_limit())+
                        " size "+std::to_string(display.width)+"x"+std::to_string(display.height)+" mods off"};
            }
            run::install_overlay(runtime,std::move(overlay),presence);
        }
        const char *storyEnvironment=std::getenv("OPENKAI2_STORY_HOST");
        const bool storyHost=!fightEngine.program.empty() && !fightEngine.disc.empty() && !speedrun && !online.enabled && !hardcore && !loadState &&
            !(storyEnvironment && std::string(storyEnvironment)=="0");
        const bool sharedScreen=!fightEngine.program.empty() && !fightEngine.disc.empty() && !speedrun && !online.enabled && !hardcore &&
            openkai2::fight_screen::host_start();
        if (storyHost && !sharedScreen) openkai2::fight_bridge::start_hidden();
        if (!runtime.initialize("OpenKai2 | Dragon Ball Z: Budokai 2"))
            throw std::runtime_error("Runtime initialization failed; see the startup log");
        openkai2::set_machine_memory(runtime.memory().getRDRAM(),PS2_RAM_SIZE);
        if (!runtime.loadELF(disc.executable.string()))
            throw std::runtime_error("Cannot load the verified game executable; see the startup log");
#ifdef _WIN32
        openkai2::attach_game_guide(GetWindowHandle(),hybridLaunch ? 1u : 0u);
#endif
        auto paths=PS2Runtime::getIoPaths();
        paths.cdImage=std::filesystem::absolute(image);
        if (openkai2::recomplauncher_data()) {
            paths.mcRoot=openkai2::memory_card_directory(disc);
            std::filesystem::create_directories(paths.mcRoot);
        }
        if (speedrun) {
            paths.mcRoot=runCards.prepare(paths.mcRoot,runProfile);
            std::cout << "[speedrun] fresh attempt; separate memory card; manual save states disabled" << std::endl;
        }
        PS2Runtime::setIoPaths(paths);
        openkai2::speedrun::install_run_settings(runtime.memory().getRDRAM(),PS2_RAM_SIZE,runProfile);
        const auto modsDirectory=openkai2::mods::default_mods_directory();
        const auto mods=speedrun || online.enabled || hardcore ? std::vector<std::filesystem::path>{} : openkai2::mods::enabled_mod_folders(modsDirectory);
        if (hardcore) std::cout << "[achievements] hardcore: mods, CPU difficulty, randomizer and save states are off" << std::endl;
        if (speedrun) std::cout << "[speedrun] " << openkai2::speedrun::category_name(category)
                                << " run: mods are off" << std::endl;
        if (online.enabled) {
            std::cout << "[netplay] online play: mods are off" << std::endl;
            openkai2::netplay::prepare_memory_card(online);
        }
        const bool muteMusic=!preferences.music && !online.enabled;
        const auto applied=openkai2::mods::DiscOverlay::global().configure(paths.cdImage,mods,muteMusic);
        if (muteMusic) std::cout << "[audio] music off: " << openkai2::mods::DiscOverlay::global().muted_tracks() << " music tracks silenced" << std::endl;
        else if (!preferences.music) std::cout << "[audio] music off is ignored in online play so both players read the same disc" << std::endl;
        std::cout << "[mods] directory=" << modsDirectory.string() << " enabled=" << mods.size()
                  << " replaced_files=" << applied.replaced_files << " replaced_entries=" << applied.replaced_entries
                  << " added_entries=" << applied.added_entries << " relocated_files=" << applied.relocated_files << std::endl;
        for (const auto& mod : mods) std::cout << "[mods] loaded " << mod.filename().string() << std::endl;
        for (const auto& note : applied.notes) std::cout << "[mods] " << note << std::endl;
        const auto roster=openkai2::mods::load_roster(mods,applied);
        for (const auto& line : openkai2::mods::apply_roster(runtime.memory().getRDRAM(),PS2_RAM_SIZE,roster))
            std::cout << "[mods] " << line << std::endl;
        for (const auto& line : openkai2::mods::configure_select_screen(runtime.memory().getRDRAM(),PS2_RAM_SIZE,roster))
            std::cout << "[mods] " << line << std::endl;
        try {
            openkai2::mods::set_capsule_store(paths.mcRoot / openkai2::mods::capsule_store_name);
            for (const auto& line : openkai2::mods::install_capsules(mods))
                std::cout << "[mods] " << line << std::endl;
        } catch (const std::exception& error) {
            openkai2::mods::configure_capsules(openkai2::mods::capsule_original_count);
            std::cout << "[mods] capsules: " << error.what() << std::endl;
        }
        std::vector<std::string> stageNotes;
        const auto stages=openkai2::mods::load_stage_mods(mods,applied,&stageNotes);
        for (const auto& note : stageNotes) std::cout << "[mods] " << note << std::endl;
        if (!openkai2::mods::stage_mods_enabled && !stages.empty())
            std::cout << "[mods] stage: " << stages.size() << " stage mod(s) not applied; stage mods are turned off" << std::endl;
        else
            for (const auto& line : openkai2::mods::apply_stage_mods(runtime.memory().getRDRAM(),PS2_RAM_SIZE,stages))
                std::cout << "[mods] " << line << std::endl;
        auto alternates=openkai2::mods::build_alternates(runtime.memory().getRDRAM(),PS2_RAM_SIZE,roster);
        if (!alternates.empty())
            std::cout << "[mods] select: R2 switches characters on shared spots" << std::endl;
        openkai2::mods::install_alternates(runtime.memory().getRDRAM(),PS2_RAM_SIZE,std::move(alternates));
        const bool fightEngineOn=!fightEngine.program.empty() && !fightEngine.disc.empty() && !speedrun && !online.enabled && !hardcore;
        if (!fightEngine.program.empty() && !fightEngineOn)
            std::cout << "[fight-bridge] Budokai 3 fights are off in speedrun, online and hardcore play" << std::endl;
        struct StopFightEngine {
            ~StopFightEngine() {
                openkai2::story_host::active().stop();
                openkai2::fight_bridge::active().stop();
                openkai2::fight_screen::host_stop();
            }
        } stopFightEngine;
        if (fightEngineOn) {
            auto &bridge=openkai2::fight_bridge::active();
            bridge.covered=[] { return openkai2::story_host::active().hidden(); };
            bridge.parked=[] { return openkai2::story_host::active().parked(); };
            bridge.tray=[](int16_t character) {
                return openkai2::story_host::active().running() ? openkai2::story_host::active().tray(character) : std::vector<int16_t>{};
            };
            fightEngine.arguments={"--fps-limit="+fpsLimit,"--renderer="+renderer};
            bool started=false;
            if (storyHost) {
                try {
                    openkai2::story_host::active().start(fightEngine,[fightEngine] {
                        try {
                            openkai2::fight_bridge::active().start(fightEngine);
                        } catch (const std::exception &error) {
                            std::cout << "[fight-bridge] " << error.what() << "; Budokai 2 plays its own fights" << std::endl;
                        }
                    });
                    started=true;
                } catch (const std::exception &error) {
                    std::cout << "[story-host] " << error.what() << "; Budokai 2 shows its own menus" << std::endl;
                }
            }
            if (!started) openkai2::fight_bridge::active().start(fightEngine);
        }
        if (budokai25 && !fightEngineOn) std::cout << "[budokai2.5] Budokai 3 fights need the Budokai 3 ISO and are off in speedrun, online and hardcore play; Budokai 2 plays its own fights" << std::endl;
        const unsigned cpuLevel=online.enabled || hardcore ? 0u : std::min(preferences.cpuDifficulty,6u);
        openkai2::cpu::install(runtime.memory().getRDRAM(),PS2_RAM_SIZE,cpuLevel,!online.enabled,speedrun);
        originalAiInitializer = runtime.lookupFunction(0x223bd0u);
        struct RestoreAiInitializer {
            PS2Runtime& runtime;
            PS2Runtime::RecompiledFunction original;
            ~RestoreAiInitializer() { runtime.replaceFunction(0x223bd0u,original); }
        } restoreAi{runtime,originalAiInitializer};
        if (!originalAiInitializer || !runtime.replaceFunction(0x223bd0u, initializeBattleAi))
            throw std::runtime_error("Cannot bind the battle CPU behavior setup");
        const bool randomize=preferences.randomizer && !online.enabled && !hardcore;
        openkai2::randomizer::active().enable(randomize,uint64_t(std::chrono::steady_clock::now().time_since_epoch().count()));
        {
            const char *discMode = std::getenv("OPENKAI2_DISC_TIMING");
            eeDisc.enable(!(discMode && std::string(discMode) == "instant") && (preferences.ps2LoadTimes || speedrun || online.enabled));
            static const bool hostStateSaved = (openkai2::add_machine_state_part([](StateArchive &archive) {
                eeDisc.serializeState(archive);
                archive(openkai2::guest_random_state());
                openkai2::randomizer::active().serializeState(archive);
                openkai2::cpu::Tracker tracker = openkai2::cpu::active_tracker();
                archive(tracker);
                if (archive.loading()) openkai2::cpu::set_active_tracker(tracker);
            }), true);
            (void)hostStateSaved;
            originalCdRead = runtime.lookupFunction(cd_read_entry);
            originalCdSeek = runtime.lookupFunction(cd_seek_entry);
            originalCdSync = runtime.lookupFunction(cd_sync_entry);
            if (!originalCdRead || !originalCdSeek || !originalCdSync || !runtime.replaceFunction(cd_read_entry, timedCdRead) ||
                !runtime.replaceFunction(cd_seek_entry, timedCdSeek) || !runtime.replaceFunction(cd_sync_entry, timedCdSync))
                throw std::runtime_error("Cannot bind the disc reads");
            std::cout << "[cdvd:timing] game reads " << (eeDisc.enabled() ? (preferences.ps2LoadTimes ? "take PS2 drive time (4x DVD CAV, 30/100 ms seeks)" : online.enabled ? "take PS2 drive time so both players stay in sync" : "take PS2 drive time because speedrun mode requires it") : "are as fast as this PC allows") << std::endl;
            const char *runAheadEnvironment=std::getenv("OPENKAI2_RUNAHEAD");
            unsigned runAhead=runAheadEnvironment && *runAheadEnvironment ? unsigned(std::strtoul(runAheadEnvironment,nullptr,10)) : preferences.runAhead;
            if (speedrun || online.enabled || fightEngineOn) runAhead=0;
            openkai2::configure_run_ahead(runAhead);
            if (openkai2::run_ahead_frames())
                std::cout << "[runahead] showing the game " << openkai2::run_ahead_frames() << " frame(s) ahead to cut input lag" << std::endl;
            const bool exactFrames=speedrun || online.enabled || hardcore || fightEngineOn || openkai2::run_ahead_frames() ||
                std::getenv("OPENKAI2_DETERMINISM") || std::getenv("OPENKAI2_ROLLBACK_TEST");
            static const bool highFrameRateReset = (openkai2::add_machine_state_part([](StateArchive &archive) {
                if (archive.loading()) openkai2::reset_high_frame_rate();
            }), true);
            (void)highFrameRateReset;
            openkai2::HighFrameRateGame highFrameRate;
            highFrameRate.scheduler=0x1483b0u;
            highFrameRate.taskHead=0x3b5358u;
            highFrameRate.taskSentinel=0x3b53b0u;
            highFrameRate.battlePointer=0x3a4cb4u;
            highFrameRate.battleBytes=0x9000u;
            highFrameRate.frameStep=0x3a4b5cu;
            highFrameRate.frameUnit=[](const uint8_t *memory) { return memory[0x3a4b78u] == 3u ? 1.2f : 1.0f; };
            highFrameRate.drawTask=[](const char *name, uint32_t) {
                std::string lower(name);
                std::transform(lower.begin(),lower.end(),lower.begin(),[](unsigned char c) { return char(std::tolower(c)); });
                return lower.find("draw")!=std::string::npos || lower=="btbaftscr" || lower=="[btl] buf efct";
            };
            openkai2::install_high_frame_rate(runtime,std::move(highFrameRate),
                exactFrames ? 1u : openkai2::high_frame_rate_limit(preferences.highFrameRate,fpsLimit));
        }
        openkai2::install_replay_camera(runtime,set_view,0x60u,openkai2::CameraLayout::eye_then_target);
        struct RestoreDiscReads {
            PS2Runtime& runtime;
            ~RestoreDiscReads() {
                if (originalCdRead) runtime.replaceFunction(cd_read_entry, originalCdRead);
                if (originalCdSeek) runtime.replaceFunction(cd_seek_entry, originalCdSeek);
                if (originalCdSync) runtime.replaceFunction(cd_sync_entry, originalCdSync);
            }
        } restoreDiscReads{runtime};
        originalBattleRequest = runtime.lookupFunction(openkai2::randomizer::battle_request_entry);
        struct RestoreBattleRequest {
            PS2Runtime& runtime;
            PS2Runtime::RecompiledFunction original;
            ~RestoreBattleRequest() { if (original) runtime.replaceFunction(openkai2::randomizer::battle_request_entry,original); }
        } restoreRequest{runtime,originalBattleRequest};
        if (!originalBattleRequest || !runtime.replaceFunction(openkai2::randomizer::battle_request_entry, requestBattle))
            throw std::runtime_error("Cannot bind the battle request");
        if (fightEngineOn) {
            originalScheduler = runtime.lookupFunction(task_scheduler);
            if (!originalScheduler || !runtime.hasFunction(fighter_damage) || !runtime.replaceFunction(task_scheduler, scheduleWithFightEngine))
                throw std::runtime_error("Cannot bind the task scheduler for Budokai 3 fights");
            std::cout << "[fight-bridge] Budokai 2.5: every fight plays on the Budokai 3 engine" << std::endl;
        }
        if (randomize) std::cout << "[randomizer] on: the player's character changes every Dragon World and World Tournament fight" << std::endl;
        if (cpuLevel) std::cout << "[cpu] difficulty " << openkai2::cpu::level_name(cpuLevel) << (speedrun ? " (locked for the run)" : "") << std::endl;
        else if (preferences.cpuDifficulty) std::cout << "[cpu] difficulty Z levels are off online" << std::endl;
        if (speedrun)
            presence.update(Scene::speedrun, openkai2::speedrun::category_name(category));
        else
            presence.update(online.enabled ? Scene::online_connecting : Scene::budokai2);
        std::unique_ptr<openkai2::netplay::Session> session;
        if (online.enabled)
            session=openkai2::netplay::start_game_session(runtime,online,std::string(OPENKAI2_SOURCE_REVISION)+":"+disc.image_sha256);
        runtime.run();
        openkai2::netplay::stop_game_session(session);
        restart=openkai2::speedrun::reset_requested();
    } catch (const std::exception& error) {
        std::cerr << "[OpenKai2] " << error.what() << std::endl;
#ifdef _WIN32
        if (interactive) {
            const auto message=std::string(error.what())+"\n\nStartup log: "+log.path.string();
            MessageBoxA(nullptr,message.c_str(),"OpenKai2 startup failed",MB_OK|MB_ICONERROR);
        }
#endif
        return 1;
    }
    if (restart) {
        std::cout << "[speedrun] restarting" << std::endl;
        if (openkai2::speedrun::restart_to_menu()) {
#ifdef _WIN32
            _putenv_s("OPENKAI2_MAIN_MENU","1");
#else
            setenv("OPENKAI2_MAIN_MENU","1",1);
#endif
        }
        return openkai2::speedrun::relaunch(argc,argv) ? 0 : 1;
    }
    return 0;
}
