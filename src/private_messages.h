// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "ed25519.h"
#include <optional>
#include <string>

namespace openkai2::online {
inline constexpr size_t message_limit = 480;
using MessageKey = std::array<uint8_t, 32>;

bool valid_message(const std::string &text);
MessageKey message_public_key(const crypto::Seed &seed);
std::string seal_message(const std::string &text, const MessageKey &recipient, const std::string &context);
std::optional<std::string> open_message(const std::string &sealed, const crypto::Seed &seed, const std::string &context);
}
