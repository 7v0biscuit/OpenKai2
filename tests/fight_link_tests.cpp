// SPDX-License-Identifier: GPL-3.0-only
#include "fight_link.h"
#include <iostream>
#include <stdexcept>
#include <string>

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
    const Outcome outcome{9, 1, {0.0f, 1234.4f}};
    const auto text = format(outcome);
    require(text == "outcome id=9 winner=1 health=0/1234\n", "outcome text: " + text);
    const auto back = parse_outcome(line(text));
    require(back && back->id == 9 && back->winner == 1 && back->health[1] == 1234.0f, "outcome parses");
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
}

void channel_carries_lines() {
    auto listener = openkai2::net::Socket::listen(0);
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

int main() {
    try {
        fights_round_trip();
        outcomes_round_trip();
        rejects_bad_lines();
        channel_carries_lines();
        std::cout << "Fight link checks passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "Fight link checks failed: " << error.what() << '\n';
        return 1;
    }
}
