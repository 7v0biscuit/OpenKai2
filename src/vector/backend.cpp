// SPDX-License-Identifier: GPL-3.0-only
#include "vector/backend.h"
#include "runtime/gs/ps2_gif_arbiter.h"
#include "runtime/ps2_memory.h"
#include "runtime/ps2_vu1.h"
#include "vector/pcsx2_bridge.h"
#include "vector/vu1_programs.h"
#include "work_timings.h"
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <mutex>
namespace openkai2 {
namespace {
thread_local bool referenceBackend = false;
enum class Backend { legacy, interpreter, microvu, programs };
Backend backend() {
    if (referenceBackend)
        return Backend::legacy;
    static const Backend selected = [] {
        const char *option = std::getenv("OPENKAI2_VECTOR_BACKEND");
        if (option && std::strcmp(option, "legacy") == 0)
            return Backend::legacy;
        if (option && std::strcmp(option, "interpreter") == 0)
            return Backend::interpreter;
        if (bridgeInitializeNative()) {
            const bool compiled = vu1ProgramCount() > 1u && !(option && std::strcmp(option, "microvu") == 0);
            return compiled ? Backend::programs : Backend::microvu;
        }
        std::cerr << "[vector:engine] backend=legacy native_unavailable=1\n";
        return Backend::legacy;
    }();
    return selected;
}
std::mutex compiledMutex;
uint64_t compiledRuns = 0, recompiledRuns = 0;
void report() {
    const uint64_t total = compiledRuns + recompiledRuns;
    if (total >= 1024u && (total & (total - 1u)) == 0u)
        std::cout << "[vector:compiled] compiled_runs=" << compiledRuns << " microvu_runs=" << recompiledRuns << '\n';
}
void submit(void *context, const uint8_t *packet, uint32_t size) {
    RuntimeWorkTimer graphics(RuntimeWork::path1);
    static_cast<PS2Memory *>(context)->submitGifPacket(GifPathId::Path1, packet, size);
}
}
bool run_vector_backend(VU1State &state, uint8_t *code, uint32_t codeSize, uint8_t *data,
                        uint32_t dataSize, GS &, PS2Memory *memory, uint32_t budget, bool fresh) {
    if (!memory || code != memory->getVU1Code() || codeSize != 0x4000u || dataSize != 0x4000u ||
        backend() == Backend::legacy)
        return false;
    RuntimeWorkTimer work(RuntimeWork::vu1);
    static bool reported = false;
    if (!reported) {
        reported = true;
        std::cout << "[vector:engine] backend=pcsx2-"
                  << (backend() == Backend::microvu    ? "microvu"
                      : backend() == Backend::programs ? "native-programs"
                                                       : "interpreter");
        if (backend() == Backend::programs)
            std::cout << " programs=" << vu1ProgramCount() - 1u;
        std::cout << " source=dcfd663c1903025864a865d3fcf508d0caab70c7\n";
    }
    const uint64_t generation = memory->getVU1CodeGeneration();
    if (backend() == Backend::programs && (fresh || !bridgeBusy())) {
        std::unique_lock lock(compiledMutex);
        const Vu1Program *program = state.dBitEnabled || state.tBitEnabled
                                        ? nullptr
                                        : vu1FindProgram(code, generation, (state.pc & 0x3fffu) >> 3);
        if (program) {
            const uint64_t before = state.cycles;
            const bool finished = vu1RunProgram(*program, state, data, budget, submit, memory);
            const uint64_t used = state.cycles - before;
            if (finished || used >= budget) {
                ++compiledRuns;
                report();
                return true;
            }
            budget -= uint32_t(used);
        }
        fresh = true;
        ++recompiledRuns;
        report();
    }
    bridgeRun(state, code, data, budget, fresh, generation, submit, memory, &state,
              backend() == Backend::interpreter ? VectorEngine::interpreter : VectorEngine::microvu);
    return true;
}
void reset_vector_backend(const void *owner) { bridgeForget(owner); }
VectorReferenceScope::VectorReferenceScope() : previous_(referenceBackend) {
    referenceBackend = true;
}
VectorReferenceScope::~VectorReferenceScope() { referenceBackend = previous_; }
}
