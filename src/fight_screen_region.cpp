// SPDX-License-Identifier: GPL-3.0-only
#include "fight_screen.h"
#include <algorithm>
#include <cstring>
#include <iostream>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace openkai2::fight_screen {

unsigned long current_process() {
#ifdef _WIN32
    return GetCurrentProcessId();
#else
    return (unsigned long)getpid();
#endif
}

void Region::add_keys(uint32_t pressed, uint32_t held) {
    if (!header_) return;
    if (pressed) header_->pressed.fetch_or(pressed, std::memory_order_acq_rel);
    header_->held.store(held, std::memory_order_relaxed);
}

uint32_t Region::take_pressed() {
    return header_ ? header_->pressed.exchange(0u, std::memory_order_acq_rel) : 0u;
}

uint32_t Region::held() const {
    return header_ ? header_->held.load(std::memory_order_relaxed) : 0u;
}

void Region::post_notice(const std::string &text) {
    if (!header_ || text.empty()) return;
    const uint64_t stable = header_->notice_sequence.load(std::memory_order_relaxed) & ~uint64_t(1u);
    header_->notice_sequence.store(stable + 1u, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    const size_t bytes = std::min(text.size(), sizeof header_->notice - 1u);
    std::memcpy(header_->notice, text.data(), bytes);
    header_->notice[bytes] = '\0';
    header_->notice_sequence.store(stable + 2u, std::memory_order_release);
}

std::string Region::take_notice() {
    if (!header_) return {};
    const uint64_t sequence = header_->notice_sequence.load(std::memory_order_acquire);
    if (!sequence || (sequence & 1u) || sequence == header_->notice_taken.load(std::memory_order_relaxed)) return {};
    char copy[sizeof header_->notice];
    std::memcpy(copy, header_->notice, sizeof copy);
    std::atomic_thread_fence(std::memory_order_acquire);
    if (header_->notice_sequence.load(std::memory_order_relaxed) != sequence) return {};
    header_->notice_taken.store(sequence, std::memory_order_release);
    copy[sizeof copy - 1u] = '\0';
    return copy;
}

namespace {
#ifdef _WIN32
std::wstring wide(const std::string &text) {
    std::wstring result(size_t(MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, result.data(), int(result.size()));
    if (!result.empty()) result.pop_back();
    return result;
}
#endif
}

std::string region_name(Role role, unsigned long process) {
#ifdef _WIN32
    const char *prefix = "Local\\OpenKai2-screen-";
#else
    const char *prefix = "/openkai2-screen-";
#endif
    return std::string(prefix) + (role == Role::story ? "story-" : "fights-") + std::to_string(process);
}

bool Region::create(const std::string &name) {
    close();
#ifdef _WIN32
    const auto bytes = uint64_t(region_bytes);
    auto *mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, DWORD(bytes >> 32), DWORD(bytes & 0xffffffffu),
                                       wide(name).c_str());
    if (!mapping) return false;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(mapping);
        return false;
    }
    auto *view = MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, region_bytes);
    if (!view) {
        CloseHandle(mapping);
        return false;
    }
    mapping_ = mapping;
    base_ = static_cast<uint8_t *>(view);
#else
    const int file = shm_open(name.c_str(), O_CREAT | O_EXCL | O_RDWR, 0600);
    if (file < 0) return false;
    if (ftruncate(file, off_t(region_bytes)) != 0) {
        ::close(file);
        shm_unlink(name.c_str());
        return false;
    }
    void *view = mmap(nullptr, region_bytes, PROT_READ | PROT_WRITE, MAP_SHARED, file, 0);
    ::close(file);
    if (view == MAP_FAILED) {
        shm_unlink(name.c_str());
        return false;
    }
    base_ = static_cast<uint8_t *>(view);
#endif
    name_ = name;
    owner_ = true;
    header_ = reinterpret_cast<Header *>(base_);
    header_->version.store(version, std::memory_order_relaxed);
    header_->magic.store(magic, std::memory_order_release);
    return true;
}

bool Region::open(const std::string &name) {
    close();
#ifdef _WIN32
    auto *mapping = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, wide(name).c_str());
    if (!mapping) return false;
    auto *view = MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, region_bytes);
    if (!view) {
        CloseHandle(mapping);
        return false;
    }
    mapping_ = mapping;
    base_ = static_cast<uint8_t *>(view);
#else
    const int file = shm_open(name.c_str(), O_RDWR, 0600);
    if (file < 0) return false;
    struct stat info {};
    if (fstat(file, &info) != 0 || size_t(info.st_size) < region_bytes) {
        ::close(file);
        return false;
    }
    void *view = mmap(nullptr, region_bytes, PROT_READ | PROT_WRITE, MAP_SHARED, file, 0);
    ::close(file);
    if (view == MAP_FAILED) return false;
    base_ = static_cast<uint8_t *>(view);
#endif
    header_ = reinterpret_cast<Header *>(base_);
    if (header_->magic.load(std::memory_order_acquire) != magic || header_->version.load(std::memory_order_relaxed) != version) {
        close();
        return false;
    }
    name_ = name;
    owner_ = false;
    return true;
}

void Region::close() {
    if (!base_) return;
#ifdef _WIN32
    UnmapViewOfFile(base_);
    if (mapping_) CloseHandle(static_cast<HANDLE>(mapping_));
    mapping_ = nullptr;
#else
    munmap(base_, region_bytes);
    if (owner_) shm_unlink(name_.c_str());
#endif
    base_ = nullptr;
    header_ = nullptr;
    owner_ = false;
    name_.clear();
}

void Region::publish(const uint8_t *rgba, uint32_t width, uint32_t height, bool widescreen) {
    if (!header_ || !rgba || !width || !height || width > max_width || height > max_height) return;
    const uint64_t next = header_->published.load(std::memory_order_relaxed) + 1u;
    const unsigned slot = unsigned(next & 1u);
    auto &place = header_->slots[slot];
    place.sequence.fetch_add(1u, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    place.width.store(width, std::memory_order_relaxed);
    place.height.store(height, std::memory_order_relaxed);
    std::memcpy(pixels(slot), rgba, size_t(width) * size_t(height) * 4u);
    place.sequence.fetch_add(1u, std::memory_order_release);
    header_->widescreen.store(widescreen ? 1u : 0u, std::memory_order_relaxed);
    header_->published.store(next, std::memory_order_release);
}

bool Region::take(std::vector<uint8_t> &out, uint32_t &width, uint32_t &height, uint64_t &shown) const {
    if (!header_) return false;
    const uint64_t published = header_->published.load(std::memory_order_acquire);
    if (!published || published == shown) return false;
    const unsigned slot = unsigned(published & 1u);
    const auto &place = header_->slots[slot];
    const uint64_t before = place.sequence.load(std::memory_order_acquire);
    if (before & 1u) return false;
    const uint32_t w = place.width.load(std::memory_order_relaxed), h = place.height.load(std::memory_order_relaxed);
    if (!w || !h || w > max_width || h > max_height) return false;
    out.resize(size_t(w) * size_t(h) * 4u);
    std::memcpy(out.data(), pixels(slot), out.size());
    std::atomic_thread_fence(std::memory_order_acquire);
    if (place.sequence.load(std::memory_order_relaxed) != before) return false;
    width = w;
    height = h;
    shown = published;
    return true;
}

void Region::set_serving(bool value) {
    if (header_) header_->serving.store(value ? 1u : 0u, std::memory_order_release);
}

bool Region::serving() const {
    return header_ && header_->serving.load(std::memory_order_acquire) != 0u;
}

void Region::set_wanted(bool value) {
    if (header_) header_->wanted.store(value ? 1u : 0u, std::memory_order_release);
}

bool Region::wanted() const {
    return header_ && header_->wanted.load(std::memory_order_acquire) != 0u;
}

bool Region::widescreen() const {
    return header_ && header_->widescreen.load(std::memory_order_relaxed) != 0u;
}

void Region::write_input(const std::array<std::array<uint8_t, packet_bytes>, 2> &packets) {
    if (!header_) return;
    header_->input_sequence.fetch_add(1u, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    std::memcpy(header_->input.data(), packets.data(), sizeof header_->input);
    header_->input_sequence.fetch_add(1u, std::memory_order_release);
}

bool Region::read_input(int port, uint8_t *packet) const {
    if (!header_ || !packet || port < 0 || port > 1) return false;
    for (unsigned attempt = 0; attempt < 4u; ++attempt) {
        const uint64_t before = header_->input_sequence.load(std::memory_order_acquire);
        if (!before || (before & 1u)) continue;
        std::array<uint8_t, packet_bytes> copy;
        std::memcpy(copy.data(), header_->input[size_t(port)].data(), packet_bytes);
        std::atomic_thread_fence(std::memory_order_acquire);
        if (header_->input_sequence.load(std::memory_order_relaxed) != before) continue;
        std::memcpy(packet, copy.data(), packet_bytes);
        return true;
    }
    return false;
}

}
