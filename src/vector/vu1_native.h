// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>
namespace openkai2 {
uint32_t vu1_native_handler_count() noexcept;
bool vu1_native_handler_matches(uint64_t pair) noexcept;
uint32_t vu1_native_pair(uint32_t index, uint64_t &pair) noexcept;
bool vu1_native_matches_interpreter(uint32_t index, uint32_t seed);
}
