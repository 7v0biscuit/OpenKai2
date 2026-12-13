// SPDX-License-Identifier: GPL-3.0-only
#include "emulator/core/iop_cpu.h"
#include "emulator/core/iop_memory.h"
#include "emulator/core/iop_native_modules.h"

#include <cstring>
#include <iostream>
#include <random>
#include <vector>

namespace
{
    using namespace ps2x::iop::detail;

    constexpr uint32_t kWindow = 0x00080000u;
    constexpr uint32_t kWindowSize = 0x00010000u;

    bool sameState(const IopCpuState &left, const IopCpuState &right)
    {
        return left.gpr == right.gpr && left.hi == right.hi && left.lo == right.lo && left.pc == right.pc &&
               left.cop0 == right.cop0 && left.pendingLoad == right.pendingLoad &&
               (!left.pendingLoad || (left.pendingLoadReg == right.pendingLoadReg &&
                                      left.pendingLoadValue == right.pendingLoadValue)) &&
               left.branchPending == right.branchPending &&
               (!left.branchPending || left.branchTarget == right.branchTarget) &&
               left.stopped == right.stopped && left.yielded == right.yielded && left.exception == right.exception;
    }

    IopCpuState randomState(std::mt19937 &random, uint32_t pc)
    {
        IopCpuState state{};
        for (uint32_t reg = 1; reg < 32u; ++reg)
        {
            const uint32_t value = random();
            state.gpr[reg] = (reg & 1u) ? kWindow + 0x4000u + (value & 0x7FFFu) : value;
        }
        state.hi = random();
        state.lo = random();
        state.pc = pc;
        state.cop0[12] = random() & 0x0040FF3Fu;
        state.cop0[13] = random() & 0x0000FF00u;
        state.pendingLoad = (random() & 3u) == 0u;
        state.pendingLoadReg = random() & 31u;
        state.pendingLoadValue = random();
        state.branchPending = (random() & 3u) == 0u;
        state.branchTarget = kWindow + (random() & 0xFFFCu);
        return state;
    }
}

int main()
{
    IopMemory interpreterMemory;
    IopMemory nativeMemory;
    IopCpuCore interpreter(interpreterMemory);
    IopCpuCore native(nativeMemory);
    std::mt19937 random(0x4b414932u);
    std::vector<uint8_t> window(kWindowSize);
    uint64_t handlers = 0;
    uint64_t checks = 0;
    for (uint32_t table = 0; table < kIopNativeTableCount; ++table)
    {
        const IopNativeTable &entries = kIopNativeTables[table];
        for (uint32_t index = 0; index < entries.count; ++index)
        {
            const IopNativePattern &pattern = entries.patterns[index];
            ++handlers;
            for (int round = 0; round < 3; ++round)
            {
                const uint32_t word = pattern.fixed | (random() & entries.mask);
                if (findIopNativeHandler(word) != pattern.handler)
                {
                    std::cerr << "Lookup did not return the handler for 0x" << std::hex << word << '\n';
                    return 1;
                }
                for (auto &byte : window)
                    byte = static_cast<uint8_t>(random());
                if (!interpreterMemory.writeRam(kWindow, window.data(), window.size()) ||
                    !nativeMemory.writeRam(kWindow, window.data(), window.size()))
                {
                    std::cerr << "Could not prepare IOP memory\n";
                    return 1;
                }
                const IopCpuState start = randomState(random, kWindow + 0x8000u);
                IopCpuState expected = start;
                IopCpuState actual = start;
                const bool expectedRunning = interpreter.executeFetchedInstruction(expected, word);
                const bool actualRunning = pattern.handler(native, actual, word);
                const auto left = interpreterMemory.ram().subspan(kWindow, kWindowSize);
                const auto right = nativeMemory.ram().subspan(kWindow, kWindowSize);
                if (expectedRunning != actualRunning || !sameState(expected, actual) ||
                    std::memcmp(left.data(), right.data(), kWindowSize) != 0)
                {
                    std::cerr << "Native IOP handler differs from the interpreter for 0x" << std::hex << word << '\n';
                    return 1;
                }
                ++checks;
            }
        }
    }
    std::cout << "IOP native code matched the interpreter: " << handlers << " handlers from "
              << kIopNativeModuleCount << " modules, " << checks << " checks.\n";
    return 0;
}
