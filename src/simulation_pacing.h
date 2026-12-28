// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>

namespace openkai2 {
struct FieldLateness {
    std::atomic<uint64_t> fields{0}, late{0}, longest{0};
};
inline FieldLateness field_lateness;
inline std::atomic<uint64_t> pacing_oversleep{0};
inline std::atomic<bool> replay_turbo{false};
inline std::atomic<unsigned> slow_motion{1};
inline std::atomic<uint64_t> replay_skipped_packets{0};
inline std::atomic<bool> runahead_drawing{false};
inline std::atomic<int64_t> restore_rebase_ns{0};
inline const bool benchmark_without_drawing = [] {
    const char *value = std::getenv("OPENKAI2_BENCH_NO_DRAW");
    return value && *value == '1';
}();
inline bool skip_replay_drawing() noexcept {
    return benchmark_without_drawing ||
           (replay_turbo.load(std::memory_order_relaxed) && !runahead_drawing.load(std::memory_order_relaxed));
}
inline void record_field_lateness(std::chrono::steady_clock::duration behind) noexcept {
    const auto us = behind.count() > 0 ? uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(behind).count()) : 0u;
    field_lateness.fields.fetch_add(1u, std::memory_order_relaxed);
    if (us > 4000u)
        field_lateness.late.fetch_add(1u, std::memory_order_relaxed);
    for (auto seen = field_lateness.longest.load(std::memory_order_relaxed);
         us > seen && !field_lateness.longest.compare_exchange_weak(seen, us, std::memory_order_relaxed);) {
    }
}
inline std::chrono::steady_clock::time_point
field_pacing_anchor(std::chrono::steady_clock::time_point scheduled,
                    std::chrono::steady_clock::time_point now) noexcept {
    constexpr auto period = std::chrono::microseconds(16667);
    if (replay_turbo.load(std::memory_order_relaxed))
        return now;
    record_field_lateness(now - scheduled);
    const auto anchor = now - scheduled > period ? now : scheduled;
    const unsigned slow = slow_motion.load(std::memory_order_relaxed);
    return slow > 1u ? anchor + period * (slow - 1u) : anchor;
}
}
