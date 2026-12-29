// SPDX-License-Identifier: GPL-3.0-only
#include "mqtt.h"
#include "online.h"
#include "profile_choices.h"
#include <functional>
#include <optional>
#include "netplay.h"
#include "room.h"
#include "relay.h"
#include "net_socket.h"
#include <chrono>
#include <cstring>
#include <iostream>
#include <map>
#include <stdexcept>

using namespace openkai2::netplay;

namespace {
void require(bool passed, const std::string &message) {
    if (!passed)
        throw std::runtime_error(message);
}

void compression_round_trip() {
    std::vector<uint8_t> data(100000, 0);
    for (size_t i = 0; i < data.size(); i += 97)
        data[i] = uint8_t(i);
    for (size_t i = 50000; i < 50100; ++i)
        data[i] = uint8_t(i * 7);
    const auto packed = compress(data);
    require(packed.size() < data.size() / 4, "zero runs compress");
    std::vector<uint8_t> back;
    require(decompress(packed, back) && back == data, "compression round trip");
    auto broken = packed;
    broken.resize(broken.size() / 2);
    require(!decompress(broken, back), "truncated data is rejected");
    std::vector<uint8_t> mixed;
    uint32_t seed = 12345;
    std::vector<uint8_t> block(4096);
    for (auto &byte : block) {
        seed = seed * 1664525u + 1013904223u;
        byte = uint8_t(seed >> 24);
    }
    for (int copy = 0; copy < 64; ++copy) {
        mixed.insert(mixed.end(), block.begin(), block.end());
        mixed.insert(mixed.end(), size_t(copy * 37), uint8_t(copy));
        seed = seed * 1664525u + 1013904223u;
        mixed.push_back(uint8_t(seed >> 24));
    }
    const auto packedMixed = compress(mixed);
    require(packedMixed.size() < mixed.size() / 8, "repeated blocks compress");
    require(decompress(packedMixed, back) && back == mixed, "repeated block round trip");
    const std::vector<uint8_t> tiny{7, 7, 7};
    require(decompress(compress(tiny), back) && back == tiny, "short data round trip");
    require(decompress(compress({}), back) && back.empty(), "empty data round trip");
    for (size_t at = 8; at < packedMixed.size(); at += 97) {
        auto damaged = packedMixed;
        damaged[at] ^= 0x5a;
        if (decompress(damaged, back))
            require(back.size() == mixed.size(), "damaged data decoded to the wrong size");
    }
}

void snapshot_round_trip() {
    std::vector<CardFile> files{{"mc0/BASLUS-20779DBZ2/BASLUS-20779DBZ2", {1, 2, 3}}, {"mc1/icon.sys", {}}};
    std::vector<uint8_t> state(4096, 7);
    std::vector<CardFile> outFiles;
    std::vector<uint8_t> outState;
    require(unpack_snapshot(pack_snapshot(files, state), outFiles, outState), "snapshot unpacks");
    require(outFiles.size() == 2 && outFiles[0].data == files[0].data && outState == state, "snapshot contents");
    std::vector<CardFile> evil{{"../escape.txt", {1}}};
    require(!unpack_snapshot(pack_snapshot(evil, state), outFiles, outState), "unsafe card paths are rejected");
}

struct FakeMachine {
    bool host;
    std::atomic<uint64_t> tick{0};
    uint64_t sum = 0;
    std::map<uint64_t, std::pair<Input, Input>> seen;
    std::vector<CardFile> cards;

    Machine bind() {
        Machine machine;
        machine.tick = [this] { return tick.load(); };
        machine.save = [this] {
            std::vector<uint8_t> state(16);
            const uint64_t value = tick.load();
            std::memcpy(state.data(), &value, 8);
            std::memcpy(state.data() + 8, &sum, 8);
            return state;
        };
        machine.load = [this](const std::vector<uint8_t> &state) {
            uint64_t value = 0;
            std::memcpy(&value, state.data(), 8);
            std::memcpy(&sum, state.data() + 8, 8);
            tick = value;
        };
        machine.hash = [this] { return sum; };
        machine.local_input = [this] {
            Input value = neutral_input();
            const uint64_t t = tick.load();
            if (t % (host ? 7 : 11) == 0)
                value[0] = uint8_t(host ? 0xbf : 0xdf);
            return value;
        };
        machine.read_cards = [this] { return cards; };
        machine.write_cards = [this](const std::vector<CardFile> &files) { cards = files; };
        return machine;
    }
};

void two_players_stay_in_step() {
    FakeMachine hostMachine{true}, guestMachine{false};
    hostMachine.tick = 500;
    hostMachine.cards = {{"mc0/save.bin", {9, 9, 9}}};
    guestMachine.tick = 37;
    Options hostOptions;
    hostOptions.host = true;
    hostOptions.port = 0;
    hostOptions.delay = 3;
    hostOptions.name = "Goku";
    hostOptions.name_color = 0x1ff8c32u;
    hostOptions.identity = "build:disc";
    Session host(hostOptions, hostMachine.bind());
    host.start();
    for (int i = 0; i < 200 && !host.listening_port(); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    require(host.listening_port() != 0, "host listens");
    Options guestOptions = hostOptions;
    guestOptions.host = false;
    guestOptions.address = "127.0.0.1";
    guestOptions.port = host.listening_port();
    guestOptions.delay = 1;
    guestOptions.name = "Vegeta";
    guestOptions.name_color = 0x1607cffu;
    guestOptions.name_effect = 3;
    Session guest(guestOptions, guestMachine.bind());
    guest.start();

    auto play = [](Session &session, FakeMachine &machine, bool &ok) {
        ok = false;
        uint64_t playedFrom = 0;
        for (int step = 0; step < 20000; ++step) {
            session.state_point();
            const auto status = session.status();
            if (status.phase == Phase::ended)
                return;
            Input port0{}, port1{};
            if (!session.inputs(port0, port1) && session.status().phase == Phase::ended)
                return;
            if (status.phase == Phase::playing) {
                if (!playedFrom)
                    playedFrom = machine.tick;
                machine.seen[machine.tick] = {port0, port1};
                machine.sum = machine.sum * 31 + port0[0] * 7 + port1[0];
                if (machine.tick >= playedFrom + 600) {
                    ok = true;
                    return;
                }
            }
            ++machine.tick;
            if (status.phase != Phase::playing)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    };
    bool hostOk = false, guestOk = false;
    std::thread hostThread([&] { play(host, hostMachine, hostOk); });
    std::thread guestThread([&] { play(guest, guestMachine, guestOk); });
    hostThread.join();
    guestThread.join();
    const auto hostStatus = host.status(), guestStatus = guest.status();
    require(hostOk && guestOk, "both players finish: " + hostStatus.message + " / " + guestStatus.message);
    require(hostStatus.opponent == "Vegeta" && guestStatus.opponent == "Goku", "profile names are exchanged");
    require(hostStatus.opponent_color == 0x1607cffu && guestStatus.opponent_color == 0x1ff8c32u, "name colors are exchanged");
    require(hostStatus.opponent_effect == 0 && guestStatus.opponent_effect == 0, "a name effect needs a verified tag");
    require(guestStatus.delay == 3, "the host's input delay is used");
    require(guestMachine.cards.size() == 1 && guestMachine.cards[0].data == std::vector<uint8_t>{9, 9, 9},
            "memory card is shared");
    size_t compared = 0, pressed0 = 0, pressed1 = 0;
    for (const auto &[tick, inputs] : hostMachine.seen) {
        const auto found = guestMachine.seen.find(tick);
        if (found == guestMachine.seen.end())
            continue;
        require(found->second.first == inputs.first && found->second.second == inputs.second,
                "both players see the same inputs at frame " + std::to_string(tick));
        ++compared;
        pressed0 += inputs.first[0] != 0xff;
        pressed1 += inputs.second[0] != 0xff;
    }
    require(compared >= 590, "frames compared: " + std::to_string(compared));
    require(pressed0 > 50 && pressed1 > 30, "both players' presses arrive");
    require(!hostStatus.desynced && !guestStatus.desynced, "no desync reported");
    host.stop();
    guest.stop();
}

void wrong_build_is_refused() {
    FakeMachine hostMachine{true}, guestMachine{false};
    Options hostOptions;
    hostOptions.port = 0;
    hostOptions.identity = "build-a";
    Session host(hostOptions, hostMachine.bind());
    host.start();
    for (int i = 0; i < 200 && !host.listening_port(); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    Options guestOptions;
    guestOptions.host = false;
    guestOptions.address = "127.0.0.1";
    guestOptions.port = host.listening_port();
    guestOptions.identity = "build-b";
    Session guest(guestOptions, guestMachine.bind());
    guest.start();
    for (int i = 0; i < 500 && guest.status().phase != Phase::ended; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    const auto status = guest.status();
    require(status.phase == Phase::ended && status.message.find("different OpenKai2 build") != std::string::npos,
            "mismatched builds are refused: " + status.message);
}

void wrong_version_is_refused() {
    FakeMachine hostMachine{true}, guestMachine{false};
    Options hostOptions;
    hostOptions.port = 0;
    hostOptions.identity = "same-build";
    hostOptions.version = "0.6.4";
    Session host(hostOptions, hostMachine.bind());
    host.start();
    for (int i = 0; i < 200 && !host.listening_port(); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    Options guestOptions;
    guestOptions.host = false;
    guestOptions.address = "127.0.0.1";
    guestOptions.port = host.listening_port();
    guestOptions.identity = "same-build";
    guestOptions.version = "0.5.7";
    Session guest(guestOptions, guestMachine.bind());
    guest.start();
    for (int i = 0; i < 500 && guest.status().phase != Phase::ended; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    const auto status = guest.status();
    require(status.phase == Phase::ended && status.message.find("v0.5.7") != std::string::npos &&
                status.message.find("v0.6.4") != std::string::npos,
            "players on different versions are refused: " + status.message);
}
}

void name_rules() {
    namespace on = openkai2::online;
    require(on::name_key("J o i n t") == "joint" && on::name_key("JOINT!") == "joint" && on::name_key("[DEV] Biscuit") == "biscuit" &&
                on::name_key("[TTV] Joint") == "joint" && on::name_key("[ToB] Joint") == "joint",
            "names compare without case, spaces, symbols or name tags");
    require(on::name_topic("Joint") == on::name_topic("joint") && on::name_topic("Joint") != on::name_topic("Jointt"),
            "name topics follow the name key");
    require(on::name_topic("!!!").empty(), "names need letters or numbers");
    const auto owner = on::make_profile(on::new_seed(), "Joint");
    const auto other = on::make_profile(on::new_seed(), "Joint");
    {
        using openkai2::identity::Tag;
        const auto authority=openkai2::crypto::public_key(owner.seed);
        const auto grant=on::sign_role(owner.seed,other.id,Tag::kick,100);
        const auto role=on::parse_role(other.id,grant,authority);
        require(role && role->role==Tag::kick && role->revision==100,"signed Kick grant did not verify");
        require(!on::parse_role(owner.id,grant,authority),"role signature was transferable to another profile");
        require(!on::allow_service_publish(std::string(on::role_topic_prefix)+other.id,grant,{}),
                "a player's signing key assigned an administrative role");
        auto tampered=grant;
        tampered[tampered.find('\t')+1]='3';
        require(!on::parse_role(other.id,tampered,authority),"tampered moderation role was accepted");
        const auto revoked=on::parse_role(other.id,on::sign_role(owner.seed,other.id,std::nullopt,101),authority);
        require(revoked && !revoked->role && revoked->revision>role->revision,"role revocation was not a signed newer record");
        require(on::sign_role(owner.seed,other.id,Tag::developer,102).empty(),"role grants could create a developer");
    }
    const auto claim = on::format_name_claim(owner.seed, owner.id, "Joint");
    const std::string topic = std::string(on::prefix) + "names/" + on::name_topic("Joint");
    require(on::allow_service_publish(topic, claim, ""), "a free name can be claimed");
    require(!on::allow_service_publish(topic, on::format_name_claim(other.seed, other.id, "Joint"), claim),
            "a held name cannot be claimed by another profile");
    require(on::allow_service_publish(topic, claim, claim), "the owner can renew the claim");
    require(!on::allow_service_publish(topic, "", claim), "a claim cannot be erased");
    require(!on::allow_service_publish(topic, on::format_name_claim(other.seed, owner.id, "Joint"), ""),
            "a claim signed by another key is refused");
}

void service_format() {
    namespace mq = openkai2::mqtt;
    require(mq::topic_matches("openkai2/v1/rooms/+", "openkai2/v1/rooms/abc"), "single-level wildcard");
    require(!mq::topic_matches("openkai2/v1/rooms/+", "openkai2/v1/rooms/abc/x"), "single level only");
    require(mq::topic_matches("openkai2/#", "openkai2/v1/players/x"), "multi-level wildcard");
    require(!mq::topic_matches("openkai2/v1/invites/aa", "openkai2/v1/invites/bb"), "exact topics");
    std::string host;
    uint16_t port = 0;
    require(mq::parse_server("", host, port) && host == "broker.emqx.io" && port == 1883, "default service");
    require(mq::parse_server("10.0.0.2:9000", host, port) && host == "10.0.0.2" && port == 9000, "custom service");
    namespace on = openkai2::online;
    on::Room room;
    room.id = "0123456789abcdef";
    room.name = "Cell\tGames";
    room.host = "Gohan";
    room.locked = true;
    room.address = "203.0.113.9";
    room.port = 7350;
    room.version = "0.1.67";
    const auto back = on::parse_room(room.id, on::format_room(room));
    require(back && back->name == "Cell Games" && back->host == "Gohan" && back->locked && back->port == 7350 &&
                back->address == "203.0.113.9" && back->version == "0.1.67",
            "room records round trip");
    require(!back->playing, "a waiting room is not in a match");
    room.playing = true;
    const auto playing = on::parse_room(room.id, on::format_room(room));
    require(playing && playing->playing && playing->host == "Gohan" && playing->port == 7350, "a room in a match round trips");
    room.playing = false;
    room.host = "Joint [DEV]";
    const auto forged = on::parse_room(room.id, on::format_room(room));
    require(forged && forged->host == "Joint", "an unsigned [DEV] host loses the tag");
    require(!on::parse_room("../bad", on::format_room(room)), "bad room ids are refused");
    for (const std::string bytes : {std::string(), std::string("f"), std::string("fo"), std::string("foo"), std::string("\xff\x00\x10\x80", 4)}) {
        const auto decoded = on::from_base64(on::to_base64(bytes));
        require(decoded && *decoded == bytes, "base64 round trips");
    }
    require(!on::from_base64("abc") && !on::from_base64("ab=c") && !on::from_base64("a*cd"), "damaged base64 is refused");
    const auto secret = on::new_seed();
    const auto publicKey = on::message_public_key(secret);
    const std::string greeting = "Ready for a rematch?";
    const auto sealed = on::seal_message(greeting, publicKey, "conversation");
    require(!sealed.empty() && sealed.find(greeting)==std::string::npos &&
            on::open_message(sealed, secret, "conversation")==greeting, "message encryption round trips");
    require(!on::open_message(sealed, on::new_seed(), "conversation") &&
            !on::open_message(sealed, secret, "a different conversation"), "message ciphertext is bound to its recipient and context");
    auto altered = *on::from_base64(sealed);
    altered.back() ^= 1;
    require(!on::open_message(on::to_base64(altered), secret, "conversation") &&
            on::seal_message(greeting, on::MessageKey{}, "conversation").empty() &&
            !on::valid_message("A\nB") && !on::valid_message("\xed\xa0\x80"), "reject invalid keys, tampering and malformed text");
    const auto owner = on::make_profile(on::new_seed(), "Bulma");
    on::Card card;
    card.accent = 5;
    card.fighter = 27;
    card.name_color = 0x1ff8800u;
    card.initials = "BU";
    card.tagline = "Capsule\tCorp";
    card.about = "Builds a time machine on weekends.\nLikes rematches.";
    card.region = 4;
    card.playstyle = 2;
    card.matches = 1234;
    card.since = 1763337600;
    card.picture = std::string("\xff\xd8\xff\xe0", 4) + std::string(600, 'j');
    card.frame = 15;
    card.backdrop = 14;
    card.title = 31;
    card.frame_color = 15;
    card.featured = 29;
    card.name_effect = 41;
    card.achievements = 0x3ff1c002c11ull;
    card.shelf = {7, 63};
    card.seal = 5;
    const auto payload = on::format_card(owner, card);
    const auto parsed = on::parse_card(owner.id, payload);
    require(parsed && parsed->accent == 5 && parsed->name_effect == 41 && parsed->fighter == 27 && parsed->name_color == 0x1ff8800u &&
                parsed->initials == "BU" && parsed->tagline == "Capsule Corp" && parsed->picture == card.picture &&
                parsed->about == "Builds a time machine on weekends. Likes rematches." && parsed->region == 4 &&
                parsed->playstyle == 2 && parsed->matches == 1234 && parsed->since == 1763337600 && parsed->frame == 15 &&
                parsed->backdrop == 14 && parsed->title == 31 && parsed->frame_color == 15 && parsed->featured == 29 &&
                parsed->achievements == 0x3ff1c002c11ull && parsed->shelf[0] == 7 && parsed->shelf[1] == 63 && parsed->seal == 5 && payload.rfind("5\t", 0) == 0,
            "profile cards round trip, showcase shelf included");
    for (unsigned frame=openkai2::public_frame_count;frame<openkai2::frame_count;++frame) {
        auto roleCard=card;
        roleCard.frame=frame;
        roleCard.name_effect=46;
        const auto received=on::parse_card(owner.id,on::format_card(owner,roleCard));
        require(received && received->frame==frame && received->name_effect==46 &&
                received->backdrop==card.backdrop && received->title==card.title,
                "An exclusive frame or effect changed the signed card format");
        const auto ownerRole=openkai2::frame_role(frame);
        require(ownerRole && openkai2::frame_allowed(frame,ownerRole) &&
                openkai2::frame_allowed(frame,openkai2::identity::Tag::developer) &&
                !openkai2::frame_allowed(frame,std::nullopt) &&
                openkai2::visible_frame(frame,std::nullopt)==frame%openkai2::public_frame_count,
                "An exclusive frame did not enforce its role or preserve a public fallback");
        for (auto role:openkai2::identity::all_tags)
            require(openkai2::frame_allowed(frame,role)==(role==ownerRole || role==openkai2::identity::Tag::developer),
                    "A different creator or moderator role could use the frame");
    }
    require(!on::parse_card(owner.id, "1\t5\t\tBU\tx\t27\t\tsig"), "first-format cards are refused");
    require(!on::parse_card(on::make_profile(on::new_seed(), "Other").id, payload), "a card signed by someone else is refused");
    require(on::format_flair(owner, 1).empty() && !on::can_use_flair(owner), "only the developer key can publish a name effect");
    require(!on::can_use_flair(on::make_profile(on::new_seed(), "[TTV] Bulma")) &&
                on::format_flair(on::make_profile(on::new_seed(), "[YT] Bulma"), 2).empty(),
            "a tag without its key cannot use name effects");
    const std::string forgedProof(128, 'a');
    require(on::effect_tag(1) == openkai2::identity::Tag::developer && on::effect_tag(6) == openkai2::identity::Tag::twitch &&
                on::effect_tag(11) == openkai2::identity::Tag::youtube && on::effect_tag(14) == openkai2::identity::Tag::tob &&
                on::effect_tag(17) == openkai2::identity::Tag::developer && on::effect_tag(20) == openkai2::identity::Tag::twitch &&
                on::effect_tag(21) == openkai2::identity::Tag::youtube && on::effect_tag(26) == openkai2::identity::Tag::tob &&
                on::effect_tag(27) == openkai2::identity::Tag::developer && on::effect_tag(28) == openkai2::identity::Tag::twitch &&
                on::effect_tag(29) == openkai2::identity::Tag::youtube && on::effect_tag(30) == openkai2::identity::Tag::tob &&
                on::effect_tag(31) == openkai2::identity::Tag::developer && on::effect_tag(34) == openkai2::identity::Tag::developer &&
                on::effect_tag(35) == openkai2::identity::Tag::developer &&
                on::effect_tag(37) == openkai2::identity::Tag::twitch &&
                on::effect_tag(39) == openkai2::identity::Tag::youtube &&
                on::effect_tag(41) == openkai2::identity::Tag::tob &&
                on::effect_tag(43) == openkai2::identity::Tag::developer &&
                on::effect_tag(44) == openkai2::identity::Tag::developer &&
                on::effect_tag(45) == openkai2::identity::Tag::developer &&
                on::effect_tag(46) == openkai2::identity::Tag::kick &&
                on::effect_tag(49) == openkai2::identity::Tag::kick &&
                on::effect_tag(50) == openkai2::identity::Tag::developer &&
                on::effect_tag(52) == openkai2::identity::Tag::twitch &&
                on::effect_tag(54) == openkai2::identity::Tag::youtube &&
                on::effect_tag(56) == openkai2::identity::Tag::tob &&
                !on::effect_tag(on::name_effect_count+1) && !on::effect_tag(0) &&
                on::tag_allows(openkai2::identity::Tag::kick,46) &&
                !on::tag_allows(openkai2::identity::Tag::kick,52) &&
                !on::tag_allows(openkai2::identity::Tag::tob,46) &&
                !on::tag_allows(openkai2::identity::Tag::twitch,35) &&
                !on::tag_allows(openkai2::identity::Tag::youtube,41) &&
                on::tag_allows(openkai2::identity::Tag::developer, 30) && on::tag_allows(openkai2::identity::Tag::developer, 6) &&
                !on::tag_allows(openkai2::identity::Tag::twitch, 1) && !on::tag_allows(openkai2::identity::Tag::youtube, 28) &&
                !on::tag_allows(openkai2::identity::Tag::twitch, 31) &&
                on::tag_effects(openkai2::identity::Tag::developer).size() == on::name_effect_count,
            "each tag owns its own name effects");
    require(on::valid_channel_link("https://www.twitch.tv/example") && on::valid_channel_link("https://youtu.be/abc_123") &&
                !on::valid_channel_link("http://www.twitch.tv/example") && !on::valid_channel_link("https://evil.example/") &&
                !on::valid_channel_link("https://www.twitch.tv/a b") && !on::valid_channel_link("https://www.twitch.tv/"),
            "only Twitch, YouTube and Kick links are shared");
    require(!on::parse_flair(owner.id, "1\t6\t[DEV] Biscuit\t" + forgedProof) && !on::parse_flair(owner.id, "1\t2\t[TTV] Bulma\t" + forgedProof),
            "an effect from another tag's set is refused");
    require(!on::parse_perks(owner.id, "1\t[TTV] Bulma\thttps://www.twitch.tv/x\t" + forgedProof) &&
                on::format_perks(owner, "https://www.twitch.tv/x").empty(),
            "channel links need a signed tag");
    require(!on::parse_flair(owner.id, "1\t1\t[DEV] Biscuit\t" + forgedProof), "a forged name effect is refused");
    require(!on::parse_flair(owner.id, "1\t43\t[DEV] Biscuit\t" + forgedProof) &&
                !on::parse_flair(owner.id, "1\t44\t[TTV] Bulma\t" + forgedProof),
            "developer-exclusive effects require a verified developer profile");
    require(!on::parse_flair(owner.id, "1\t1\tBulma\t" + forgedProof), "a name effect without the [DEV] tag is refused");
    require(!on::parse_flair(owner.id, "1\t0\t[DEV] Biscuit\t" + forgedProof) && !on::parse_flair(owner.id, "1\t00\t[DEV] Biscuit\t" + forgedProof),
            "a forged verified tag is refused");
    require(!on::parse_flair(owner.id, "1\t9\t[DEV] Biscuit\t" + forgedProof) && !on::parse_flair("bad", "1\t1\t[DEV] Biscuit\t" + forgedProof),
            "unknown name effects and bad ids are refused");
    auto tampered = payload;
    tampered[2] = tampered[2] == '1' ? '2' : '1';
    require(!on::parse_card(owner.id, tampered), "an edited card is refused");
    card.name_color = 0;
    card.picture = std::string(on::card_picture_limit + 1, 'x');
    const auto plain = on::parse_card(owner.id, on::format_card(owner, card));
    require(plain && plain->name_color == 0 && plain->picture.empty(), "oversized or unknown pictures are dropped");
    require(on::format_card(owner, card).size() < 600 && on::to_base64(std::string(on::card_picture_limit, 'x')).size() < 12100,
            "cards fit in one service packet");
    require(auto_delay(1) == 1 && auto_delay(60) <= 3 && auto_delay(150) >= 4 && auto_delay(100000) == max_delay,
            "input delay follows the ping");
}

void service_rooms_invites_passwords() {
    namespace on = openkai2::online;
    std::atomic<bool> stopping{false};
    std::atomic<uint16_t> servicePort{0};
    std::thread server([&] {
        openkai2::mqtt::serve(0, stopping, [&](uint16_t port) { servicePort = port; }, &on::allow_service_publish);
    });
    for (int i = 0; i < 300 && !servicePort; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    require(servicePort != 0, "service starts");
    const std::string service = "127.0.0.1:" + std::to_string(servicePort.load());
    auto wait_for = [](const std::function<bool()> &condition) {
        for (int i = 0; i < 500; ++i) {
            if (condition())
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return false;
    };

    on::Directory piccolo, krillin;
    std::string error;
    const auto piccoloProfile = on::make_profile(on::new_seed(), "Piccolo");
    const auto krillinProfile = on::make_profile(on::new_seed(), "Krillin");
    std::atomic<bool> received_message{false}, encrypted_on_wire{false};
    krillin.on_message([&](const on::DirectMessage &message) {
        received_message = message.peer==piccoloProfile.id && message.text=="Sparring at seven?" && message.unread;
    });
    piccolo.on_message([](const on::DirectMessage &) {});
    krillin.set_message_friends({piccoloProfile.id});
    require(piccolo.open(service, piccoloProfile, "0.1.67", error), "first launcher connects: " + error);
    require(krillin.open(service, krillinProfile, "0.1.67", error), "second launcher connects: " + error);
    require(piccolo.id() == piccoloProfile.id && piccolo.id().size() == 64, "players are known by their profile key");
    require(wait_for([&] { return piccolo.players().size() == 1 && krillin.players().size() == 1; }),
            "launchers see each other");
    require(krillin.players()[0].name == "Piccolo", "player names are shown");
    const auto now=int64_t(std::time(nullptr));
    const std::string match(64,'a');
    piccolo.set_activity({1,6,now,0,match});
    require(wait_for([&] {
        const auto activity=krillin.player(piccolo.id())->activity;
        return activity.game==1 && activity.scene==6 && activity.started==now && activity.match==match;
    }),"signed game activity did not reach the roster");
    piccolo.set_activity({});
    require(wait_for([&]{return krillin.player(piccolo.id())->activity.game==0;}),"ended session stayed visible");
    openkai2::mqtt::Client relayObserver;
    relayObserver.on_message([&](const std::string &, const std::string &payload) {
        encrypted_on_wire = payload.find("Sparring at seven?")==std::string::npos;
    });
    require(relayObserver.connect(service,"message-observer",{},error) &&
            relayObserver.subscribe(std::string(on::prefix)+"messages/#"), "relay observer connects");
    require(!piccolo.send_message(krillin.id(),"Sparring at seven?"),"only saved friends are messageable");
    piccolo.set_message_friends({krillin.id()});
    require(wait_for([&]{return piccolo.can_message(krillin.id());}),"a friend's verified encryption key becomes available");
    require(piccolo.send_message(krillin.id(),"Sparring at seven?").has_value() &&
            wait_for([&]{return received_message && encrypted_on_wire;}),"direct messages arrive without exposing text at the relay");
    relayObserver.close();
    {
        on::Card card;
        card.accent = 3;
        card.name_color = 0x10044ffu;
        card.tagline = "Special Beam Cannon";
        card.fighter = 7;
        card.name_effect = 41;
        card.picture = std::string("\x89PNG\r\n\x1a\n", 8) + std::string(4000, 'p');
        piccolo.set_card(card);
        require(wait_for([&] { const auto seen = krillin.card(piccolo.id()); return seen && seen->picture == card.picture; }),
                "a profile card with its picture reaches another launcher");
        require(krillin.flair(piccolo.id())==0,"A public card cannot spoof a tag effect");
        const auto first = krillin.card(piccolo.id())->revision;
        card.picture.clear();
        piccolo.set_card(card);
        require(wait_for([&] { const auto seen = krillin.card(piccolo.id()); return seen && seen->picture.empty() && seen->revision != first; }),
                "a changed card replaces the old one");
        on::Directory late;
        require(late.open(service, on::make_profile(on::new_seed(), "Yamcha"), "0.1.67", error), "a later launcher connects");
        require(wait_for([&] { const auto seen = late.card(piccolo.id()); return seen && seen->name_color == 0x10044ffu; }),
                "a launcher that connects later still sees the card");
        piccolo.set_card(std::nullopt);
        require(wait_for([&] { return !krillin.card(piccolo.id()); }), "a withdrawn card disappears");
        late.close();
        require(wait_for([&] { return piccolo.players().size() == 1 && krillin.players().size() == 1; }), "the later launcher leaves");
    }
    for(const std::string status:{"away","do not disturb","hosting","in a match","online"}) {
        piccolo.set_status(status);piccolo.set_status(status);
        require(wait_for([&]{const auto player=krillin.player(piccolo.id());return player && player->status==status;}),
                "signed profile availability reaches another launcher");
    }

    require(on::lookup_name(service, "P i c c o l o", krillinProfile.id, error) == on::NameState::taken,
            "a claimed name is taken for everyone else");
    require(on::lookup_name(service, "piccolo", piccoloProfile.id, error) == on::NameState::mine, "the owner keeps the name");
    require(on::lookup_name(service, "Freeza", krillinProfile.id, error) == on::NameState::free, "unclaimed names are free");
    require(on::lookup_name(service, "biscuit", krillinProfile.id, error) == on::NameState::taken,
            "the developer's name is reserved");
    {
        on::Directory copycat;
        const auto copy = on::make_profile(on::new_seed(), "PICCOLO");
        require(copycat.open(service, copy, "0.1.67", error), "a second profile with a taken name connects");
        require(copycat.name_taken(), "the second profile is told its name is taken");
        require(!copycat.send_friend(krillinProfile.id,on::FriendKind::request) &&
                !copycat.invite(krillinProfile.id,on::new_id(),{}),
                "a profile with a taken name cannot send friend requests or invites");
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        require(krillin.players().size() == 1, "a profile with a taken name does not appear online");
        openkai2::mqtt::Client thief;
        require(thief.connect(service, "thief", {}, error), "raw client connects");
        thief.publish(std::string(on::prefix) + "names/" + on::name_topic("Piccolo"),
                      on::format_name_claim(copy.seed, copy.id, "Piccolo"), true);
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        require(on::lookup_name(service, "Piccolo", piccoloProfile.id, error) == on::NameState::mine,
                "the service refuses to hand a name to someone else");
        const auto fake = on::make_profile(on::new_seed(), "Goku");
        on::Player pretend{fake.id, "Piccolo", "online", "0.1.67"};
        thief.publish(std::string(on::prefix) + "players/" + fake.id, on::format_player(fake, pretend), true);
        require(wait_for([&] { return krillin.players().size() == 2; }), "the impostor is listed");
        bool flagged = false;
        for (const auto &player : krillin.players())
            if (player.id == fake.id)
                flagged = player.impostor;
        require(flagged, "a player using someone else's name is flagged");
        thief.publish(std::string(on::prefix) + "players/" + fake.id, "", true);
        thief.close();
        require(wait_for([&] { return krillin.players().size() == 1; }), "the impostor leaves");
    }
    std::mutex inviteMutex;
    std::optional<on::Invite> received;
    krillin.on_invite([&](const on::Invite &invite) {
        std::lock_guard lock(inviteMutex);
        received = invite;
    });

    FakeMachine hostMachine{true}, guestMachine{false};
    Options hostOptions;
    hostOptions.port = 0;
    hostOptions.identity = "same";
    hostOptions.name = "Piccolo";
    hostOptions.password = "kame";
    hostOptions.lobby = service;
    hostOptions.listed = true;
    hostOptions.upnp = false;
    hostOptions.address = "127.0.0.1";
    hostOptions.room = "Lookout";
    hostOptions.room_id = on::new_id();
    hostOptions.invite_token = "f00dfeedcafe1234";
    hostOptions.version = "0.1.67";
    Session host(hostOptions, hostMachine.bind());
    host.start();
    require(wait_for([&] { return krillin.room(hostOptions.room_id).has_value(); }), "the room is listed");
    const auto room = *krillin.room(hostOptions.room_id);
    require(room.name == "Lookout" && room.host == "Piccolo" && room.locked && room.port == host.listening_port(),
            "room details are listed");
    require(piccolo.invite(krillin.id(), room.id, "f00dfeedcafe1234"), "invite sent");
    require(wait_for([&] {
                std::lock_guard lock(inviteMutex);
                return received.has_value();
            }),
            "the invite arrives");
    {
        std::lock_guard lock(inviteMutex);
        require(received->from_name == "Piccolo" && received->room_id == room.id && received->from_id == piccolo.id() &&
                    received->token == "f00dfeedcafe1234",
                "the invite names the sender, room and token");
    }
    const auto ping = probe_room(room.address, room.port, 2000);
    require(ping.has_value(), "the room answers a ping");
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    require(host.status().phase == Phase::connecting && host.status().message.find("could not join") == std::string::npos,
            "a ping does not disturb the host");

    Options guestOptions;
    guestOptions.host = false;
    guestOptions.address = room.address;
    guestOptions.port = room.port;
    guestOptions.identity = "same";
    guestOptions.name = "Krillin";
    guestOptions.password = "wrong";
    {
        Session guest(guestOptions, guestMachine.bind());
        guest.start();
        require(wait_for([&] { return guest.status().phase == Phase::ended; }), "a wrong password ends the attempt");
        require(guest.status().message == "Wrong room password", "wrong password message: " + guest.status().message);
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    require(host.status().phase == Phase::connecting, "the host keeps waiting after a refused player");
    require(krillin.room(room.id).has_value(), "the room stays listed");

    guestOptions.password = "f00dfeedcafe1234";
    Session guest(guestOptions, guestMachine.bind());
    guest.start();
    require(wait_for([&] { return host.status().phase != Phase::connecting; }), "the right password joins");
    require(host.status().opponent == "Krillin" && guest.status().opponent == "Piccolo", "names are exchanged");
    require(host.status().delay >= 1 && host.status().delay == guest.status().delay, "both use the same delay");
    require(wait_for([&] { return !krillin.room(room.id).has_value(); }), "a full room leaves the list");
    guest.stop();
    host.stop();
    std::mutex friendMutex;
    std::vector<on::FriendMessage> toKrillin, toPiccolo;
    krillin.on_friend([&](const on::FriendMessage &message) {
        std::lock_guard lock(friendMutex);
        toKrillin.push_back(message);
    });
    piccolo.on_friend([&](const on::FriendMessage &message) {
        std::lock_guard lock(friendMutex);
        toPiccolo.push_back(message);
    });
    require(piccolo.send_friend(krillin.id(), on::FriendKind::request), "friend request sent");
    require(wait_for([&] {
                std::lock_guard lock(friendMutex);
                return !toKrillin.empty();
            }),
            "the friend request arrives");
    {
        std::lock_guard lock(friendMutex);
        require(toKrillin[0].kind == on::FriendKind::request && toKrillin[0].from_id == piccolo.id() &&
                    toKrillin[0].from_name == "Piccolo",
                "the request names its sender");
    }
    krillin.clear_friend(piccolo.id());
    require(krillin.send_friend(piccolo.id(), on::FriendKind::accept), "friend request accepted");
    require(wait_for([&] {
                std::lock_guard lock(friendMutex);
                return !toPiccolo.empty() && toPiccolo.back().kind == on::FriendKind::accept;
            }),
            "the acceptance arrives");

    openkai2::mqtt::Client forger;
    require(forger.connect(service, "forger", {}, error), "raw client connects");
    const auto fake = on::make_profile(on::new_seed(), "Goku");
    on::Player impostor{piccolo.id(), "Piccolo", "online", "0.1.67"};
    forger.publish(std::string(on::prefix) + "players/" + krillin.id(), on::format_player(fake, impostor), true);
    on::FriendMessage stolen;
    stolen.from_id = piccolo.id();
    stolen.from_name = "Piccolo";
    stolen.nonce = on::new_id();
    forger.publish(std::string(on::prefix) + "friends/" + krillin.id() + "/" + piccolo.id(),
                   on::format_friend(fake, stolen, krillin.id()), true);
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    {
        std::lock_guard lock(friendMutex);
        require(toKrillin.size() == 1, "a forged friend request is ignored");
    }
    require(krillin.players().size() == 1 && krillin.players()[0].name == "Piccolo", "forged presence is ignored");
    forger.close();

    krillin.close();
    require(piccolo.send_friend(krillinProfile.id, on::FriendKind::request), "request to an offline player");
    on::Directory later;
    std::vector<on::FriendMessage> waiting;
    std::mutex laterMutex;
    later.on_friend([&](const on::FriendMessage &message) {
        std::lock_guard lock(laterMutex);
        waiting.push_back(message);
    });
    require(later.open(service, krillinProfile, "0.1.67", error), "the player comes back online");
    require(wait_for([&] {
                std::lock_guard lock(laterMutex);
                return !waiting.empty();
            }),
            "a request sent while offline is delivered later");
    later.close();
    piccolo.close();
    stopping = true;
    server.join();
}

struct RollbackMachine : FakeMachine {
    std::map<uint64_t, std::pair<uint64_t, uint64_t>> snapshots;
    std::atomic<bool> restored{false};
    uint64_t restores = 0;
    std::chrono::microseconds period{16667};
    uint64_t corruptAfter = 0;

    Machine bindRollback() {
        Machine machine = bind();
        machine.capture = [this](uint64_t at) {
            snapshots[at] = {tick.load(), sum};
            while (snapshots.size() > max_prediction + 4u)
                snapshots.erase(snapshots.begin());
        };
        machine.restore = [this](uint64_t at) {
            const auto found = snapshots.find(at);
            if (found == snapshots.end())
                return false;
            tick = found->second.first;
            sum = found->second.second;
            snapshots.erase(snapshots.upper_bound(at), snapshots.end());
            restored = true;
            ++restores;
            return true;
        };
        machine.replaying = [](bool) {};
        machine.forget = [this] { snapshots.clear(); };
        return machine;
    }
};

RollbackStats rollback_match(std::chrono::microseconds guestPeriod, uint64_t frames, RollbackStats *hostOut, uint64_t guestCorruptAfter = 0) {
    RollbackMachine hostMachine, guestMachine;
    guestMachine.period = guestPeriod;
    guestMachine.corruptAfter = guestCorruptAfter;
    hostMachine.host = true;
    guestMachine.host = false;
    hostMachine.tick = 300;
    guestMachine.tick = 12;
    Options hostOptions;
    hostOptions.host = true;
    hostOptions.port = 0;
    hostOptions.name = "Goku";
    hostOptions.identity = "build:disc";
    hostOptions.lag_ms = 40;
    Session host(hostOptions, hostMachine.bindRollback());
    host.start();
    for (int i = 0; i < 200 && !host.listening_port(); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    require(host.listening_port() != 0, "rollback host listens");
    Options guestOptions = hostOptions;
    guestOptions.host = false;
    guestOptions.address = "127.0.0.1";
    guestOptions.port = host.listening_port();
    guestOptions.name = "Vegeta";
    Session guest(guestOptions, guestMachine.bindRollback());
    guest.start();

    auto play = [frames](Session &session, RollbackMachine &machine, bool &ok, uint64_t &began) {
        ok = false;
        auto next = std::chrono::steady_clock::now();
        for (int step = 0; step < 60000; ++step) {
            const auto status = session.status();
            if (status.phase == Phase::ended)
                return;
            Input port0{}, port1{};
            if (!session.inputs(port0, port1) && session.status().phase == Phase::ended)
                return;
            if (status.phase == Phase::playing) {
                if (!began)
                    began = machine.tick;
                machine.seen[machine.tick] = {port0, port1};
                machine.sum = machine.sum * 31 + port0[0] * 7 + port1[0];
                if (machine.corruptAfter && machine.tick == began + machine.corruptAfter)
                    machine.sum ^= 0x5555;
            }
            session.state_point();
            if (status.phase == Phase::playing && machine.tick >= began + frames && !session.rolling_back()) {
                ok = true;
                return;
            }
            ++machine.tick;
            if (status.phase != Phase::playing) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                next = std::chrono::steady_clock::now();
            } else if (!session.rolling_back()) {
                next += machine.period;
                if (const auto now = std::chrono::steady_clock::now(); now - next > machine.period)
                    next = now;
                std::this_thread::sleep_until(next);
            }
        }
    };
    bool hostOk = false, guestOk = false;
    uint64_t hostBegan = 0, guestBegan = 0;
    std::thread hostThread([&] { play(host, hostMachine, hostOk, hostBegan); });
    std::thread guestThread([&] { play(guest, guestMachine, guestOk, guestBegan); });
    hostThread.join();
    guestThread.join();
    const auto hostStatus = host.status(), guestStatus = guest.status();
    require(hostOk && guestOk, "both rollback players finish: " + hostStatus.message + " / " + guestStatus.message);
    require(hostStatus.delay <= rollback_delay && guestStatus.delay == hostStatus.delay,
            "rollback uses a short input delay: " + std::to_string(hostStatus.delay));
    const auto hostStats = host.rollback_stats(), guestStats = guest.rollback_stats();
    std::cout << "rollback host predicted=" << hostStats.predicted << " mispredicted=" << hostStats.mispredicted
              << " rollbacks=" << hostStats.rollbacks << " replayed=" << hostStats.replayed << " longest=" << hostStats.longest
              << " stalls=" << hostStats.stalls << " waits=" << hostStats.waits << "; guest predicted=" << guestStats.predicted
              << " mispredicted=" << guestStats.mispredicted << " rollbacks=" << guestStats.rollbacks
              << " longest=" << guestStats.longest << " stalls=" << guestStats.stalls << " waits=" << guestStats.waits << '\n';
    require(hostStats.mispredicted > 10 && guestStats.mispredicted > 10 && hostStats.rollbacks > 10 && guestStats.rollbacks > 10,
            "late inputs were predicted wrongly and corrected");
    require(hostStats.longest <= max_prediction + 1u && guestStats.longest <= max_prediction + 1u, "rollbacks stay within the window");
    require(std::max(hostStatus.rollback_frames, guestStatus.rollback_frames) > 0 &&
                hostStatus.rollback_frames <= max_prediction + 1u && guestStatus.rollback_frames <= max_prediction + 1u,
            "the online bar reports the recent rollback depth");
    const uint64_t settled = hostBegan + frames - 30;
    size_t compared = 0, pressed0 = 0, pressed1 = 0;
    for (const auto &[tick, inputs] : hostMachine.seen) {
        if (tick > settled)
            continue;
        const auto found = guestMachine.seen.find(tick);
        require(found != guestMachine.seen.end(), "both players played frame " + std::to_string(tick));
        require(found->second.first == inputs.first && found->second.second == inputs.second,
                "after rollback both players used the same inputs at frame " + std::to_string(tick));
        ++compared;
        pressed0 += inputs.first[0] != 0xff;
        pressed1 += inputs.second[0] != 0xff;
    }
    require(compared >= frames - 40, "rollback frames compared: " + std::to_string(compared));
    require(pressed0 > 50 && pressed1 > 30, "both players' presses survive rollback");
    require(!hostStatus.desynced && !guestStatus.desynced, "rollback reports no desync");
    host.stop();
    guest.stop();
    if (hostOut)
        *hostOut = hostStats;
    return guestStats;
}

void rollback_corrects_late_inputs() { rollback_match(std::chrono::microseconds(16667), 720, nullptr); }

void desync_recovers_with_a_fresh_state() {
    RollbackStats host;
    const auto guest = rollback_match(std::chrono::microseconds(16667), 900, &host, 300);
    require(host.resyncs == 1 && guest.resyncs == 1, "an out-of-sync match recovered once from the host's state: host " +
                                                         std::to_string(host.resyncs) + " guest " + std::to_string(guest.resyncs));
}

void time_sync_slows_the_faster_player() {
    RollbackStats host;
    const auto guest = rollback_match(std::chrono::microseconds(15800), 900, &host);
    require(guest.waits > 0 && guest.waited > 0, "the faster player waited for the slower one");
    require(host.waits <= guest.waits, "the slower player did not wait more than the faster one");
    require(guest.stalls <= 10, "time sync kept the faster player from stalling: " + std::to_string(guest.stalls));
}

void spectators_watch_a_rollback_match() {
    RollbackMachine hostMachine, guestMachine;
    hostMachine.host = true;
    guestMachine.host = false;
    hostMachine.tick = 300;
    guestMachine.tick = 12;
    Options hostOptions;
    hostOptions.host = true;
    hostOptions.port = 0;
    hostOptions.name = "Goku";
    hostOptions.identity = "build:disc";
    hostOptions.lag_ms = 40;
    Session host(hostOptions, hostMachine.bindRollback());
    host.start();
    for (int i = 0; i < 200 && !host.listening_port(); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    require(host.listening_port() != 0, "spectated host listens");
    Options early = hostOptions;
    early.host = false;
    early.spectate = true;
    early.address = "127.0.0.1";
    early.port = host.listening_port();
    early.name = "Early";
    FakeMachine earlyMachine;
    earlyMachine.host = false;
    {
        Session waiting(early, earlyMachine.bind());
        waiting.start();
        for (int i = 0; i < 300 && waiting.status().phase != Phase::ended; ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        require(waiting.status().message.find("has not started") != std::string::npos,
                "a spectator is told the match has not started: " + waiting.status().message);
        waiting.stop();
    }
    Options guestOptions = hostOptions;
    guestOptions.host = false;
    guestOptions.address = "127.0.0.1";
    guestOptions.port = host.listening_port();
    guestOptions.name = "Vegeta";
    Session guest(guestOptions, guestMachine.bindRollback());
    guest.start();

    constexpr uint64_t frames = 900;
    std::map<uint64_t, uint64_t> hostSums;
    std::atomic<uint64_t> hostAt{0};
    auto play = [frames](Session &session, RollbackMachine &machine, bool &ok, uint64_t &began, std::map<uint64_t, uint64_t> *sums,
                         std::atomic<uint64_t> *at) {
        ok = false;
        auto next = std::chrono::steady_clock::now();
        for (int step = 0; step < 60000; ++step) {
            const auto status = session.status();
            if (status.phase == Phase::ended)
                return;
            Input port0{}, port1{};
            if (!session.inputs(port0, port1) && session.status().phase == Phase::ended)
                return;
            if (status.phase == Phase::playing) {
                if (!began)
                    began = machine.tick;
                machine.seen[machine.tick] = {port0, port1};
                machine.sum = machine.sum * 31 + port0[0] * 7 + port1[0];
                if (sums)
                    (*sums)[machine.tick] = machine.sum;
            }
            session.state_point();
            if (at && began)
                *at = machine.tick - began;
            if (status.phase == Phase::playing && machine.tick >= began + frames && !session.rolling_back()) {
                ok = true;
                return;
            }
            ++machine.tick;
            if (status.phase != Phase::playing) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                next = std::chrono::steady_clock::now();
            } else if (!session.rolling_back()) {
                next += machine.period;
                if (const auto now = std::chrono::steady_clock::now(); now - next > machine.period)
                    next = now;
                std::this_thread::sleep_until(next);
            }
        }
    };
    bool hostOk = false, guestOk = false;
    uint64_t hostBegan = 0, guestBegan = 0;
    std::thread hostThread([&] { play(host, hostMachine, hostOk, hostBegan, &hostSums, &hostAt); });
    std::thread guestThread([&] { play(guest, guestMachine, guestOk, guestBegan, nullptr, nullptr); });

    for (int i = 0; i < 2000 && hostAt.load() < 150; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    Options wrong = early;
    wrong.identity = "other:disc";
    FakeMachine wrongMachine;
    wrongMachine.host = false;
    std::string wrongMessage;
    {
        Session refused(wrong, wrongMachine.bind());
        refused.start();
        for (int i = 0; i < 300 && refused.status().phase != Phase::ended; ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        wrongMessage = refused.status().message;
        refused.stop();
    }
    Options watcherOptions = early;
    watcherOptions.name = "Krillin";
    FakeMachine watcherMachine;
    watcherMachine.host = false;
    watcherMachine.tick = 5;
    Session watcher(watcherOptions, watcherMachine.bind());
    watcher.start();
    std::map<uint64_t, uint64_t> watcherSums;
    uint64_t watcherFirst = 0;
    unsigned shownSpectators = 0;
    Status watched{};
    std::thread watcherThread([&] {
        for (int step = 0; step < 200000; ++step) {
            const auto status = watcher.status();
            if (status.phase == Phase::ended)
                return;
            Input port0{}, port1{};
            const bool got = watcher.inputs(port0, port1);
            if (status.phase == Phase::playing && got) {
                if (!watcherFirst)
                    watcherFirst = watcherMachine.tick;
                watcherMachine.seen[watcherMachine.tick] = {port0, port1};
                watcherMachine.sum = watcherMachine.sum * 31 + port0[0] * 7 + port1[0];
                watcherSums[watcherMachine.tick] = watcherMachine.sum;
                watched = status;
            }
            watcher.state_point();
            ++watcherMachine.tick;
            if (status.phase != Phase::playing)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            shownSpectators = std::max(shownSpectators, host.status().spectators);
        }
    });
    hostThread.join();
    guestThread.join();
    const auto hostStatus = host.status(), guestStatus = guest.status();
    host.stop();
    guest.stop();
    watcherThread.join();
    const auto endStatus = watcher.status();
    const auto watcherStats = watcher.rollback_stats();
    watcher.stop();
    require(hostOk && guestOk, "spectated players finish: " + hostStatus.message + " / " + guestStatus.message);
    require(wrongMessage.find("different OpenKai2 build") != std::string::npos,
            "a spectator with another build is refused: " + wrongMessage);
    require(watched.watching && watched.opponent == "Goku vs Vegeta", "the spectator sees who is playing: " + watched.opponent);
    require(shownSpectators == 1, "the host counts one spectator: " + std::to_string(shownSpectators));
    require(endStatus.message == "The match ended", "the spectator is told the match ended: " + endStatus.message);
    require(!watched.desynced, "the spectator stays in sync");
    const uint64_t settled = hostBegan + frames - 30;
    size_t compared = 0, pressed0 = 0, pressed1 = 0;
    for (const auto &[tick, inputs] : watcherMachine.seen) {
        if (tick > settled)
            continue;
        const auto found = hostMachine.seen.find(tick);
        require(found != hostMachine.seen.end(), "the host played watched frame " + std::to_string(tick));
        require(found->second == inputs, "the spectator saw the host's confirmed inputs at frame " + std::to_string(tick));
        require(hostSums.at(tick) == watcherSums.at(tick), "the spectator's game matches the host at frame " + std::to_string(tick));
        ++compared;
        pressed0 += inputs.first[0] != 0xff;
        pressed1 += inputs.second[0] != 0xff;
    }
    std::cout << "spectator watched " << compared << " frames from frame " << (watcherFirst - hostBegan) << " of the match\n";
    require(compared >= 400, "the spectator watched most of the match: " + std::to_string(compared));
    require(watcherStats.checks >= 3 && watcherStats.resyncs == 0,
            "the spectator compared its game with the host's: " + std::to_string(watcherStats.checks) + " checks");
    require(pressed0 > 20 && pressed1 > 20, "the spectator saw both players press buttons");
}

void listed_rooms_stay_watchable_in_a_match() {
    namespace on = openkai2::online;
    std::atomic<bool> stopping{false};
    std::atomic<uint16_t> servicePort{0};
    std::thread server([&] {
        openkai2::mqtt::serve(0, stopping, [&](uint16_t port) { servicePort = port; }, &on::allow_service_publish);
    });
    for (int i = 0; i < 300 && !servicePort; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    require(servicePort != 0, "service starts");
    const std::string service = "127.0.0.1:" + std::to_string(servicePort.load());
    auto wait_for = [](const std::function<bool()> &condition) {
        for (int i = 0; i < 500; ++i) {
            if (condition())
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return false;
    };
    on::Directory viewer;
    std::string error;
    require(viewer.open(service, on::make_profile(on::new_seed(), "Yamcha"), "test", error), "viewer connects: " + error);
    auto listed = [&](bool playing) {
        const auto rooms = viewer.rooms();
        return rooms.size() == 1 && rooms[0].playing == playing && rooms[0].host == "Goku" && rooms[0].address == "127.0.0.1";
    };
    {
        RoomOptions hostOptions;
        hostOptions.port = 0;
        hostOptions.name = "Goku";
        hostOptions.version = "test";
        hostOptions.upnp = false;
        hostOptions.listed = true;
        hostOptions.lobby = service;
        hostOptions.address = "127.0.0.1";
        hostOptions.room_id = on::new_id();
        Room host(hostOptions);
        host.start();
        require(wait_for([&] { return listed(false); }), "a waiting room is listed as open");
        RoomOptions guestOptions;
        guestOptions.host = false;
        guestOptions.address = "127.0.0.1";
        guestOptions.port = host.status().port;
        guestOptions.name = "Vegeta";
        guestOptions.version = "test";
        Room guest(guestOptions);
        guest.start();
        require(wait_for([&] { return guest.status().phase == RoomPhase::ready && host.status().phase == RoomPhase::ready; }),
                "the guest gets in: " + guest.status().message);
        require(wait_for([&] { return listed(true); }), "a room stays listed as in a match once both players are in");
        require(viewer.rooms()[0].port == host.status().port, "the listing keeps the host's port for spectators");
    }
    require(wait_for([&] { return viewer.rooms().empty(); }), "the listing goes away when the host's room closes");
    viewer.close();
    stopping = true;
    server.join();
}

void room_checks_before_launch() {
    auto wait = [](Room &room) {
        for (int i = 0; i < 400; ++i) {
            const auto status = room.status();
            if (status.phase == RoomPhase::ready || status.phase == RoomPhase::failed)
                return status;
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
        return room.status();
    };
    RoomOptions hostOptions;
    hostOptions.port = 7450;
    hostOptions.name = "Goku";
    hostOptions.password = "kame";
    hostOptions.version = "test";
    hostOptions.upnp = false;
    openkai2::net::Socket blocker = openkai2::net::Socket::listen(7450);
    Room host(hostOptions);
    host.start();
    uint16_t port = 0;
    for (int i = 0; i < 200 && !(port = host.status().port); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    require(port != 0 && port != 7450, "a busy port is skipped");
    auto join = [&](const std::string &password, const std::string &version) {
        RoomOptions options;
        options.host = false;
        options.address = "127.0.0.1";
        options.port = port;
        options.name = "Vegeta";
        options.password = password;
        options.version = version;
        auto room = std::make_unique<Room>(options);
        room->start();
        return room;
    };
    require(probe_room("127.0.0.1", port, 2000).has_value(), "an open room answers ping probes");
    auto wrong = join("nope", "test");
    require(wait(*wrong).message == "Wrong room password", "a wrong password is refused: " + wrong->status().message);
    auto old = join("kame", "old");
    require(wait(*old).message.find("same version") != std::string::npos, "another version is refused");
    {
        RoomOptions open = hostOptions;
        open.password.clear();
        open.port = 7460;
        Room openRoom(open);
        openRoom.start();
        uint16_t openPort = 0;
        for (int i = 0; i < 200 && !(openPort = openRoom.status().port); ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        RoomOptions visitor;
        visitor.host = false;
        visitor.address = "127.0.0.1";
        visitor.port = openPort;
        visitor.name = "Krillin";
        visitor.version = "test";
        Room joiner(visitor);
        joiner.start();
        require(wait(joiner).phase == RoomPhase::ready, "a room without a password lets players in: " + joiner.status().message);
    }
    {
        RoomOptions restricted=hostOptions;
        restricted.port=0;
        restricted.invitation_required=true;
        restricted.invite_token="test-invitation";
        Room privateRoom(restricted);
        privateRoom.start();
        const auto publicPort=port;
        for (int i=0;i<200 && !(port=privateRoom.status().port);++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        require(port!=0,"invitation-only room did not open");
        auto ordinary=join("kame","test");
        require(wait(*ordinary).message=="This room requires a match invitation","room password bypassed invitation requirement");
        require(privateRoom.rotate_invite_token("replacement-invitation"),"could not revoke a waiting host's invitations");
        auto revoked=join(restricted.invite_token,"test");
        require(wait(*revoked).message=="This room requires a match invitation","old invitation remained usable");
        require(privateRoom.status().refused_admissions==2,"room did not count the refused admission attempts");
        auto invited=join("replacement-invitation","test");
        require(wait(*invited).phase==RoomPhase::ready,"invited player could not enter a restricted room");
        require(!privateRoom.rotate_invite_token("late-rotation"),"invitation rotated during an admitted match");
        require(!privateRoom.request_close_waiting(),"waiting-room moderation ended an admitted match");
        port=publicPort;
    }
    auto guest = join("kame", "test");
    const auto joined = wait(*guest), hosted = wait(host);
    require(joined.phase == RoomPhase::ready && hosted.phase == RoomPhase::ready,
            "both players are checked: " + joined.message + " / " + hosted.message);
    require(joined.key == hosted.key && joined.key.size() == 32, "both get the same session key");
    require(joined.delay == hosted.delay && joined.delay >= 1, "both use the same delay");
    require(joined.opponent == "Goku" && hosted.opponent == "Vegeta", "both see each other");
    host.stop();
    openkai2::net::Socket again = openkai2::net::Socket::listen(port);
    require(again.valid(), "the game can reuse the room's port");
}

void unreachable_hosts_time_out() {
    std::string error;
    const auto began = std::chrono::steady_clock::now();
    auto socket = openkai2::net::Socket::connect("10.255.255.1", 9, error, 300);
    const auto waited = std::chrono::steady_clock::now() - began;
    require(!socket.valid(), "an unreachable address does not connect");
    require(waited < std::chrono::seconds(3), "connecting to an unreachable address gives up on time");
    openkai2::net::Socket listener = openkai2::net::Socket::listen(0);
    auto local = openkai2::net::Socket::connect("127.0.0.1", listener.local_port(), error, 300);
    require(local.valid(), "a listening local port still connects: " + error);
}

void direct_link_on_one_machine() {
    auto listener = openkai2::net::Socket::listen(0);
    std::string error;
    auto first = openkai2::net::Socket::connect("127.0.0.1", listener.local_port(), error);
    openkai2::net::Socket second;
    for (int i = 0; i < 100 && !second.valid(); ++i)
        second = listener.accept(20);
    require(first.valid() && second.valid(), "direct link control sockets connect");
    SocketLink controlA(first), controlB(second);
    std::unique_ptr<RelayLink> linkA, linkB;
    std::string routeA, routeB;
    std::thread other([&] { linkB = direct_link(controlB, routeB); });
    linkA = direct_link(controlA, routeA);
    other.join();
    require(linkA && linkB, "both sides agree on a direct link: " + routeA + " / " + routeB);
    std::vector<uint8_t> sent(200000), back(sent.size()), reply(sent.size());
    for (size_t i = 0; i < sent.size(); ++i)
        sent[i] = uint8_t(i * 13u + 5u);
    bool wrote = false, read = false;
    std::thread writer([&] { wrote = linkA->send_all(sent.data(), sent.size()); });
    read = linkB->receive_all(back.data(), back.size());
    writer.join();
    require(wrote && read && back == sent, "a direct link delivers every byte in order");
    std::thread answer([&] { wrote = linkB->send_all(sent.data(), sent.size()); });
    read = linkA->receive_all(reply.data(), reply.size());
    answer.join();
    require(wrote && read && reply == sent, "a direct link works both ways");
    linkA->close();
    linkB->close();
}

void relay_through_service() {
    namespace on = openkai2::online;
    std::atomic<bool> stopping{false};
    std::atomic<uint16_t> servicePort{0};
    std::thread server([&] {
        openkai2::mqtt::serve(0, stopping, [&](uint16_t port) { servicePort = port; }, &on::allow_service_publish);
    });
    for (int i = 0; i < 300 && !servicePort; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    struct Stop {
        std::atomic<bool> &flag;
        std::thread &thread;
        ~Stop() {
            flag = true;
            if (thread.joinable())
                thread.join();
        }
    } stopServer{stopping, server};
    require(servicePort != 0, "relay service starts");
    const std::string service = "127.0.0.1:" + std::to_string(servicePort.load());
    {
        RelayLink a, b;
        std::string error;
        require(a.open(service, "0123456789abcdef", 'a', error) && b.open(service, "0123456789abcdef", 'b', error),
                "relay links open: " + error);
        std::vector<uint8_t> sent(3u << 20u), got(sent.size());
        for (size_t i = 0; i < sent.size(); ++i)
            sent[i] = uint8_t((i * 2654435761u) >> 13u);
        bool wrote = false;
        std::thread writer([&] { wrote = a.send_all(sent.data(), sent.size()); });
        const bool read = b.receive_all(got.data(), got.size());
        writer.join();
        require(wrote && read, "relay sends and receives");
        require(got == sent, "relay delivers every byte in order");
        b.send_text("back\n");
        std::string line;
        require(a.receive_line(line, 16, 5000) && line == "back", "relay works both ways");
    }
    RoomOptions hostOptions;
    hostOptions.port = 7470;
    hostOptions.name = "Goku";
    hostOptions.version = "test";
    hostOptions.upnp = false;
    hostOptions.listed = true;
    hostOptions.address = "relay";
    hostOptions.lobby = service;
    hostOptions.room_id = on::new_id();
    Room host(hostOptions);
    host.start();
    for (int i = 0; i < 400 && host.status().phase != RoomPhase::waiting; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    require(host.status().phase == RoomPhase::waiting, "relay host waits: " + host.status().message);
    RoomOptions joinOptions;
    joinOptions.host = false;
    joinOptions.address = "relay";
    joinOptions.name = "Vegeta";
    joinOptions.version = "test";
    joinOptions.lobby = service;
    joinOptions.room_id = hostOptions.room_id;
    Room guest(joinOptions);
    guest.start();
    for (int i = 0; i < 1500; ++i) {
        const auto guestPhase = guest.status().phase, hostPhase = host.status().phase;
        if (guestPhase == RoomPhase::failed || hostPhase == RoomPhase::failed ||
            (guestPhase == RoomPhase::ready && hostPhase == RoomPhase::ready))
            break;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    const auto joined = guest.status(), hosted = host.status();
    require(joined.phase == RoomPhase::ready && joined.relayed && joined.local_port != 0,
            "the guest joins through the relay: " + joined.message + " / host: " + hosted.message);
    require(hosted.phase == RoomPhase::ready && hosted.relayed && joined.key == hosted.key,
            "the host accepts the relayed guest: " + hosted.message);
    auto hostGame = openkai2::net::Socket::listen(hosted.port);
    std::string error;
    auto guestGame = openkai2::net::Socket::connect("127.0.0.1", joined.local_port, error);
    require(guestGame.valid(), "the guest game reaches its local bridge");
    openkai2::net::Socket hostSide;
    for (int i = 0; i < 400 && !hostSide.valid(); ++i)
        hostSide = hostGame.accept(25);
    std::vector<uint8_t> payload(200000);
    for (size_t i = 0; i < payload.size(); ++i)
        payload[i] = uint8_t(i * 7u);
    require(guestGame.send_all(payload.data(), payload.size()), "the guest game sends");
    for (int i = 0; i < 400 && !hostSide.valid(); ++i)
        hostSide = hostGame.accept(25);
    require(hostSide.valid(), "the host bridge reaches the host game");
    std::vector<uint8_t> arrived(payload.size());
    require(hostSide.readable(10000) && hostSide.receive_all(arrived.data(), arrived.size()) && arrived == payload,
            "match data crosses the relay to the host");
    require(hostSide.send_all(payload.data(), 1000) && guestGame.readable(10000) &&
                guestGame.receive_all(arrived.data(), 1000) && std::equal(arrived.begin(), arrived.begin() + 1000, payload.begin()),
            "match data crosses the relay to the guest");
    guestGame.close();
    hostSide.close();
    guest.stop();
    host.stop();
}

int main() {
    try {
        compression_round_trip();
        snapshot_round_trip();
        two_players_stay_in_step();
        rollback_corrects_late_inputs();
        time_sync_slows_the_faster_player();
        desync_recovers_with_a_fresh_state();
        spectators_watch_a_rollback_match();
        room_checks_before_launch();
        listed_rooms_stay_watchable_in_a_match();
        unreachable_hosts_time_out();
        direct_link_on_one_machine();
        relay_through_service();
        wrong_build_is_refused();
        wrong_version_is_refused();
        name_rules();
        service_format();
        service_rooms_invites_passwords();
    } catch (const std::exception &error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
    std::cout << "netplay tests passed\n";
    return 0;
}
