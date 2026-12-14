// SPDX-License-Identifier: GPL-3.0-only
#include "vector/vu1_native.h"
#include <cstdint>
#include <iostream>

int main() {
    const uint32_t count = openkai2::vu1_native_handler_count();
    uint32_t failures = 0;
    for (uint32_t index = 0; index < count; ++index) {
        uint64_t pair = 0;
        if (!openkai2::vu1_native_pair(index, pair) || !openkai2::vu1_native_handler_matches(pair)) {
            std::cerr << "handler " << index << " is not found by its instruction pair\n";
            ++failures;
            continue;
        }
        for (uint32_t seed = 1; seed <= 3; ++seed) {
            if (!openkai2::vu1_native_matches_interpreter(index, seed)) {
                std::cerr << "handler " << index << " pair 0x" << std::hex << pair << std::dec << " seed "
                          << seed << " differs from the interpreter\n";
                ++failures;
                break;
            }
        }
    }
    std::cout << "VU1 native handlers checked: " << count << ", failures: " << failures << '\n';
    return failures == 0 ? 0 : 1;
}
