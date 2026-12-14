// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>

namespace openkai2 {
inline std::atomic<uint16_t> primary_pad_buttons{};
struct HostPadStats { uint64_t polls=0,reads=0;uint16_t pressed=0,delivered=0; };
class LatchedPadState {
public:
    using Packet=std::array<uint8_t,32>;
    static Packet neutral() {
        Packet value{};value[0]=1;value[1]=0x73;
        value[2]=value[3]=255;
        value[4]=value[5]=value[6]=value[7]=128;
        return value;
    }
    void reset() {
        std::lock_guard<std::mutex> lock(mutex_);
        current_=neutral();pending_=0;released_=0;repressed_=0;delivered_=0;stats_={};
    }
    void publish(const Packet& value) {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto pressed=uint16_t(buttons(current_)&~buttons(value));
        released_|=uint16_t(~buttons(current_)&buttons(value));
        repressed_|=uint16_t(pressed&released_&delivered_);
        pending_|=pressed;++stats_.polls;stats_.pressed|=pressed;
        current_=value;
    }
    Packet consume() {
        std::lock_guard<std::mutex> lock(mutex_);
        Packet result=current_;
        const auto down=uint16_t((~buttons(result)|pending_)&~repressed_);
        const auto held=uint16_t(~down);
        result[2]=uint8_t(held);result[3]=uint8_t(held>>8);
        pending_=repressed_;repressed_=0;released_=0;delivered_=down;
        ++stats_.reads;stats_.delivered|=down;
        return result;
    }
    HostPadStats stats() { std::lock_guard<std::mutex> lock(mutex_);return stats_; }
private:
    static uint16_t buttons(const Packet& value) {
        return uint16_t(value[2])|(uint16_t(value[3])<<8);
    }
    std::mutex mutex_;
    Packet current_=neutral();
    uint16_t pending_=0,released_=0,repressed_=0,delivered_=0;
    HostPadStats stats_{};
};
using PadSource=bool(*)(int port,LatchedPadState::Packet& packet);
void set_pad_source(PadSource source);
LatchedPadState::Packet consume_host_input(int port);
void reset_host_input();
void poll_host_input();
void publish_host_input(int,const LatchedPadState::Packet&);
HostPadStats host_input_stats(int);
void verify_guest_input();
void verify_host_input();
void observe_pad_packet(int port,const uint8_t* packet);
}
