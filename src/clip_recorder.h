// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>
#include <functional>
#include <string>

namespace openkai2::clip {
void request();
void frame(uint64_t tick, const std::function<void(std::string)> &told);
bool recording();
}
