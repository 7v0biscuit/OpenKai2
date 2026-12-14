// SPDX-License-Identifier: GPL-3.0-only
#include "host_session.h"
#include "disc_image.h"
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iterator>
#include <stdexcept>
#include <thread>
#include <atomic>
#ifndef _WIN32
#include <csignal>
#include <fcntl.h>
#include <unistd.h>
#endif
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
void publish_game_scene(void *window, GameScene scene) {
#ifdef _WIN32
    const auto hwnd=static_cast<HWND>(window);
    const auto value=reinterpret_cast<HANDLE>(uintptr_t(scene)+1);
    if (hwnd && GetPropW(hwnd,L"OpenKai2.GameScene")!=value)
        SetPropW(hwnd,L"OpenKai2.GameScene",value);
#else
    (void)window;
    (void)scene;
#endif
}

void attach_game_guide(void *window, unsigned mode) {
#ifdef _WIN32
    const auto game = static_cast<HWND>(window);
    if (!game || !SetPropW(game,L"OpenKai2.GameMode",reinterpret_cast<HANDLE>(uintptr_t(mode+1))) ||
        FindWindowW(L"OpenKai2.Launcher",nullptr)) return;
    wchar_t module[32768]{};
    const auto size=GetModuleFileNameW(nullptr,module,DWORD(std::size(module)));
    if (!size || size>=std::size(module)) return;
    const auto folder=std::filesystem::path(module).parent_path();
    auto launcher=folder/L"OpenKai2.exe";
    std::error_code error;
    if (!std::filesystem::is_regular_file(launcher,error)) launcher=folder.parent_path()/L"OpenKai2.exe";
    if (!std::filesystem::is_regular_file(launcher,error)) return;
    auto command=L"\""+launcher.wstring()+L"\" --guide-host "+std::to_wstring(GetCurrentProcessId());
    STARTUPINFOW startup{};
    startup.cb=sizeof(startup);
    PROCESS_INFORMATION process{};
    if (CreateProcessW(launcher.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,
                       launcher.parent_path().c_str(),&startup,&process)) {
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
#else
    (void)window;
    (void)mode;
#endif
}

namespace {
#ifdef _WIN32
HANDLE crashLog = INVALID_HANDLE_VALUE;
#else
int crashLog = -1;
#endif
std::atomic<bool> crashing{false};

void appendCrashLine(const char *line) {
    const size_t length = std::strlen(line);
#ifdef _WIN32
    DWORD written = 0;
    if (crashLog != INVALID_HANDLE_VALUE) WriteFile(crashLog, line, DWORD(length), &written, nullptr);
#else
    if (crashLog >= 0) {
        const ssize_t written = ::write(crashLog, line, length);
        (void)written;
    }
#endif
}

void reportTermination() {
    char line[512];
    const char *what = "unknown exception";
    std::string message;
    if (const auto current = std::current_exception()) {
        try {
            std::rethrow_exception(current);
        } catch (const std::exception &error) {
            message = error.what();
            what = message.c_str();
        } catch (...) {
        }
    } else {
        what = "no active exception";
    }
    std::snprintf(line, sizeof line, "[crash] uncaught exception: %s\n", what);
    appendCrashLine(line);
    std::abort();
}

#ifdef _WIN32
LONG WINAPI reportCrash(EXCEPTION_POINTERS *exception) {
    if (crashing.exchange(true)) return EXCEPTION_CONTINUE_SEARCH;
    char line[256];
    const auto *record = exception ? exception->ExceptionRecord : nullptr;
    const auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    const auto address = record ? reinterpret_cast<uintptr_t>(record->ExceptionAddress) : 0u;
    HMODULE module = nullptr;
    char name[MAX_PATH]{};
    if (address && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                      reinterpret_cast<LPCWSTR>(address), &module))
        GetModuleFileNameA(module, name, MAX_PATH);
    const char *file = std::strrchr(name, '\\');
    std::snprintf(line, sizeof line, "[crash] code=0x%08lx module=%s offset=0x%llx exe_offset=0x%llx\n",
                  record ? record->ExceptionCode : 0ul, file ? file + 1 : name,
                  static_cast<unsigned long long>(address - reinterpret_cast<uintptr_t>(module)),
                  static_cast<unsigned long long>(address - base));
    appendCrashLine(line);
    return EXCEPTION_CONTINUE_SEARCH;
}
#else
void reportCrash(int signal) {
    if (crashing.exchange(true)) _exit(128 + signal);
    char line[32] = "[crash] signal=";
    size_t length = std::strlen(line);
    char digits[12];
    size_t count = 0;
    for (unsigned value = unsigned(signal); count == 0 || value; value /= 10u) digits[count++] = char('0' + value % 10u);
    while (count) line[length++] = digits[--count];
    line[length++] = '\n';
    line[length] = 0;
    appendCrashLine(line);
    std::signal(signal, SIG_DFL);
    std::raise(signal);
    _exit(128 + signal);
}
#endif

void installCrashReport(const std::filesystem::path &log) {
#ifdef _WIN32
    if (crashLog != INVALID_HANDLE_VALUE) CloseHandle(crashLog);
    crashLog = CreateFileW(log.wstring().c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
#else
    if (crashLog >= 0) ::close(crashLog);
    crashLog = ::open(log.c_str(), O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0644);
#endif
    std::set_terminate(reportTermination);
#ifdef _WIN32
    SetUnhandledExceptionFilter(reportCrash);
#else
    for (const int signal : {SIGSEGV, SIGILL, SIGFPE, SIGBUS, SIGABRT}) std::signal(signal, reportCrash);
#endif
}
}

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
    path=data_directory()/"logs"/filename;
    std::filesystem::create_directories(path.parent_path());
    file_.open(path,std::ios::out|std::ios::trunc);
    if (!file_) throw std::runtime_error("Cannot write startup log: "+path.string());
    old_output_=std::cout.rdbuf(&output_);
    old_errors_=std::cerr.rdbuf(&errors_);
    installCrashReport(path);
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
