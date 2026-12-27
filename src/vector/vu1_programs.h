// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>
struct VU1State;
struct Vu1Run {
    VU1State &state;
    uint8_t *memory;
    void (*kick)(Vu1Run &, uint32_t address);
    void (*packet)(void *, const uint8_t *, uint32_t);
    void *context;
    uint32_t top, itop, pc;
    int64_t cycles;
    bool finished;
};
struct Vu1Program {
    uint32_t start, count;
    uint64_t first, hash;
    const uint16_t *entries;
    uint32_t entryCount;
    void (*run)(Vu1Run &);
};
uint64_t vu1ProgramHash(const uint8_t *code, uint32_t instructions) noexcept;
const Vu1Program *vu1FindProgram(const uint8_t *code, uint64_t generation, uint32_t pc) noexcept;
uint32_t vu1ProgramCount() noexcept;
const Vu1Program &vu1Program(uint32_t index) noexcept;
bool vu1RunProgram(const Vu1Program &, VU1State &, uint8_t *memory, uint32_t budget,
                   void (*packet)(void *, const uint8_t *, uint32_t), void *context);
