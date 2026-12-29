// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace openkai2::fight_screen {

inline constexpr uint32_t magic = 0x4b4f5346u, version = 1u;
inline constexpr uint32_t max_width = 2560u, max_height = 2048u;
inline constexpr size_t slot_bytes = size_t(max_width) * size_t(max_height) * 4u, header_bytes = 4096u;
inline constexpr size_t region_bytes = header_bytes + 2u * slot_bytes;
inline constexpr size_t packet_bytes = 32u;

enum class Role : unsigned { story = 0, fights = 1 };
enum class Frame { off, fresh, same, black };

struct Slot {
    std::atomic<uint64_t> sequence;
    std::atomic<uint32_t> width, height;
};

struct Header {
    std::atomic<uint32_t> magic, version;
    std::atomic<uint32_t> serving, widescreen, wanted;
    std::atomic<uint64_t> published;
    Slot slots[2];
    std::atomic<uint64_t> input_sequence;
    std::array<std::array<uint8_t, packet_bytes>, 2> input;
    std::atomic<uint32_t> pressed, held;
    std::atomic<uint64_t> notice_sequence, notice_taken;
    char notice[240];
};
static_assert(sizeof(Header) <= header_bytes, "fight screen header too large");

class Region {
  public:
    Region() = default;
    ~Region() { close(); }
    Region(const Region &) = delete;
    Region &operator=(const Region &) = delete;
    bool create(const std::string &name);
    bool open(const std::string &name);
    void close();
    bool valid() const { return header_ != nullptr; }
    const std::string &name() const { return name_; }

    void publish(const uint8_t *rgba, uint32_t width, uint32_t height, bool widescreen);
    bool take(std::vector<uint8_t> &pixels, uint32_t &width, uint32_t &height, uint64_t &shown) const;
    void set_serving(bool serving);
    bool serving() const;
    void set_wanted(bool wanted);
    bool wanted() const;
    bool widescreen() const;
    void write_input(const std::array<std::array<uint8_t, packet_bytes>, 2> &packets);
    bool read_input(int port, uint8_t *packet) const;
    void add_keys(uint32_t pressed, uint32_t held);
    uint32_t take_pressed();
    uint32_t held() const;
    void post_notice(const std::string &text);
    std::string take_notice();

  private:
    uint8_t *pixels(unsigned slot) const { return base_ + header_bytes + size_t(slot) * slot_bytes; }
    std::string name_;
    uint8_t *base_ = nullptr;
    Header *header_ = nullptr;
    bool owner_ = false;
#ifdef _WIN32
    void *mapping_ = nullptr;
#endif
};

std::string region_name(Role role, unsigned long process);

unsigned long current_process();
bool host_start();
bool host_active();
std::string host_argument(Role role);
void host_frame(bool wanted);
bool host_showing();
uint64_t host_frames();
Frame host_take(std::vector<uint8_t> &pixels, uint32_t &width, uint32_t &height);
std::string host_take_notice();
void host_stop();

bool guest_open(const std::string &name);
bool guest_active();
void guest_serving(bool serving);
void guest_publish(const uint8_t *rgba, uint32_t width, uint32_t height);
bool guest_input(int port, uint8_t *packet);
void guest_poll_keys();
void guest_notice(const std::string &text);
bool key_pressed(int key);
bool key_down(int key);

}
