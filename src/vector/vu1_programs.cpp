// SPDX-License-Identifier: GPL-3.0-only
#include "vector/vu1_program_ops.h"
#include <array>
#include <iterator>
#define VU_ALL(x) _mm_castsi128_ps(_mm_set1_epi32(int32_t(x)))
__m128 vuVf0 = _mm_setr_ps(0.0f, 0.0f, 0.0f, 1.0f), vuOne = _mm_set1_ps(1.0f), vuMaximum = VU_ALL(0x7f7fffffu),
       vuMinimum = VU_ALL(0xff7fffffu), vuAbsolute = VU_ALL(0x7fffffffu), vuSign = VU_ALL(0x80000000u);
__m128 vuFixed[3] = {_mm_set1_ps(16.0f), _mm_set1_ps(4096.0f), _mm_set1_ps(32768.0f)};
__m128 vuFloat[3] = {_mm_set1_ps(0.0625f), _mm_set1_ps(0.000244140625f), _mm_set1_ps(0.000030517578125f)};

#include "vu1_programs_table.inc"

uint64_t vu1ProgramHash(const uint8_t *code, uint32_t instructions) noexcept {
    uint64_t hash = 0xcbf29ce484222325ull;
    for (uint32_t i = 0; i < instructions; ++i) {
        uint64_t word;
        std::memcpy(&word, code + size_t(i) * 8u, 8);
        hash = (hash ^ word) * 0x9e3779b97f4a7c15ull;
        hash ^= hash >> 32;
    }
    return hash;
}

const Vu1Program *vu1FindProgram(const uint8_t *code, uint64_t generation, uint32_t pc) noexcept {
    struct Known {
        uint64_t generation = 0;
        const Vu1Program *program = nullptr;
        bool resolved = false;
    };
    static std::array<Known, 2048> known;
    static const uint8_t *source = nullptr;
    if (source != code) {
        known.fill({});
        source = code;
    }
    pc &= 0x7ffu;
    Known &slot = known[pc];
    if (slot.resolved && slot.generation == generation)
        return slot.program;
    if (slot.resolved && slot.program &&
        vu1ProgramHash(code + size_t(slot.program->start) * 8u, slot.program->count) == slot.program->hash) {
        slot.generation = generation;
        return slot.program;
    }
    slot = {generation, nullptr, true};
    uint32_t start = ~0u, count = 0;
    uint64_t hash = 0;
    for (const Vu1Program &program : programs) {
        if (pc < program.start || pc >= program.start + program.count)
            continue;
        bool entry = false;
        for (uint32_t i = 0; i < program.entryCount; ++i)
            entry |= program.entries[i] == pc;
        if (!entry)
            continue;
        uint64_t first;
        std::memcpy(&first, code + size_t(program.start) * 8u, 8);
        if (first != program.first)
            continue;
        if (program.start != start || program.count != count) {
            start = program.start;
            count = program.count;
            hash = vu1ProgramHash(code + size_t(start) * 8u, count);
        }
        if (hash == program.hash) {
            slot.program = &program;
            break;
        }
    }
    return slot.program;
}
uint32_t vu1ProgramCount() noexcept { return uint32_t(std::size(programs)); }
const Vu1Program &vu1Program(uint32_t index) noexcept { return programs[index]; }

namespace {
uint32_t tagBytes(uint64_t tag) {
    const uint32_t loops = tag & 0x7fffu, mode = (tag >> 58) & 3u;
    const uint32_t registers = tag >> 60 ? uint32_t(tag >> 60) : 16u;
    return 16u + 16u * (mode == 0u ? loops * registers : mode == 1u ? (loops * registers + 1u) / 2u : loops);
}
void kick(Vu1Run &run, uint32_t address) {
    if (!run.packet)
        return;
    const uint32_t start = (address & 0x3ffu) * 16u;
    uint32_t bytes = 0;
    uint64_t tag;
    do {
        std::memcpy(&tag, run.memory + ((start + bytes) & 0x3fffu), 8);
        bytes += tagBytes(tag);
        if (bytes >= 0x4000u)
            return;
    } while (!(tag & 0x8000u));
    if (start + bytes <= 0x4000u) {
        run.packet(run.context, run.memory + start, bytes);
        return;
    }
    static thread_local std::array<uint8_t, 0x4000> wrapped;
    std::memcpy(wrapped.data(), run.memory + start, 0x4000u - start);
    std::memcpy(wrapped.data() + 0x4000u - start, run.memory, start + bytes - 0x4000u);
    run.packet(run.context, wrapped.data(), bytes);
}
struct FloatControl {
    const unsigned previous = _mm_getcsr();
    FloatControl() { _mm_setcsr(vectorControl); }
    ~FloatControl() { _mm_setcsr(previous); }
    static constexpr unsigned vectorControl = 0xffc0u;
};
}

bool vu1RunProgram(const Vu1Program &program, VU1State &state, uint8_t *memory, uint32_t budget,
                   void (*packet)(void *, const uint8_t *, uint32_t), void *context) {
    Vu1Run run{state, memory, kick, packet, context, state.top & 0x3ffu, state.itop & 0x3ffu,
               (state.pc & 0x3fffu) >> 3, budget, false};
    {
        const FloatControl control;
        program.run(run);
    }
    state.pc = (run.pc << 3) & 0x3fffu;
    state.cycles += uint64_t(int64_t(budget) - (run.finished && run.cycles < 0 ? 0 : run.cycles));
    state.ebit = run.finished;
    state.stoppedByD = state.stoppedByT = state.haltAfterDelaySlot = state.branchPending = false;
    state.branchDelay = 0;
    return run.finished;
}
