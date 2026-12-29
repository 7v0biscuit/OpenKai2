// SPDX-License-Identifier: GPL-3.0-only
#include "online.h"
#include "dev_identity.h"
#include "profile_choices.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <ctime>
#include <random>
#include <thread>

namespace openkai2::online {
namespace {
std::string clean(std::string text, size_t limit) {
    for (char &c : text)
        if (c == '\t' || c == '\n' || c == '\r' || static_cast<unsigned char>(c) < 0x20)
            c = ' ';
    if (text.size() > limit) {
        text.resize(limit);
        while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xc0) == 0x80)
            text.pop_back();
        if (!text.empty() && static_cast<unsigned char>(text.back()) >= 0xc0)
            text.pop_back();
    }
    return text;
}

std::vector<std::string> fields(const std::string &payload) {
    std::vector<std::string> out;
    size_t start = 0;
    for (;;) {
        const auto tab = payload.find('\t', start);
        out.push_back(payload.substr(start, tab == std::string::npos ? std::string::npos : tab - start));
        if (tab == std::string::npos)
            return out;
        start = tab + 1;
    }
}

std::string developer_proof(const std::string &name, const std::string &context) {
    return identity::tag_proof(name, context);
}

std::string developer_only_proof(const std::string &name, const std::string &context) {
    if (identity::claimed_tag(name) != identity::Tag::developer)
        return {};
    const auto seed = identity::developer_seed();
    if (!seed)
        return {};
    const auto signature = identity::sign_claim(*seed, name, context);
    return crypto::to_hex(signature.data(), signature.size());
}

std::string own_name(const std::string &name) { return identity::held_name(name); }

std::string signed_by(const Profile &profile, const std::string &message) {
    const auto signature =
        crypto::sign(profile.seed, reinterpret_cast<const uint8_t *>(message.data()), message.size());
    return crypto::to_hex(signature.data(), signature.size());
}

bool signed_ok(const std::string &id, const std::string &message, const std::string &hex) {
    crypto::PublicKey key{};
    crypto::Signature signature{};
    return id.size() == 64 && crypto::from_hex(id, key.data(), key.size()) &&
           crypto::from_hex(hex, signature.data(), signature.size()) &&
           crypto::verify(key, reinterpret_cast<const uint8_t *>(message.data()), message.size(), signature);
}

unsigned port_number(const std::string &text) {
    if (text.empty() || text.size() > 5 || text.find_first_not_of("0123456789") != std::string::npos)
        return 0;
    const unsigned long value = std::strtoul(text.c_str(), nullptr, 10);
    return value <= 65535 ? unsigned(value) : 0;
}

const char *kind_name(FriendKind kind) {
    return kind == FriendKind::accept ? "accept" : kind == FriendKind::remove ? "remove" : "request";
}
}

bool valid_id(const std::string &id) {
    if (id.size() < 16 || id.size() > 64)
        return false;
    for (char c : id)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
            return false;
    return true;
}

crypto::Seed new_seed() {
    std::random_device device;
    crypto::Seed seed{};
    for (auto &byte : seed)
        byte = uint8_t(device());
    return seed;
}

Profile make_profile(const crypto::Seed &seed, const std::string &name) {
    Profile profile;
    profile.seed = seed;
    const auto key = crypto::public_key(seed);
    profile.id = crypto::to_hex(key.data(), key.size());
    profile.name = own_name(name);
    return profile;
}

std::string new_id() { return identity::random_nonce(); }

std::string format_room(const Room &room) {
    const std::string name = own_name(room.host);
    const std::string context = "room:" + room.id + ":" + room.address + ":" + std::to_string(room.port);
    return "1\t" + clean(room.name, 40) + '\t' + clean(name, 24) + '\t' + (room.locked ? "1" : "0") + '\t' +
           clean(room.address, 64) + '\t' + std::to_string(room.port) + '\t' + clean(room.version, 24) + '\t' +
           developer_proof(name, context) + (room.playing ? "\t1" : "");
}

std::optional<Room> parse_room(const std::string &id, const std::string &payload) {
    const auto f = fields(payload);
    if (!valid_id(id) || (f.size() != 8 && f.size() != 9) || f[0] != "1")
        return std::nullopt;
    Room room;
    room.id = id;
    room.playing = f.size() == 9 && f[8] == "1";
    room.name = clean(f[1], 40);
    room.address = clean(f[4], 64);
    room.port = uint16_t(port_number(f[5]));
    room.version = clean(f[6], 24);
    room.locked = f[3] == "1";
    room.host = identity::verified_name(clean(f[2], 24),
                                        "room:" + room.id + ":" + room.address + ":" + std::to_string(room.port), f[7]);
    if (room.host.empty() || room.address.empty() || !room.port)
        return std::nullopt;
    return room;
}

std::string format_player(const Profile &profile, const Player &player) {
    const std::string name = clean(own_name(player.name), 24), status = clean(player.status, 24),
                      version = clean(player.version, 24);
    const std::string body = name + '\t' + status + '\t' + version;
    return "2\t" + body + '\t' + developer_proof(name, "player:" + profile.id) + '\t' +
           signed_by(profile, "presence\t" + body);
}

std::optional<Player> parse_player(const std::string &id, const std::string &payload) {
    const auto f = fields(payload);
    if (!valid_id(id) || f.size() != 6 || f[0] != "2")
        return std::nullopt;
    if (!signed_ok(id, "presence\t" + f[1] + '\t' + f[2] + '\t' + f[3], f[5]))
        return std::nullopt;
    Player player;
    player.id = id;
    player.name = identity::verified_name(clean(f[1], 24), "player:" + id, f[4]);
    player.status = clean(f[2], 24);
    player.version = clean(f[3], 24);
    if (player.name.empty())
        return std::nullopt;
    return player;
}

std::string to_base64(const std::string &bytes) {
    static constexpr char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((bytes.size() + 2) / 3 * 4);
    for (size_t i = 0; i < bytes.size(); i += 3) {
        const uint32_t a = uint8_t(bytes[i]), b = i + 1 < bytes.size() ? uint8_t(bytes[i + 1]) : 0u,
                       c = i + 2 < bytes.size() ? uint8_t(bytes[i + 2]) : 0u, v = (a << 16u) | (b << 8u) | c;
        out.push_back(digits[(v >> 18u) & 63u]);
        out.push_back(digits[(v >> 12u) & 63u]);
        out.push_back(i + 1 < bytes.size() ? digits[(v >> 6u) & 63u] : '=');
        out.push_back(i + 2 < bytes.size() ? digits[v & 63u] : '=');
    }
    return out;
}

std::optional<std::string> from_base64(const std::string &text) {
    if (text.size() % 4u)
        return std::nullopt;
    const auto value = [](char c) -> int {
        if (c >= 'A' && c <= 'Z')
            return c - 'A';
        if (c >= 'a' && c <= 'z')
            return c - 'a' + 26;
        if (c >= '0' && c <= '9')
            return c - '0' + 52;
        return c == '+' ? 62 : c == '/' ? 63 : -1;
    };
    std::string out;
    out.reserve(text.size() / 4u * 3u);
    for (size_t i = 0; i < text.size(); i += 4) {
        const bool last = i + 4 == text.size();
        const int pad = last ? (text[i + 3] == '=') + (text[i + 2] == '=') : 0;
        if (pad == 1 && text[i + 2] == '=')
            return std::nullopt;
        uint32_t v = 0;
        for (int k = 0; k < 4; ++k) {
            const int d = k >= 4 - pad ? 0 : value(text[i + size_t(k)]);
            if (d < 0)
                return std::nullopt;
            v = (v << 6u) | uint32_t(d);
        }
        out.push_back(char(v >> 16u));
        if (pad < 2)
            out.push_back(char((v >> 8u) & 255u));
        if (pad < 1)
            out.push_back(char(v & 255u));
    }
    return out;
}

namespace {
std::string hex_text(uint64_t value) {
    static constexpr char hex[] = "0123456789abcdef";
    std::string out;
    do {
        out.insert(out.begin(), hex[value & 15u]);
        value >>= 4u;
    } while (value);
    return out;
}

std::string color_text(uint32_t color) {
    if (!(color >> 24u))
        return {};
    static constexpr char hex[] = "0123456789abcdef";
    std::string out(6, '0');
    for (int i = 0; i < 6; ++i)
        out[size_t(i)] = hex[(color >> (20 - 4 * i)) & 15u];
    return out;
}

bool picture_bytes(const std::string &bytes) {
    if (bytes.empty())
        return true;
    if (bytes.size() > card_picture_limit || bytes.size() < 8)
        return false;
    const auto byte = [&](size_t i) { return uint8_t(bytes[i]); };
    return (byte(0) == 0xff && byte(1) == 0xd8) || (byte(0) == 0x89 && bytes.compare(1, 3, "PNG") == 0);
}
}

std::string format_card(const Profile &profile, const Card &card) {
    const std::string body = std::to_string(card.accent % 64u) + '\t' + color_text(card.name_color) + '\t' +
                             clean(card.initials, 8) + '\t' + clean(card.tagline, 192) + '\t' +
                             std::to_string(card.fighter % 64u) + '\t' + std::to_string(card.region % 64u) + '\t' +
                             std::to_string(card.playstyle % 64u) + '\t' + std::to_string(card.matches % 10000000u) + '\t' +
                             std::to_string(std::clamp<int64_t>(card.since, 0, 9999999999)) + '\t' + clean(card.about, 480) + '\t' +
                             (picture_bytes(card.picture) ? to_base64(card.picture) : std::string()) + '\t' +
                             std::to_string((card.frame<frame_count ? card.frame%public_frame_count : 0u) +
                                 (card.backdrop % 16u) * 16u + (card.title % 64u) * 256u +
                                 (frame_role(card.frame) ? 16384u : 0u)) + '\t' +
                             hex_text(card.achievements) + '\t' + hex_text((card.frame_color % 16u) + (card.featured % 64u) * 16u +
                                 (card.name_effect<=name_effect_count ? card.name_effect*1024u : 0u)) + '\t' +
                             hex_text((card.shelf[0] % 64u) + (card.shelf[1] % 64u) * 64u + (card.seal % 16u) * 4096u);
    return "5\t" + body + '\t' + signed_by(profile, "card5\t" + body);
}

std::optional<Card> parse_card(const std::string &id, const std::string &payload) {
    const auto f = fields(payload);
    const auto digits = [](const std::string &text, int base, size_t limit) {
        return !text.empty() && text.size() <= limit && std::all_of(text.begin(), text.end(), [&](unsigned char c) {
            return base == 10 ? std::isdigit(c) != 0 : std::isxdigit(c) != 0;
        });
    };
    const bool fifth = f.size() == 17 && f[0] == "5";
    const bool fourth = fifth || (f.size() == 16 && f[0] == "4");
    const bool third = fourth || (f.size() == 15 && f[0] == "3");
    if (!valid_id(id) || !(third || (f.size() == 13 && f[0] == "2")) || !digits(f[1], 10, 2) ||
        (third && (!digits(f[12], 10, 5) || !digits(f[13], 16, fourth ? 16 : 8))) || (fourth && !digits(f[14], 16, 4)) || (fifth && !digits(f[15], 16, 4)) || (!f[2].empty() && !digits(f[2], 16, 6)) ||
        (!f[2].empty() && f[2].size() != 6) || f[3].size() > 8 || f[4].size() > 192 || !digits(f[5], 10, 2) ||
        !digits(f[6], 10, 2) || !digits(f[7], 10, 2) || !digits(f[8], 10, 7) || !digits(f[9], 10, 10) ||
        f[10].size() > 480 || f[11].size() > (card_picture_limit + 2) / 3 * 4)
        return std::nullopt;
    std::string body;
    const size_t last = fifth ? 16 : fourth ? 15 : third ? 14 : 12;
    for (size_t i = 1; i < last; ++i)
        body += (i > 1 ? "\t" : "") + f[i];
    if (!signed_ok(id, std::string(fifth ? "card5\t" : fourth ? "card4\t" : third ? "card3\t" : "card\t") + body, f[last]))
        return std::nullopt;
    Card card;
    if (third) {
        const unsigned look = unsigned(std::stoul(f[12]));
        card.frame = look % public_frame_count;
        // Format 5 leaves bit 14 free. Legacy clients keep the same public frame fallback.
        if (fifth && (look & 16384u) && card.frame+public_frame_count<frame_count)
            card.frame+=public_frame_count;
        card.backdrop = (look / 16u) % 16u;
        card.title = (look / 256u) % 64u;
        card.achievements = uint64_t(std::stoull(f[13], nullptr, 16));
    }
    if (fourth) {
        const unsigned extra = unsigned(std::stoul(f[14], nullptr, 16));
        card.frame_color = extra % 16u;
        card.featured = (extra / 16u) % 64u;
        card.name_effect = extra/1024u<=name_effect_count ? extra/1024u : 0u;
    }
    if (fifth) {
        const unsigned shelf = unsigned(std::stoul(f[15], nullptr, 16));
        card.shelf = {shelf % 64u, (shelf / 64u) % 64u};
        card.seal = (shelf / 4096u) % 16u;
    }
    card.accent = unsigned(std::stoul(f[1])) % 64u;
    card.name_color = f[2].empty() ? 0u : 0x1000000u | uint32_t(std::stoul(f[2], nullptr, 16));
    card.initials = clean(f[3], 8);
    card.tagline = clean(f[4], 192);
    card.fighter = unsigned(std::stoul(f[5])) % 64u;
    card.region = unsigned(std::stoul(f[6])) % 64u;
    card.playstyle = unsigned(std::stoul(f[7])) % 64u;
    card.matches = uint32_t(std::stoul(f[8]));
    card.since = int64_t(std::stoll(f[9]));
    card.about = clean(f[10], 480);
    if (!f[11].empty()) {
        auto picture = from_base64(f[11]);
        if (!picture || !picture_bytes(*picture))
            return std::nullopt;
        card.picture = std::move(*picture);
    }
    return card;
}

const std::vector<unsigned> &own_effects(identity::Tag tag) {
    static const std::vector<unsigned> developer{1,2,3,4,5,15,16,17,27,31,32,33,34,35,36,43,44,45,50,51};
    static const std::vector<unsigned> twitch{6,7,8,18,19,20,28,37,38,52,53};
    static const std::vector<unsigned> youtube{9,10,11,21,22,23,29,39,40,54,55};
    static const std::vector<unsigned> tob{12,13,14,24,25,26,30,41,42,56,57};
    static const std::vector<unsigned> kick{46,47,48,49};
    static const std::vector<unsigned> none;
    switch (tag) {
    case identity::Tag::developer: return developer;
    case identity::Tag::twitch: return twitch;
    case identity::Tag::youtube: return youtube;
    case identity::Tag::tob: return tob;
    case identity::Tag::kick: return kick;
    }
    return none;
}

std::vector<unsigned> tag_effects(identity::Tag tag) {
    auto effects = own_effects(tag);
    if (tag == identity::Tag::developer)
        for (const auto other : identity::all_tags)
            if (other != tag)
                for (const auto effect : own_effects(other))
                    effects.push_back(effect);
    return effects;
}

bool tag_allows(identity::Tag tag, unsigned effect) {
    if (tag==identity::Tag::developer)
        return effect && effect<=name_effect_count;
    const auto& effects=own_effects(tag);
    return std::find(effects.begin(),effects.end(),effect)!=effects.end();
}

std::optional<identity::Tag> effect_tag(unsigned effect) {
    for (const auto tag : identity::all_tags) {
        const auto& effects = own_effects(tag);
        if (std::find(effects.begin(), effects.end(), effect) != effects.end())
            return tag;
    }
    return std::nullopt;
}

bool can_use_flair(const Profile &profile) {
    const auto tag = identity::claimed_tag(profile.name);
    return tag && identity::tag_seed(*tag).has_value();
}

bool valid_channel_link(const std::string &link) {
    static const char *const allowed[] = {"https://www.twitch.tv/", "https://twitch.tv/", "https://www.youtube.com/",
                                          "https://youtube.com/", "https://youtu.be/", "https://kick.com/"};
    if (link.size() > 120)
        return false;
    bool prefixed = false;
    for (const char *prefix : allowed) {
        const size_t length = std::char_traits<char>::length(prefix);
        if (link.size() > length && link.compare(0, length, prefix) == 0)
            prefixed = true;
    }
    return prefixed && std::all_of(link.begin(), link.end(), [](unsigned char c) {
               return std::isalnum(c) || c == '/' || c == '.' || c == ':' || c == '_' || c == '-' || c == '@' || c == '?' || c == '=';
           });
}

std::string format_perks(const Profile &profile, const std::string &link) {
    if (!valid_channel_link(link) || !can_use_flair(profile))
        return {};
    const std::string name = clean(profile.name, 24), proof = identity::tag_proof(name, "perks:" + profile.id + ":" + link);
    return proof.empty() ? std::string() : "1\t" + name + '\t' + link + '\t' + proof;
}

std::optional<std::string> parse_perks(const std::string &id, const std::string &payload) {
    const auto f = fields(payload);
    if (!valid_id(id) || f.size() != 4 || f[0] != "1" || f[1].size() > 24 || !valid_channel_link(f[2]))
        return std::nullopt;
    const auto tag = identity::claimed_tag(f[1]);
    crypto::Signature signature{};
    if (!tag || f[3].size() != signature.size() * 2 || !crypto::from_hex(f[3], signature.data(), signature.size()) ||
        !identity::verify_tag_claim(*tag, f[1], "perks:" + id + ":" + f[2], signature))
        return std::nullopt;
    return f[2];
}

std::string format_flair(const Profile &profile, unsigned effect) {
    if (effect > name_effect_count || !can_use_flair(profile) || (effect && !tag_allows(*identity::claimed_tag(profile.name), effect)))
        return {};
    const std::string name = clean(profile.name, 24), proof = identity::tag_proof(name, "flair:" + profile.id + ":" + std::to_string(effect));
    if (proof.empty())
        return {};
    return "1\t" + std::to_string(effect) + '\t' + name + '\t' + proof;
}

std::optional<unsigned> parse_flair(const std::string &id, const std::string &payload) {
    const auto f = fields(payload);
    if (!valid_id(id) || f.size() != 4 || f[0] != "1" || f[1].empty() || f[1].size() > 2 || (f[1][0] == '0' && f[1] != "0") ||
        !std::all_of(f[1].begin(), f[1].end(), [](unsigned char c) { return std::isdigit(c) != 0; }) || f[2].size() > 24)
        return std::nullopt;
    const unsigned effect = unsigned(std::stoul(f[1]));
    const auto tag = identity::claimed_tag(f[2]);
    if (effect > name_effect_count || !tag || (effect && !tag_allows(*tag, effect)))
        return std::nullopt;
    crypto::Signature signature{};
    if (f[3].size() != signature.size() * 2 || !crypto::from_hex(f[3], signature.data(), signature.size()) ||
        !identity::verify_tag_claim(*tag, f[2], "flair:" + id + ":" + f[1], signature))
        return std::nullopt;
    return effect;
}

std::string format_invite(const Profile &profile, const Invite &invite, const std::string &target) {
    const std::string name = clean(own_name(invite.from_name), 24);
    const std::string body = target + '\t' + invite.room_id + '\t' + invite.nonce + '\t' + clean(invite.token, 64);
    return "2\t" + profile.id + '\t' + name + '\t' + invite.room_id + '\t' + invite.nonce + '\t' +
           clean(invite.token, 64) + '\t' +
           developer_proof(name, "invite:" + target + ":" + invite.room_id + ":" + invite.nonce) + '\t' +
           signed_by(profile, "invite\t" + name + '\t' + body);
}

std::optional<Invite> parse_invite(const std::string &target, const std::string &payload) {
    const auto f = fields(payload);
    if (f.size() != 8 || f[0] != "2" || !valid_id(f[1]) || !valid_id(f[3]) || !valid_id(f[4]))
        return std::nullopt;
    if (!signed_ok(f[1], "invite\t" + f[2] + '\t' + target + '\t' + f[3] + '\t' + f[4] + '\t' + f[5], f[7]))
        return std::nullopt;
    Invite invite;
    invite.from_id = f[1];
    invite.room_id = f[3];
    invite.nonce = f[4];
    invite.token = clean(f[5], 64);
    invite.from_name =
        identity::verified_name(clean(f[2], 24), "invite:" + target + ":" + invite.room_id + ":" + invite.nonce, f[6]);
    return invite;
}

std::string format_friend(const Profile &profile, const FriendMessage &message, const std::string &target) {
    const std::string name = clean(own_name(message.from_name), 24);
    const std::string kind = kind_name(message.kind);
    return "1\t" + kind + '\t' + name + '\t' + message.nonce + '\t' +
           developer_proof(name, "friend:" + target + ":" + message.nonce) + '\t' +
           signed_by(profile, "friend\t" + kind + '\t' + name + '\t' + target + '\t' + message.nonce);
}

std::optional<FriendMessage> parse_friend(const std::string &target, const std::string &from, const std::string &payload) {
    const auto f = fields(payload);
    if (!valid_id(from) || from.size() != 64 || f.size() != 6 || f[0] != "1" || !valid_id(f[3]))
        return std::nullopt;
    if (!signed_ok(from, "friend\t" + f[1] + '\t' + f[2] + '\t' + target + '\t' + f[3], f[5]))
        return std::nullopt;
    FriendMessage message;
    message.from_id = from;
    message.nonce = f[3];
    message.from_name = identity::verified_name(clean(f[2], 24), "friend:" + target + ":" + f[3], f[4]);
    if (f[1] == "request")
        message.kind = FriendKind::request;
    else if (f[1] == "accept")
        message.kind = FriendKind::accept;
    else if (f[1] == "remove")
        message.kind = FriendKind::remove;
    else
        return std::nullopt;
    return message;
}

static NameState reserved_name_state(const std::string &name) {
    const auto tag = identity::claimed_tag(name);
    return tag && identity::tag_seed(*tag) ? NameState::mine : NameState::taken;
}

std::string name_key(const std::string &name) {
    const std::string plain = identity::claimed_tag(name) ? identity::without_tags(name) : name;
    std::string key;
    for (unsigned char c : plain) {
        if (c >= 'A' && c <= 'Z')
            key.push_back(char(c + 32));
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c >= 0x80)
            key.push_back(char(c));
    }
    return key;
}

std::string name_topic(const std::string &name) {
    const std::string key = name_key(name);
    if (key.empty())
        return {};
    const auto digest = crypto::sha512(reinterpret_cast<const uint8_t *>(key.data()), key.size());
    return crypto::to_hex(digest.data(), 16);
}

std::string format_name_claim(const crypto::Seed &seed, const std::string &owner, const std::string &name) {
    const std::string clean_name = clean(name, 24);
    const std::string message = "name\t" + owner + '\t' + name_key(clean_name);
    const auto signature =
        crypto::sign(seed, reinterpret_cast<const uint8_t *>(message.data()), message.size());
    return "1\t" + owner + '\t' + clean_name + '\t' + crypto::to_hex(signature.data(), signature.size());
}

std::optional<std::pair<std::string, std::string>> parse_name_claim(const std::string &topic_hash, const std::string &payload) {
    const auto f = fields(payload);
    if (f.size() != 4 || f[0] != "1" || !valid_id(f[1]) || f[1].size() != 64 || name_topic(f[2]) != topic_hash)
        return std::nullopt;
    if (!signed_ok(f[1], "name\t" + f[1] + '\t' + name_key(f[2]), f[3]))
        return std::nullopt;
    return std::make_pair(f[1], f[2]);
}

std::string sign_role(const crypto::Seed& developer,const std::string& id,
                      std::optional<identity::Tag> role,uint64_t revision) {
    if (id.size()!=64 || !valid_id(id) || (role && (*role==identity::Tag::developer || *role>identity::Tag::kick)) || !revision) return {};
    const auto body=std::to_string(revision)+'\t'+(role ? std::to_string(int(*role)) : "0");
    const auto message="openkai2 role v1\t"+id+'\t'+body;
    const auto signature=crypto::sign(developer,reinterpret_cast<const uint8_t*>(message.data()),message.size());
    return body+'\t'+crypto::to_hex(signature.data(),signature.size());
}

std::optional<RoleAssignment> parse_role(const std::string& id,const std::string& payload,const crypto::PublicKey& authority) {
    if (id.size()!=64 || !valid_id(id) || payload.size()>155) return {};
    const auto parts=fields(payload);
    if (parts.size()!=3 || parts[0].empty() || parts[0].size()>18 ||
        parts[0].find_first_not_of("0123456789")!=std::string::npos || parts[1].size()!=1 ||
        parts[1][0]<'0' || parts[1][0]>'0'+int(identity::Tag::kick)) return {};
    const auto revision=std::strtoull(parts[0].c_str(),nullptr,10);
    if (!revision) return {};
    crypto::Signature signature{};
    if (!crypto::from_hex(parts[2],signature.data(),signature.size())) return {};
    const auto message="openkai2 role v1\t"+id+'\t'+parts[0]+'\t'+parts[1];
    if (!crypto::verify(authority,reinterpret_cast<const uint8_t*>(message.data()),message.size(),signature)) return {};
    const int tag=parts[1][0]-'0';
    return RoleAssignment{tag ? std::optional(identity::Tag(tag)) : std::nullopt,revision,payload};
}

bool allow_service_publish(const std::string &topic, const std::string &payload, const std::string &existing) {
    if (topic.rfind(role_topic_prefix,0)==0) {
        const auto id=topic.substr(sizeof(role_topic_prefix)-1);
        const auto next=parse_role(id,payload);
        if (!next) return false;
        const auto previous=parse_role(id,existing);
        return !previous || next->revision>previous->revision || payload==existing;
    }
    const std::string base = std::string(prefix) + "names/";
    if (topic.compare(0, base.size(), base) != 0)
        return true;
    const std::string hash = topic.substr(base.size());
    const auto claim = parse_name_claim(hash, payload);
    if (!claim)
        return false;
    if (existing.empty())
        return true;
    const auto held = parse_name_claim(hash, existing);
    return !held || held->first == claim->first;
}

std::optional<NameState> lookup_name(const std::string &server, const std::string &name, const std::string &owner,
                                     std::string &error) {
    const std::string hash = name_topic(name);
    if (hash.empty()) {
        error = "the name needs letters or numbers";
        return std::nullopt;
    }
    if (name_key(name) == name_key(identity::developer_name))
        return reserved_name_state(name);
    mqtt::Client client;
    std::mutex mutex;
    std::optional<std::string> found;
    client.on_message([&](const std::string &, const std::string &payload) {
        std::lock_guard lock(mutex);
        if (auto claim = parse_name_claim(hash, payload))
            found = claim->first;
    });
    if (!client.connect(server, "ok2n-" + new_id(), {}, error))
        return std::nullopt;
    client.subscribe(std::string(prefix) + "names/" + hash);
    for (int i = 0; i < 30; ++i) {
        {
            std::lock_guard lock(mutex);
            if (found)
                break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    client.close();
    std::lock_guard lock(mutex);
    if (!found)
        return NameState::free;
    return *found == owner ? NameState::mine : NameState::taken;
}

Directory::~Directory() { close(); }

void Directory::publish_presence() {
    Player self;
    {
        std::lock_guard lock(mutex_);
        self = {profile_.id, profile_.name, status_, version_};
    }
    client_.publish(std::string(prefix) + "players/" + profile_.id, format_player(profile_, self), true);
}

void Directory::publish_card() {
    std::optional<Card> card;
    {
        std::lock_guard lock(mutex_);
        card = card_;
    }
    client_.publish(std::string(prefix) + "cards/" + profile_.id, card ? format_card(profile_, *card) : std::string(), true);
}

void Directory::set_card(const std::optional<Card> &card) {
    {
        std::lock_guard lock(mutex_);
        const auto same = [](const Card &a, const Card &b) {
            return a.accent == b.accent && a.fighter == b.fighter && a.name_color == b.name_color && a.region == b.region &&
                   a.playstyle == b.playstyle && a.matches == b.matches && a.since == b.since && a.initials == b.initials &&
                   a.tagline == b.tagline && a.about == b.about && a.picture == b.picture && a.frame == b.frame &&
                   a.backdrop == b.backdrop && a.title == b.title && a.achievements == b.achievements &&
                   a.frame_color == b.frame_color && a.featured == b.featured && a.name_effect == b.name_effect;
        };
        if (card_.has_value() == card.has_value() && (!card || same(*card_, *card)) && cardSent_)
            return;
        card_ = card;
        cardSent_ = true;
        if (card) {
            auto own = *card;
            own.revision = ++cardRevision_;
            cards_[profile_.id] = std::move(own);
        } else
            cards_.erase(profile_.id);
    }
    if (client_.connected() && !nameTaken_)
        publish_card();
}

std::optional<Card> Directory::card(const std::string &id) const {
    std::lock_guard lock(mutex_);
    const auto found = cards_.find(id);
    if (found == cards_.end())
        return std::nullopt;
    return found->second;
}

void Directory::set_flair(unsigned effect) {
    const auto payload = format_flair(profile_, effect);
    {
        std::lock_guard lock(mutex_);
        const unsigned shown = payload.empty() ? ~0u : effect;
        if (flair_ == shown && flairSent_)
            return;
        flair_ = shown;
        flairSent_ = true;
        if (!payload.empty())
            flairs_[profile_.id] = effect;
        else
            flairs_.erase(profile_.id);
    }
    if (client_.connected() && !nameTaken_)
        client_.publish(std::string(prefix) + "flair/" + profile_.id, payload, true);
}

void Directory::set_link(const std::string &link) {
    auto payload=format_perks(profile_,link);
    {
        std::lock_guard lock(mutex_);
        const auto assigned=roles_.find(profile_.id);
        if (payload.empty() && valid_channel_link(link) && assigned!=roles_.end() && assigned->second.role) {
            const auto body=std::to_string(assigned->second.revision)+'\t'+link;
            payload="2\t"+body+'\t'+signed_by(profile_,"assigned-link\t"+body);
        }
        if (link_==payload && linkSent_) return;
        link_=payload;
        linkSent_=true;
    }
    if (client_.connected() && !nameTaken_)
        client_.publish(std::string(prefix)+"perks/"+profile_.id,payload,true);
}

std::string Directory::link(const std::string &id) const {
    std::lock_guard lock(mutex_);
    const auto found=links_.find(id);
    if (found!=links_.end()) return found->second;
    const auto assignment=roles_.find(id);
    const auto link=assignedLinks_.find(id);
    if (client_.connected() && assignment!=roles_.end() && assignment->second.role &&
        link!=assignedLinks_.end() && assignment->second.revision==link->second.first) return link->second.second;
    return {};
}

bool Directory::tagged(const std::string &id) const {
    std::lock_guard lock(mutex_);
    return flairs_.count(id) != 0;
}

unsigned Directory::flair(const std::string &id) const {
    std::lock_guard lock(mutex_);
    const auto signedFlair=flairs_.find(id);
    const auto assigned=roles_.find(id);
    const auto player=players_.find(id);
    const auto name=id==profile_.id ? profile_.name : player!=players_.end() ? player->second.name : std::string{};
    if (signedFlair!=flairs_.end() && identity::claimed_tag(name)==identity::Tag::developer)
        return signedFlair->second;
    if (client_.connected() && assigned!=roles_.end() && assigned->second.role) {
        const auto card=cards_.find(id);
        if (card!=cards_.end() && tag_allows(*assigned->second.role,card->second.name_effect))
            return card->second.name_effect;
        return 0u;
    }
    return signedFlair!=flairs_.end() ? signedFlair->second : 0u;
}

uint64_t Directory::card_revision(const std::string &id) const {
    std::lock_guard lock(mutex_);
    const auto found = cards_.find(id);
    return found == cards_.end() ? 0u : found->second.revision;
}

bool Directory::open(const std::string &server, const Profile &profile, const std::string &version, std::string &error) {
    close();
    profile_ = profile;
    version_ = version;
    client_.on_message([this](const std::string &topic, const std::string &payload) { received(topic, payload); });
    const std::string presence = std::string(prefix) + "players/" + profile_.id;
    if (!client_.connect(server, "ok2-" + new_id(), {presence, "", true}, error))
        return false;
    client_.subscribe(std::string(prefix) + "rooms/+");
    client_.subscribe(std::string(prefix) + "hidden/+");
    client_.subscribe(std::string(prefix) + "players/+");
    client_.subscribe(std::string(prefix) + "activity/+");
    client_.subscribe(std::string(prefix) + "invites/" + profile_.id);
    client_.subscribe(std::string(prefix) + "friends/" + profile_.id + "/+");
    {
        std::lock_guard lock(mutex_);
        if (message_) {
            client_.subscribe(std::string(prefix) + "message-keys/+");
            client_.subscribe(std::string(prefix) + "messages/" + profile_.id + "/+");
        }
    }
    client_.subscribe(std::string(prefix) + "names/+");
    client_.subscribe(std::string(prefix) + "cards/+");
    client_.subscribe(std::string(role_topic_prefix)+"+");
    client_.subscribe(std::string(prefix) + "flair/+");
    client_.subscribe(std::string(prefix) + "perks/+");
    const std::string mine = name_topic(profile_.name);
    for (int i = 0; i < 30; ++i) {
        {
            std::lock_guard lock(mutex_);
            if (names_.count(mine))
                break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    const auto state = name_state(profile_.name, profile_.id);
    nameTaken_ = state == NameState::taken;
    if (nameTaken_) {
        client_.publish(presence, "", true);
        return true;
    }
    if (state == NameState::free)
        client_.publish(std::string(prefix) + "names/" + mine, format_name_claim(profile_.seed, profile_.id, profile_.name), true);
    publish_presence();
    bool acceptsMessages;
    {
        std::lock_guard lock(mutex_);
        acceptsMessages = bool(message_);
    }
    if (acceptsMessages) {
        const auto key = message_public_key(profile_.seed);
        const auto hex = crypto::to_hex(key.data(), key.size());
        client_.publish(std::string(prefix) + "message-keys/" + profile_.id,
                        hex + '\t' + signed_by(profile_, "message-key\t" + hex), true);
    }
    return true;
}

void Directory::close() {
    if (client_.connected())
        client_.publish(std::string(prefix) + "players/" + profile_.id, "", true);
    client_.close();
    std::lock_guard lock(mutex_);
    rooms_.clear();
    players_.clear();
    activities_.clear();
    publishedActivity_ = {};
    cards_.clear();
    cardSent_ = false;
    flairs_.clear();
    roles_.clear();
    flairSent_ = false;
    links_.clear();
    assignedLinks_.clear();
    linkSent_ = false;
    messageKeys_.clear();
}

void Directory::set_activity(GameActivity activity) {
    if (nameTaken_) return;
    const auto now = int64_t(std::time(nullptr));
    {
        std::lock_guard lock(mutex_);
        const auto &old = publishedActivity_;
        if (activity.game == old.game && activity.scene == old.scene && activity.started == old.started &&
            activity.match == old.match && (!activity.game || now - old.updated < 30)) return;
        activity.updated = now;
        publishedActivity_ = activity;
    }
    std::string body = std::to_string(activity.game) + '\t' + std::to_string(activity.scene) + '\t' +
        std::to_string(activity.started) + '\t' + std::to_string(now) + '\t' + activity.match;
    client_.publish(std::string(prefix) + "activity/" + profile_.id, body + '\t' +
                    signed_by(profile_, "activity\t" + body), true);
}

static GameActivity current_activity(const std::map<std::string, GameActivity> &activities, const std::string &id) {
    const auto found = activities.find(id);
    if (found != activities.end() && found->second.updated >= int64_t(std::time(nullptr)) - 90)
        return found->second;
    return {};
}

void Directory::set_status(const std::string &status) {
    {
        std::lock_guard lock(mutex_);
        if(status_==status)return;
        status_ = status;
    }
    if (nameTaken_)
        return;
    publish_presence();
}

bool Directory::invite(const std::string &player_id, const std::string &room_id, const std::string &token) {
    if (nameTaken_) return false;
    Invite invite;
    invite.from_id = profile_.id;
    invite.from_name = profile_.name;
    invite.room_id = room_id;
    invite.nonce = new_id();
    invite.token = token;
    return client_.publish(std::string(prefix) + "invites/" + player_id, format_invite(profile_, invite, player_id),
                           false);
}

bool Directory::send_friend(const std::string &player_id, FriendKind kind) {
    if (nameTaken_ || !valid_id(player_id) || player_id == profile_.id)
        return false;
    FriendMessage message;
    message.from_id = profile_.id;
    message.from_name = profile_.name;
    message.kind = kind;
    message.nonce = new_id();
    return client_.publish(std::string(prefix) + "friends/" + player_id + "/" + profile_.id,
                           format_friend(profile_, message, player_id), true);
}

bool Directory::can_message(const std::string &id) const {
    if (!connected() || nameTaken_) return false;
    std::lock_guard lock(mutex_);
    return messageFriends_.count(id) && messageKeys_.count(id) && players_.count(id);
}

void Directory::set_message_friends(std::set<std::string> friends) {
    std::lock_guard lock(mutex_);
    messageFriends_ = std::move(friends);
}

std::optional<DirectMessage> Directory::send_message(const std::string &id, const std::string &text) {
    if (!valid_message(text) || !connected() || nameTaken_) return {};
    MessageKey key;
    {
        std::lock_guard lock(mutex_);
        const auto found = messageKeys_.find(id);
        if (!messageFriends_.count(id) || !players_.count(id) || found == messageKeys_.end()) return {};
        key = found->second;
    }
    DirectMessage message{id, new_id(), text, int64_t(std::time(nullptr)), true};
    const auto context = "message\t" + profile_.id + '\t' + id + '\t' + message.nonce + '\t' + std::to_string(message.stamp);
    const auto sealed = seal_message(text, key, context);
    if (sealed.empty() || !client_.publish(std::string(prefix) + "messages/" + id + '/' + profile_.id,
        message.nonce + '\t' + std::to_string(message.stamp) + '\t' + sealed + '\t' + signed_by(profile_, context + '\t' + sealed), false))
        return {};
    return message;
}

void Directory::clear_friend(const std::string &from_id) {
    if (valid_id(from_id))
        client_.publish(std::string(prefix) + "friends/" + profile_.id + "/" + from_id, "", true);
}

std::vector<Room> Directory::rooms() const {
    std::lock_guard lock(mutex_);
    std::vector<Room> out;
    for (const auto &[id, room] : rooms_)
        if (!room.hidden)
            out.push_back(room);
    return out;
}

std::vector<Room> Directory::all_rooms() const {
    std::lock_guard lock(mutex_);
    std::vector<Room> out;
    for (const auto &[id, room] : rooms_) out.push_back(room);
    return out;
}

std::vector<Player> Directory::players() const {
    std::lock_guard lock(mutex_);
    std::vector<Player> out;
    for (const auto &[id, player] : players_)
        if (id != profile_.id) {
            out.push_back(player);
            out.back().activity = current_activity(activities_, id);
            const auto found = names_.find(name_topic(player.name));
            out.back().impostor = found != names_.end() && found->second.first != id;
        }
    return out;
}

NameState Directory::name_state(const std::string &name, const std::string &owner) const {
    if (name_key(name) == name_key(identity::developer_name))
        return reserved_name_state(name);
    std::lock_guard lock(mutex_);
    const auto found = names_.find(name_topic(name));
    if (found == names_.end())
        return NameState::free;
    return found->second.first == owner ? NameState::mine : NameState::taken;
}

std::optional<Room> Directory::room(const std::string &id) const {
    std::lock_guard lock(mutex_);
    const auto found = rooms_.find(id);
    return found == rooms_.end() ? std::nullopt : std::optional<Room>(found->second);
}

std::optional<Player> Directory::player(const std::string &id) const {
    std::lock_guard lock(mutex_);
    const auto found = players_.find(id);
    if (found == players_.end())
        return std::nullopt;
    Player player = found->second;
    player.activity = current_activity(activities_, id);
    const auto claim = names_.find(name_topic(player.name));
    player.impostor = claim != names_.end() && claim->second.first != id;
    return player;
}

std::optional<identity::Tag> Directory::assigned_role(const std::string& id) const {
    std::lock_guard lock(mutex_);
    const auto role=roles_.find(id);
    return client_.connected() && role!=roles_.end() ? role->second.role : std::nullopt;
}

bool Directory::assign_role(const std::string& id,std::optional<identity::Tag> role) {
    if (!client_.connected() || id==profile_.id || nameTaken_ || identity::claimed_tag(profile_.name)!=identity::Tag::developer) return false;
    const auto key=identity::developer_seed();
    if (!key) return false;
    uint64_t revision=uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count());
    {
        std::lock_guard lock(mutex_);
        if (const auto previous=roles_.find(id);previous!=roles_.end())
            revision=std::max(revision,previous->second.revision+1);
    }
    const auto payload=sign_role(*key,id,role,revision);
    return !payload.empty() && client_.publish(std::string(role_topic_prefix)+id,payload,true);
}

void Directory::on_change(Notify notify) {
    std::lock_guard lock(mutex_);
    notify_ = std::move(notify);
}

void Directory::on_invite(InviteHandler handler) {
    std::lock_guard lock(mutex_);
    invite_ = std::move(handler);
}

void Directory::on_friend(FriendHandler handler) {
    std::lock_guard lock(mutex_);
    friend_ = std::move(handler);
}

void Directory::on_message(MessageHandler handler) {
    std::lock_guard lock(mutex_);
    message_ = std::move(handler);
}

void Directory::received(const std::string &topic, const std::string &payload) {
    const std::string base = prefix;
    if (topic.compare(0, base.size(), base) != 0)
        return;
    const std::string rest = topic.substr(base.size());
    Notify notify;
    InviteHandler inviteHandler;
    FriendHandler friendHandler;
    MessageHandler messageHandler;
    std::optional<Invite> invite;
    std::optional<FriendMessage> friendMessage;
    std::optional<DirectMessage> directMessage;
    {
        std::lock_guard lock(mutex_);
        if (rest.rfind("rooms/", 0) == 0 || rest.rfind("hidden/", 0) == 0) {
            const bool hidden = rest[0] == 'h';
            const std::string id = rest.substr(hidden ? 7 : 6);
            if (payload.empty())
                rooms_.erase(id);
            else if (auto room = parse_room(id, payload); room && rooms_.size() < 1000) {
                room->hidden = hidden;
                rooms_[id] = *room;
            } else
                return;
        } else if (rest.rfind("roles/",0)==0) {
            const auto id=rest.substr(6);
            const auto next=parse_role(id,payload);
            if (!next) return;
            const auto previous=roles_.find(id);
            if ((previous!=roles_.end() && previous->second.revision>=next->revision) ||
                (previous==roles_.end() && roles_.size()>=4000)) return;
            roles_[id]=*next;
        } else if (rest.rfind("names/", 0) == 0) {
            const std::string hash = rest.substr(6);
            if (payload.empty())
                return;
            const auto claim = parse_name_claim(hash, payload);
            if (!claim || names_.size() >= 100000)
                return;
            const auto held = names_.find(hash);
            if (held != names_.end() && held->second.first != claim->first)
                return;
            names_[hash] = *claim;
        } else if (rest.rfind("activity/", 0) == 0) {
            const auto id = rest.substr(9);
            if (!valid_id(id) || payload.size() > 256) return;
            const auto values = fields(payload);
            if (values.size()!=6 || !signed_ok(id, "activity\t" + payload.substr(0, payload.rfind('\t')), values.back())) return;
            auto number = [](const std::string &value) -> int64_t {
                if (value.empty() || value.size()>12 || value.find_first_not_of("0123456789")!=value.npos) return -1;
                return std::strtoll(value.c_str(),nullptr,10);
            };
            const auto game=number(values[0]), scene=number(values[1]), started=number(values[2]), updated=number(values[3]);
            const auto now=int64_t(std::time(nullptr));
            if (game<0 || game>5 || scene<0 || scene>7 || started<0 || started>updated ||
                updated<now-90 || updated>now+30 || (!values[4].empty() && (values[4].size()!=64 || !valid_id(values[4])))) return;
            const auto old=activities_.find(id);
            if (old!=activities_.end() && old->second.updated>updated) return;
            if (activities_.size()<2000 || old!=activities_.end())
                activities_[id]={unsigned(game),unsigned(scene),started,updated,values[4]};
        } else if (rest.rfind("players/", 0) == 0) {
            const std::string id = rest.substr(8);
            if (payload.empty())
                players_.erase(id);
            else if (auto player = parse_player(id, payload); player && players_.size() < 2000)
                players_[id] = *player;
            else
                return;
        } else if (rest.rfind("flair/", 0) == 0) {
            const std::string id = rest.substr(6);
            if (id == profile_.id)
                return;
            if (payload.empty())
                flairs_.erase(id);
            else if (auto effect = parse_flair(id, payload); effect && (flairs_.size() < 200 || flairs_.count(id)))
                flairs_[id] = *effect;
            else
                return;
        } else if (rest.rfind("perks/",0)==0) {
            const auto id=rest.substr(6);
            if (id==profile_.id || payload.size()>350) return;
            if (payload.empty()) {
                links_.erase(id);
                assignedLinks_.erase(id);
            } else if (auto link=parse_perks(id,payload);link && (links_.size()<200 || links_.count(id))) {
                assignedLinks_.erase(id);
                links_[id]=*link;
            } else {
                const auto parts=fields(payload);
                if (parts.size()!=4 || parts[0]!="2" || parts[1].empty() || parts[1].size()>18 ||
                    parts[1].find_first_not_of("0123456789")!=std::string::npos || !valid_channel_link(parts[2]) ||
                    !signed_ok(id,"assigned-link\t"+parts[1]+'\t'+parts[2],parts[3]) ||
                    (assignedLinks_.size()>=4000 && !assignedLinks_.count(id))) return;
                const auto revision=std::strtoull(parts[1].c_str(),nullptr,10);
                const auto previous=assignedLinks_.find(id);
                if (!revision || (previous!=assignedLinks_.end() && previous->second.first>revision)) return;
                links_.erase(id);
                assignedLinks_[id]={revision,parts[2]};
            }
        } else if (rest.rfind("cards/", 0) == 0) {
            const std::string id = rest.substr(6);
            if (id == profile_.id)
                return;
            if (payload.empty())
                cards_.erase(id);
            else if (auto card = parse_card(id, payload); card && (cards_.size() < 2000 || cards_.count(id))) {
                card->revision = ++cardRevision_;
                cards_[id] = std::move(*card);
            } else
                return;
        } else if (rest == "invites/" + profile_.id) {
            invite = parse_invite(profile_.id, payload);
            if (!invite)
                return;
            inviteHandler = invite_;
        } else if (rest.rfind("message-keys/", 0) == 0) {
            const auto id = rest.substr(13);
            if (id == profile_.id || payload.size() != 193 || (messageKeys_.size() >= 2000 && !messageKeys_.count(id))) return;
            const auto f = fields(payload);
            MessageKey key;
            if (f.size() != 2 || !crypto::from_hex(f[0], key.data(), key.size()) ||
                !signed_ok(id, "message-key\t" + f[0], f[1])) return;
            messageKeys_[id] = key;
        } else if (rest.rfind("messages/" + profile_.id + "/", 0) == 0) {
            const auto sender = rest.substr(10 + profile_.id.size());
            if (!message_ || !messageFriends_.count(sender) || payload.size() > 1024) return;
            const auto f = fields(payload);
            if (f.size() != 4 || !valid_id(f[0]) || f[1].size() != 10 || f[1].find_first_not_of("0123456789") != std::string::npos) return;
            const auto stamp = std::strtoll(f[1].c_str(), nullptr, 10);
            const auto now = int64_t(std::time(nullptr));
            if (stamp < now - 600 || stamp > now + 120) return;
            const auto context = "message\t" + sender + '\t' + profile_.id + '\t' + f[0] + '\t' + f[1];
            if (!signed_ok(sender, context + '\t' + f[2], f[3])) return;
            auto plain = open_message(f[2], profile_.seed, context);
            if (!plain) return;
            directMessage = DirectMessage{sender, f[0], std::move(*plain), stamp, false, true};
            messageHandler = message_;
        } else if (rest.rfind("friends/" + profile_.id + "/", 0) == 0) {
            if (payload.empty())
                return;
            const std::string from = rest.substr(8 + profile_.id.size() + 1);
            friendMessage = parse_friend(profile_.id, from, payload);
            if (!friendMessage)
                return;
            friendHandler = friend_;
        }
        notify = notify_;
    }
    if (invite && inviteHandler)
        inviteHandler(*invite);
    if (friendMessage && friendHandler)
        friendHandler(*friendMessage);
    if (directMessage && messageHandler)
        messageHandler(std::move(*directMessage));
    if (notify)
        notify();
}

Listing::~Listing() { close(); }

bool Listing::open(const std::string &server, const Room &room, std::string &error) {
    close();
    topic_ = std::string(prefix) + (room.hidden ? "hidden/" : "rooms/") + room.id;
    if (!client_.connect(server, "ok2r-" + room.id, {topic_, "", true}, error))
        return false;
    return client_.publish(topic_, format_room(room), true);
}

void Listing::close() {
    if (client_.connected() && !topic_.empty())
        client_.publish(topic_, "", true);
    client_.close();
}

}
