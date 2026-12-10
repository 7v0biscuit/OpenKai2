// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <streambuf>

namespace openkai2 {
class TeeBuffer : public std::streambuf {
    std::streambuf *console_, *file_;
    std::mutex& mutex_;
protected:
    std::streamsize xsputn(const char* data, std::streamsize size) override;
    int overflow(int value) override;
    int sync() override;
public:
    TeeBuffer(std::streambuf* console, std::streambuf* file, std::mutex& mutex)
        : console_(console), file_(file), mutex_(mutex) {}
};

class StartupLog {
    std::ofstream file_;
    std::mutex mutex_;
    TeeBuffer output_{std::cout.rdbuf(),file_.rdbuf(),mutex_};
    TeeBuffer errors_{std::cerr.rdbuf(),file_.rdbuf(),mutex_};
    std::streambuf *old_output_=nullptr, *old_errors_=nullptr;
public:
    std::filesystem::path path;
    void open(const char* filename="startup.log");
    ~StartupLog();
};

void use_full_host_performance();
enum class GameScene : unsigned { playing, menus, battle, dragon_world, tournament, versus, online_battle, speedrun };
void publish_game_scene(void *window, GameScene scene);
void attach_game_guide(void *window, unsigned mode);
}
