// SPDX-License-Identifier: GPL-3.0-only
#include "runtime/ps2_vu1.h"
#include "vector/pcsx2_bridge.h"
#include "vector/vu1_programs.h"
#include <array>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

namespace {
using Memory = std::array<uint8_t, 0x4000>;
using Bytes = std::vector<uint8_t>;
const std::vector<std::vector<uint64_t>> programCode = {
#include "vu1_programs_code.inc"
};
constexpr uint32_t budget = 6000u;
uint32_t random_state = 1u;

uint32_t next() {
    random_state ^= random_state << 13;
    random_state ^= random_state >> 17;
    random_state ^= random_state << 5;
    return random_state;
}
float number() {
    const uint32_t bits = (next() & 0x807fffffu) | ((0x7eu + (next() & 3u)) << 23);
    float value;
    std::memcpy(&value, &bits, 4);
    return value;
}
void append(void *context, const uint8_t *packet, uint32_t size) {
    static_cast<Bytes *>(context)->insert(static_cast<Bytes *>(context)->end(), packet, packet + size);
}
std::string difference(const VU1State &expected, const VU1State &actual) {
    std::string text;
    const auto compare = [&text](const char *name, const void *a, const void *b, size_t size) {
        if (std::memcmp(a, b, size) != 0)
            text += std::string(" ") + name;
    };
    compare("vf", expected.vf, actual.vf, sizeof(expected.vf));
    compare("vi", expected.vi, actual.vi, sizeof(expected.vi));
    compare("acc", expected.acc, actual.acc, sizeof(expected.acc));
    compare("q", &expected.q, &actual.q, 4);
    compare("i", &expected.i, &actual.i, 4);
    compare("mac", &expected.mac, &actual.mac, 4);
    compare("clip", &expected.clip, &actual.clip, 4);
    if (expected.pc != actual.pc)
        text += " pc(" + std::to_string(expected.pc) + "/" + std::to_string(actual.pc) + ")";
    return text;
}
}

int main() {
    alignas(16) static Memory code, start, expectedMemory, actualMemory;
    uint32_t finished = 0, checked = 0, failures = 0;
    uint64_t generation = 0;
    for (uint32_t index = 0; index < vu1ProgramCount(); ++index) {
        const Vu1Program &program = vu1Program(index);
        const std::vector<uint64_t> &words = programCode.at(index);
        code.fill(0);
        std::memcpy(code.data() + program.start * 8u, words.data(), words.size() * 8u);
        ++generation;
        for (uint32_t entry = 0; entry < program.entryCount; ++entry) {
            if (!vu1FindProgram(code.data(), generation, program.entries[entry])) {
                std::cerr << "program " << index << " is not found by its code\n";
                ++failures;
                continue;
            }
            for (uint32_t seed = 1; seed <= 4u; ++seed) {
                random_state = (index * 64u + entry * 8u + seed) * 2654435761u | 1u;
                VU1State expected{};
                expected.vf[0][3] = 1.0f;
                for (unsigned i = 1; i < 32u; ++i)
                    for (float &lane : expected.vf[i])
                        lane = number();
                for (unsigned i = 1; i < 16u; ++i)
                    expected.vi[i] = int32_t(next() & 0x1fu);
                for (float &lane : expected.acc)
                    lane = number();
                expected.q = number();
                expected.i = number();
                expected.r = 0x3f800000u;
                expected.top = next() & 0x3ffu;
                expected.itop = next() & 0x3ffu;
                expected.pc = program.entries[entry] * 8u;
                for (size_t i = 0; i < start.size(); i += 4) {
                    const float value = number();
                    std::memcpy(start.data() + i, &value, 4);
                }
                VU1State actual = expected;
                Bytes expectedPackets, actualPackets;
                actualMemory = expectedMemory = start;
                ++checked;
                if (!vu1RunProgram(program, actual, actualMemory.data(), budget, append, &actualPackets))
                    continue;
                bridgeForget();
                bridgeRun(expected, code.data(), expectedMemory.data(), budget * 2u, true, generation, append,
                          &expectedPackets, &expected, VectorEngine::interpreter);
                ++finished;
                std::string text = difference(expected, actual);
                if (expectedMemory != actualMemory)
                    text += " memory";
                if (expectedPackets != actualPackets)
                    text += " packets";
                if (!expected.ebit)
                    text += " end";
                if (!text.empty() && failures++ < 20u)
                    std::cerr << "program " << index << " entry 0x" << std::hex << program.entries[entry] * 8u << std::dec
                              << " seed " << seed << " differs from the interpreter:" << text << '\n';
            }
        }
    }
    std::cout << "VU1 programs: " << vu1ProgramCount() << ", runs: " << checked << ", compared: " << finished
              << ", failures: " << failures << '\n';
    return failures == 0 && finished > 0 ? 0 : 1;
}
