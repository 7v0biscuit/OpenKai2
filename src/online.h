// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <array>
#include <string>
#include <vector>
#include "ed25519.h"
#include "mqtt.h"
#include "dev_identity.h"
#include "private_messages.h"

namespace openkai2::online {

inline constexpr char prefix[] = "openkai2/v1/";
inline constexpr char role_topic_prefix[] = "openkai2/v1/roles/";
struct RoleAssignment {
    std::optional<identity::Tag> role;
    uint64_t revision=0;
    std::string payload;
};
std::string sign_role(const crypto::Seed& developer,const std::string& id,std::optional<identity::Tag> role,uint64_t revision);
std::optional<RoleAssignment> parse_role(const std::string& id,const std::string& payload,
                                        const crypto::PublicKey& authority=identity::developer_key());

struct Room {
    std::string id, name, host, address, version;
    uint16_t port = 0;
    bool locked = false, hidden = false, playing = false;
};

struct GameActivity {
    unsigned game = 0, scene = 0;
    int64_t started = 0, updated = 0;
    std::string match;
};

struct Player {
    std::string id, name, status, version;
    bool impostor = false;
    GameActivity activity;
};

std::string name_key(const std::string &name);
std::string name_topic(const std::string &name);
std::string format_name_claim(const crypto::Seed &seed, const std::string &owner, const std::string &name);
std::optional<std::pair<std::string, std::string>> parse_name_claim(const std::string &topic_hash, const std::string &payload);
bool allow_service_publish(const std::string &topic, const std::string &payload, const std::string &existing);
enum class NameState { free, mine, taken };
std::optional<NameState> lookup_name(const std::string &server, const std::string &name, const std::string &owner,
                                     std::string &error);

struct Invite {
    std::string from_id, from_name, room_id, nonce, token;
};

enum class FriendKind { request, accept, remove };
struct FriendMessage {
    std::string from_id, from_name, nonce;
    FriendKind kind = FriendKind::request;
};

struct DirectMessage {
    std::string peer, nonce, text;
    int64_t stamp = 0;
    bool outgoing = false, unread = false;
};

struct Card {
    unsigned accent = 0, fighter = 0, region = 0, playstyle = 0;
    uint32_t name_color = 0, matches = 0;
    int64_t since = 0;
    std::string initials, tagline, about, picture;
    uint64_t revision = 0;
    unsigned frame = 0, backdrop = 0, title = 0, frame_color = 0, featured = 0, name_effect = 0;
    uint64_t achievements = 0;
    // Two more trophies beside `featured` on the showcase shelf; 0 is an empty spot, otherwise achievement index + 1.
    std::array<unsigned, 2> shelf{};
    unsigned seal = 0;
};
inline constexpr size_t card_picture_limit = 9000;
inline constexpr unsigned legacy_name_effect_count = 45;
inline constexpr unsigned name_effect_count = 57;
std::optional<identity::Tag> effect_tag(unsigned effect);
bool tag_allows(identity::Tag tag, unsigned effect);
std::vector<unsigned> tag_effects(identity::Tag tag);
bool valid_channel_link(const std::string &link);

struct Profile {
    crypto::Seed seed{};
    std::string id, name;
};
Profile make_profile(const crypto::Seed &seed, const std::string &name);
crypto::Seed new_seed();

std::string new_id();
bool valid_id(const std::string &id);
std::string format_room(const Room &room);
std::optional<Room> parse_room(const std::string &id, const std::string &payload);
std::string format_player(const Profile &profile, const Player &player);
std::optional<Player> parse_player(const std::string &id, const std::string &payload);
std::string format_invite(const Profile &profile, const Invite &invite, const std::string &target);
std::optional<Invite> parse_invite(const std::string &target, const std::string &payload);
std::string format_friend(const Profile &profile, const FriendMessage &message, const std::string &target);
std::optional<FriendMessage> parse_friend(const std::string &target, const std::string &from, const std::string &payload);
std::string format_card(const Profile &profile, const Card &card);
std::optional<Card> parse_card(const std::string &id, const std::string &payload);
std::string format_flair(const Profile &profile, unsigned effect);
std::string format_perks(const Profile &profile, const std::string &link);
std::optional<std::string> parse_perks(const std::string &id, const std::string &payload);
std::optional<unsigned> parse_flair(const std::string &id, const std::string &payload);
bool can_use_flair(const Profile &profile);
std::string to_base64(const std::string &bytes);
std::optional<std::string> from_base64(const std::string &text);

class Directory {
  public:
    using Notify = std::function<void()>;
    using InviteHandler = std::function<void(const Invite &)>;
    using FriendHandler = std::function<void(const FriendMessage &)>;
    using MessageHandler = std::function<void(DirectMessage)>;
    ~Directory();
    bool open(const std::string &server, const Profile &profile, const std::string &version, std::string &error);
    void close();
    bool connected() const { return client_.connected(); }
    void set_activity(GameActivity activity);
    void set_status(const std::string &status);
    bool invite(const std::string &player_id, const std::string &room_id, const std::string &token);
    bool send_friend(const std::string &player_id, FriendKind kind);
    bool can_message(const std::string &id) const;
    std::optional<DirectMessage> send_message(const std::string &id, const std::string &text);
    void set_message_friends(std::set<std::string> friends);
    void clear_friend(const std::string &from_id);
    void set_card(const std::optional<Card> &card);
    std::optional<Card> card(const std::string &id) const;
    uint64_t card_revision(const std::string &id) const;
    void set_flair(unsigned effect);
    unsigned flair(const std::string &id) const;
    bool tagged(const std::string &id) const;
    std::optional<identity::Tag> assigned_role(const std::string& id) const;
    bool assign_role(const std::string& id,std::optional<identity::Tag> role);
    void set_link(const std::string &link);
    std::string link(const std::string &id) const;
    std::vector<Room> rooms() const;
    // Every room the directory knows, hidden ones included, for looking up an invite code.
    std::vector<Room> all_rooms() const;
    std::vector<Player> players() const;
    std::optional<Room> room(const std::string &id) const;
    std::optional<Player> player(const std::string &id) const;
    NameState name_state(const std::string &name, const std::string &owner) const;
    bool name_taken() const { return nameTaken_; }
    void on_change(Notify notify);
    void on_invite(InviteHandler handler);
    void on_friend(FriendHandler handler);
    void on_message(MessageHandler handler);
    const std::string &id() const { return profile_.id; }

  private:
    void received(const std::string &topic, const std::string &payload);
    void publish_presence();
    void publish_card();
    mqtt::Client client_;
    Profile profile_;
    std::string version_, status_ = "online";
    mutable std::mutex mutex_;
    std::map<std::string, Room> rooms_;
    std::map<std::string, Player> players_;
    GameActivity publishedActivity_;
    std::map<std::string, GameActivity> activities_;
    std::map<std::string, Card> cards_;
    std::optional<Card> card_;
    uint64_t cardRevision_ = 0;
    bool cardSent_ = false;
    std::map<std::string, unsigned> flairs_;
    std::map<std::string,RoleAssignment> roles_;
    unsigned flair_ = 0;
    bool flairSent_ = false;
    std::map<std::string, std::string> links_;
    std::map<std::string,std::pair<uint64_t,std::string>> assignedLinks_;
    std::string link_;
    bool linkSent_ = false;
    std::map<std::string, std::pair<std::string, std::string>> names_;
    bool nameTaken_ = false;
    Notify notify_;
    InviteHandler invite_;
    FriendHandler friend_;
    MessageHandler message_;
    std::map<std::string, MessageKey> messageKeys_;
    std::set<std::string> messageFriends_;
};

class Listing {
  public:
    ~Listing();
    bool open(const std::string &server, const Room &room, std::string &error);
    void close();

  private:
    mqtt::Client client_;
    std::string topic_;
};

}
