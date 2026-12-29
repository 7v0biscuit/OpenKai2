// SPDX-License-Identifier: GPL-3.0-only
#include "fight_bridge.h"
#include "fight_link.h"
#include "input_bindings.h"
#include "story_host.h"
#include <array>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace openkai2::fight_link;

namespace {
void require(bool passed, const std::string &message) {
    if (!passed)
        throw std::runtime_error(message);
}

std::string line(std::string text) {
    if (!text.empty() && text.back() == '\n') text.pop_back();
    return text;
}

void fights_round_trip() {
    Fight fight;
    fight.id = 42;
    fight.stage = 7;
    fight.sides[0] = {0, 1, 0, 3000.0f, {12, 340, 7}};
    fight.sides[1] = {18, 0, -1, 2500.0f, {}};
    const auto text = format(fight);
    require(text == "fight id=42 stage=7 a=0/1/0/3000/12.340.7 b=18/0/-1/2500/-\n", "fight text: " + text);
    const auto back = parse_fight(line(text));
    require(back.has_value(), "fight parses");
    require(back->id == 42 && back->stage == 7, "fight header");
    require(back->sides[0].character == 0 && back->sides[0].costume == 1 && back->sides[0].pad == 0, "left fighter");
    require(back->sides[0].health == 3000.0f && back->sides[0].skills == std::vector<int16_t>{12, 340, 7}, "left skills");
    require(back->sides[1].character == 18 && back->sides[1].pad == -1 && back->sides[1].skills.empty(), "right fighter");
}

void outcomes_round_trip() {
    const Outcome outcome{9, 1, {0.0f, 1234.4f}, {3000.0f, 4000.0f}};
    const auto text = format(outcome);
    require(text == "outcome id=9 winner=1 health=0/1234 limit=3000/4000\n", "outcome text: " + text);
    const auto back = parse_outcome(line(text));
    require(back && back->id == 9 && back->winner == 1 && back->health[1] == 1234.0f && back->limit[1] == 4000.0f, "outcome parses");
    require(parse_outcome("outcome id=3 winner=-1")->winner == -1, "draw parses");
}

void rejects_bad_lines() {
    require(!parse_fight("fight id=1 stage=2 a=0/0/0/3000/-"), "missing side");
    require(!parse_fight("fight id=1 stage=2 a=0/0/0/3000/- b=300/0/0/3000/-"), "character range");
    require(!parse_fight("fight id=1 stage=2 a=0/0/2/3000/- b=1/0/0/3000/-"), "pad range");
    require(!parse_fight("fight id=1 stage=2 a=0/0/0/3000/1.2.3.4.5.6.7.8 b=1/0/0/3000/-"), "too many skills");
    require(!parse_fight("fight id=1 stage=x a=0/0/0/3000/- b=1/0/0/3000/-"), "stage number");
    require(!parse_fight("fight id=1 stage=2 a=0/0/0/3000/- b=1/0/0/3000/- extra"), "stray word");
    require(!parse_fight("outcome id=1 winner=0"), "wrong kind");
    require(!parse_outcome("outcome id=1 winner=2"), "winner range");
    require(!parse_outcome("outcome winner=0"), "outcome id");
    require(!parse_outcome("outcome id=1 winner=0 health=-5/2"), "negative health");
}

void bridge_maps_requests() {
    using namespace openkai2::fight_bridge;
    std::array<uint8_t, request_bytes> request{};
    uint8_t *left = request.data() + request_header_bytes, *right = left + request_side_bytes;
    left[side_character] = 28;
    left[side_costume] = 1;
    left[side_port] = 0;
    right[side_character] = 9;
    right[side_costume] = 3;
    right[side_port] = 0xff;
    const auto fight = fight_from_request(request.data(), 0, 7);
    require(fight.id == 7 && fight.stage == budokai3_stage(0), "fight header from request");
    require(fight.sides[0].character == 4 && fight.sides[0].costume == 1 && fight.sides[0].pad == 0, "adult Gohan plays for side one");
    require(fight.sides[1].character == 18 && fight.sides[1].costume == 0 && fight.sides[1].pad == -1, "Raditz is the computer");
    require(budokai3_fighter(13) == 20 && budokai3_fighter(36) == 6 && budokai3_fighter(52) == 35 && budokai3_fighter(200) == 0, "fighter stand-ins");
    require(budokai3_stage(0) == 2 && budokai3_stage(3) == 0 && budokai3_stage(7) == 7 && budokai3_stage(8) == 15 && budokai3_stage(10) == 12,
            "stages by name");
    require(budokai3_stage(99) == 0, "unknown stage");
    require(parse_fight(line(format(fight))).has_value(), "mapped fight is valid on the wire");
    require(!computer_only(request.data()), "a player fight goes to Budokai 3");
    left[side_port] = 0xff;
    require(computer_only(request.data()), "a demo fight stays in Budokai 2");
}

void budokai1_bridge_maps_requests() {
    using namespace openkai2::fight_bridge;
    const Host &host = budokai1_host;
    std::array<uint8_t, 0x80> request{};
    uint8_t *left = request.data() + host.request_header, *right = left + host.request_side;
    left[host.side_character] = 0;
    left[host.side_costume] = 2;
    left[host.side_port] = 0;
    right[host.side_character] = 9;
    right[host.side_port] = 0xff;
    const auto fight = fight_from_request(host, request.data(), 8, 3);
    require(fight.id == 3 && fight.stage == 0, "the Budokai tournament stage plays on Budokai 3's tournament");
    require(fight.sides[0].character == 0 && fight.sides[0].costume == 0 && fight.sides[0].pad == 0, "Goku plays for side one");
    require(fight.sides[1].character == 18 && fight.sides[1].pad == -1, "Raditz is the computer");
    require(budokai3_fighter(host, 13) == 20 && budokai3_fighter(host, 19) == 32 && budokai3_fighter(host, 24) == 5 && budokai3_fighter(host, 25) == 0,
            "Budokai fighter stand-ins");
    require(budokai3_stage(host, 3) == 7 && budokai3_stage(host, 6) == 1 && budokai3_stage(host, 10) == 14 && budokai3_stage(host, 17) == 0,
            "Budokai stages by place");
    require(!computer_only(host, request.data()), "a Budokai player fight goes to Budokai 3");
    left[host.side_port] = 0xff;
    require(computer_only(host, request.data()), "a Budokai demo fight stays in Budokai");
    require(parse_fight(line(format(fight))).has_value(), "mapped Budokai fight is valid on the wire");
}

void bridge_settles_health() {
    using namespace openkai2::fight_bridge;
    const std::array<Health, 2> budokai2{Health{1000.0f, 3000.0f}, Health{2000.0f, 3000.0f}};
    const auto settled = settled_health(Outcome{1, 0, {1500.0f, 0.0f}, {4000.0f, 4000.0f}}, budokai2);
    require(settled[0] == 1125.0f && settled[1] == 0.0f, "winner keeps its share of health");
    require(settled_health(Outcome{1, 1, {0.0f, 0.0f}, {4000.0f, 4000.0f}}, budokai2)[1] == 1.0f, "winner always keeps one point");
    require(losers(Outcome{1, 0, {}, {}}) == std::array<bool, 2>{false, true}, "side two lost");
    require(losers(Outcome{1, -1, {}, {}}) == std::array<bool, 2>{true, true}, "a draw knocks out both");
    require(quote_argument("plain") == "plain" && quote_argument("a b") == "\"a b\"" && quote_argument("x\\\"y") == "\"x\\\\\\\"y\"", "arguments are quoted");
}

void channel_carries_lines() {
    auto listener = openkai2::net::Socket::listen(0, true);
    const uint16_t port = listener.local_port();
    Channel server;
    std::string error;
    require(connect_server(server, port, error), "server connects: " + error);
    Channel host;
    host.attach(listener.accept(5000));
    require(host.connected() && server.connected(), "both ends open");
    require(server.send("ready\n"), "server sends");
    require(host.wait(5000) == std::optional<std::string>("ready"), "host reads ready");
    Fight fight;
    fight.id = 5;
    fight.sides[1].character = 11;
    require(host.send(format(fight)), "host sends fight");
    const auto received = server.wait(5000);
    require(received && parse_fight(*received) && parse_fight(*received)->sides[1].character == 11, "server reads fight");
    host.close();
    for (int i = 0; i < 50 && server.connected(); ++i) server.wait(100);
    require(!server.connected(), "server sees the host leave");
}
}

void story_hands_over() {
    using namespace openkai2::story_host;
    using openkai2::input::pad_masks;
    using openkai2::input::Start;
    using openkai2::input::Cross;
    const View booting{}, title{true, false, false}, menu{false, true, false}, world{false, false, true};
    require(advance(Stage::booting, booting, 0, false).press == 0, "boot waits before pressing Start");
    bool pressed = false;
    for (unsigned frame = 0; frame < 200u; ++frame) pressed |= advance(Stage::booting, booting, frame, false).press == pad_masks[Start];
    require(pressed, "boot presses Start through the intro");
    require(advance(Stage::booting, title, 300, false).stage == Stage::parked, "boot parks at the title menu");
    const View pressScreen{false, false, false, true};
    require(advance(Stage::booting, pressScreen, 300, false).stage == Stage::booting, "boot does not park on the Press Start screen");
    require(advance(Stage::booting, menu, 300, false).stage == Stage::parked, "boot parks at the main menu");
    require(advance(Stage::parked, menu, 5, false).stage == Stage::parked, "parked waits for Budokai 3");
    require(advance(Stage::parked, menu, 5, true).stage == Stage::opening, "story request opens Budokai 2");
    pressed = false;
    for (unsigned frame = 0; frame < 100u; ++frame) pressed |= advance(Stage::opening, menu, frame, false).press == pad_masks[Cross];
    require(pressed, "opening chooses Dragon World from the main menu");
    for (unsigned frame = 0; frame < 100u; ++frame) require(advance(Stage::opening, title, frame, false).press == 0, "the player picks New or Load");
    const View pressStart{false, false, false, true};
    require(advance(Stage::opening, pressStart, 0, false).press == pad_masks[Start], "opening presses Start on the title screen");
    require(advance(Stage::opening, world, 10, false).stage == Stage::story, "Dragon World starts the story");
    require(advance(Stage::story, world, 10, false).stage == Stage::story, "story stays while Dragon World runs");
    const auto back = advance(Stage::story, menu, 10, false);
    require(back.stage == Stage::parked && back.announce, "leaving Dragon World returns to Budokai 3");
    require(advance(Stage::story, title, 10, false).announce, "a game over returns to Budokai 3");
}

void trays_round_trip() {
    using namespace openkai2::story_host;
    std::vector<uint8_t> memory(0x2000000u, 0u);
    const int16_t cells[] = {0, 1, 2, -1};
    for (unsigned cell = 0; cell < 4u; ++cell) std::memcpy(memory.data() + tray_cells + cell * 2u, &cells[cell], 2);
    for (unsigned slot = 0; slot < tray_cell_count * tray_skill_slots; ++slot) {
        const int16_t empty = -1;
        std::memcpy(memory.data() + tray_skills + slot * 2u, &empty, 2);
    }
    const int16_t goku[] = {5, 0, 12, -1, 40, 0, 0};
    std::memcpy(memory.data() + tray_skills, goku, sizeof goku);
    const int16_t vegeta[] = {0, 0, 0, 0, 0, 0, 0};
    std::memcpy(memory.data() + tray_skills + 2u * tray_skill_slots * 2u, vegeta, sizeof vegeta);
    const auto trays = read_trays(memory.data(), memory.size());
    require(trays.size() == 1u && trays.at(0) == std::vector<int16_t>{5, 12, 40}, "only set trays are read, without empty slots");
    const auto text = format_trays(trays);
    require(text == "trays 0=5.12.40", "trays format as one line");
    const auto parsed = parse_trays(text);
    require(parsed && *parsed == trays, "trays parse back");
    require(parse_trays("trays") && parse_trays("trays")->empty(), "an empty trays line clears them");
    for (const char *bad : {"tray 0=1", "trays 0=", "trays =1", "trays 0=1.2.3.4.5.6.7.8", "trays 0=-3", "trays x=1", "trays 0=1..2", "story"})
        require(!parse_trays(bad), std::string("rejects ") + bad);
    require(read_trays(memory.data(), 0x100u).empty(), "short memory reads no trays");
}

int main() {
    try {
        fights_round_trip();
        outcomes_round_trip();
        rejects_bad_lines();
        bridge_maps_requests();
        budokai1_bridge_maps_requests();
        bridge_settles_health();
        channel_carries_lines();
        story_hands_over();
        trays_round_trip();
        std::cout << "Fight link checks passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "Fight link checks failed: " << error.what() << '\n';
        return 1;
    }
}
