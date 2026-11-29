// SPDX-License-Identifier: GPL-3.0-only
#include "host_session.h"
#include "disc_image.h"
#include <stdexcept>
#include <thread>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
extern "C" {
__declspec(dllexport) DWORD NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

namespace openkai2 {
std::streamsize TeeBuffer::xsputn(const char* data, std::streamsize size) {
    std::lock_guard<std::mutex> guard(mutex_);
    const auto written=file_->sputn(data,size);
    console_->sputn(data,size);
    return written;
}

int TeeBuffer::overflow(int value) {
    if (traits_type::eq_int_type(value,traits_type::eof())) return traits_type::not_eof(value);
    const char ch=traits_type::to_char_type(value);
    return xsputn(&ch,1)==1 ? value : traits_type::eof();
}

int TeeBuffer::sync() {
    std::lock_guard<std::mutex> guard(mutex_);
    const auto file_result=file_->pubsync();
    console_->pubsync();
    return file_result==0 ? 0 : -1;
}

void StartupLog::open(const char* filename) {
    path=default_cache_directory().parent_path()/"logs"/filename;
    std::filesystem::create_directories(path.parent_path());
    file_.open(path,std::ios::out|std::ios::trunc);
    if (!file_) throw std::runtime_error("Cannot write startup log: "+path.string());
    old_output_=std::cout.rdbuf(&output_);
    old_errors_=std::cerr.rdbuf(&errors_);
}

StartupLog::~StartupLog() {
    if (old_output_) { std::cout.flush(); std::cout.rdbuf(old_output_); }
    if (old_errors_) { std::cerr.flush(); std::cerr.rdbuf(old_errors_); }
}

void use_full_host_performance() {
#ifdef _WIN32
    const bool priority = SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS) != 0;
    PROCESS_POWER_THROTTLING_STATE throttling{};
    throttling.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    throttling.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED;
    throttling.StateMask = 0;
    using SetProcessInfo = BOOL (WINAPI *)(HANDLE, PROCESS_INFORMATION_CLASS, LPVOID, DWORD);
    const auto setProcessInfo = reinterpret_cast<SetProcessInfo>(
        GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetProcessInformation"));
    const bool unthrottled = setProcessInfo && setProcessInfo(
        GetCurrentProcess(), ProcessPowerThrottling, &throttling, sizeof throttling) != 0;
    std::cout << "[host] cores=" << std::thread::hardware_concurrency() << " priority=" << (priority ? "above_normal" : "normal")
              << " power_throttling=" << (unthrottled ? "off" : "system") << " gpu_preference=high_performance" << std::endl;
#else
    std::cout << "[host] cores=" << std::thread::hardware_concurrency() << std::endl;
#endif
}
}
