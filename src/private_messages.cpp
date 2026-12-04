// SPDX-License-Identifier: GPL-3.0-only
#include "private_messages.h"
#include "online.h"
#include "../third_party/monocypher/monocypher.h"
#include <algorithm>

namespace openkai2::online {
namespace {
constexpr size_t public_bytes = 32, nonce_bytes = 24, mac_bytes = 16;
constexpr size_t overhead = public_bytes + nonce_bytes + mac_bytes;

MessageKey secret_key(const crypto::Seed &seed) {
    constexpr char label[] = "OpenKai2 X25519 messaging identity v1";
    MessageKey secret;
    crypto_blake2b_keyed(secret.data(), secret.size(), seed.data(), seed.size(),
                        reinterpret_cast<const uint8_t *>(label), sizeof(label) - 1);
    return secret;
}

bool derive_key(MessageKey &key, const MessageKey &secret, const uint8_t *peer,
                const uint8_t *sender_public, const uint8_t *recipient_public) {
    MessageKey shared;
    crypto_x25519(shared.data(), secret.data(), peer);
    const MessageKey zero{};
    const bool valid = crypto_verify32(shared.data(), zero.data()) != 0;
    if (valid) {
        std::array<uint8_t, 64> participants;
        std::copy_n(sender_public, public_bytes, participants.data());
        std::copy_n(recipient_public, public_bytes, participants.data() + public_bytes);
        crypto_blake2b_keyed(key.data(), key.size(), shared.data(), shared.size(), participants.data(), participants.size());
    }
    crypto_wipe(shared.data(), shared.size());
    return valid;
}
}

bool valid_message(const std::string &text) {
    if (text.empty() || text.size() > message_limit || text.find_first_not_of(" \t\r\n") == std::string::npos)
        return false;
    for (size_t i = 0; i < text.size();) {
        const auto first = uint8_t(text[i++]);
        if (first < 0x80) {
            if (first < 0x20 || first == 0x7f) return false;
            continue;
        }
        const size_t extra = first < 0xe0 ? 1 : first < 0xf0 ? 2 : 3;
        if (first < 0xc2 || first > 0xf4 || text.size() - i < extra) return false;
        const auto next = uint8_t(text[i]);
        if ((first == 0xe0 && next < 0xa0) || (first == 0xed && next >= 0xa0) ||
            (first == 0xf0 && next < 0x90) || (first == 0xf4 && next >= 0x90)) return false;
        for (size_t j = 0; j < extra; ++j)
            if ((uint8_t(text[i++]) & 0xc0) != 0x80) return false;
    }
    return true;
}

MessageKey message_public_key(const crypto::Seed &seed) {
    auto secret = secret_key(seed);
    MessageKey key;
    crypto_x25519_public_key(key.data(), secret.data());
    crypto_wipe(secret.data(), secret.size());
    return key;
}

std::string seal_message(const std::string &text, const MessageKey &recipient, const std::string &context) {
    if (!valid_message(text)) return {};
    auto ephemeral = new_seed();
    std::string sealed(overhead + text.size(), '\0');
    auto *bytes = reinterpret_cast<uint8_t *>(sealed.data());
    crypto_x25519_public_key(bytes, ephemeral.data());
    MessageKey key;
    const auto valid = derive_key(key, ephemeral, recipient.data(), bytes, recipient.data());
    crypto_wipe(ephemeral.data(), ephemeral.size());
    if (!valid) return {};
    const auto random = new_seed();
    std::copy_n(random.data(), nonce_bytes, bytes + public_bytes);
    crypto_aead_lock(bytes + overhead, bytes + public_bytes + nonce_bytes, key.data(), bytes + public_bytes,
                     reinterpret_cast<const uint8_t *>(context.data()), context.size(),
                     reinterpret_cast<const uint8_t *>(text.data()), text.size());
    crypto_wipe(key.data(), key.size());
    return to_base64(sealed);
}

std::optional<std::string> open_message(const std::string &sealed, const crypto::Seed &seed, const std::string &context) {
    if (sealed.size() > ((overhead + message_limit + 2) / 3) * 4) return {};
    const auto raw = from_base64(sealed);
    if (!raw || raw->size() <= overhead || raw->size() > overhead + message_limit) return {};
    const auto *bytes = reinterpret_cast<const uint8_t *>(raw->data());
    const auto recipient = message_public_key(seed);
    auto secret = secret_key(seed);
    MessageKey key;
    const auto valid = derive_key(key, secret, bytes, bytes, recipient.data());
    crypto_wipe(secret.data(), secret.size());
    if (!valid) return {};
    std::string text(raw->size() - overhead, '\0');
    const auto result = crypto_aead_unlock(reinterpret_cast<uint8_t *>(text.data()), bytes + public_bytes + nonce_bytes,
                                          key.data(), bytes + public_bytes,
                                          reinterpret_cast<const uint8_t *>(context.data()), context.size(), bytes + overhead, text.size());
    crypto_wipe(key.data(), key.size());
    if (result || !valid_message(text)) return {};
    return text;
}
}
