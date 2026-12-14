// SPDX-License-Identifier: GPL-3.0-only
#include "VUops.cpp"
#include "VUmicro.h"
#include "GS.h"
#include "Gif_Unit.h"
#include "MTVU.h"
#include "vector/vu1_native.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <iostream>

namespace {
using Operation = void (*)();
using Registers = void (*)(_VURegsNum *);

template <u32 Lower, u32 Upper, Operation UpperOp, Registers UpperRegs, Operation LowerOp = nullptr,
          Registers LowerRegs = nullptr>
void vu1Pair(VURegs *VU) {
    _VURegsNum lregs{};
    _VURegsNum uregs{};
    VU->VI[REG_TPC].UL += 8;
    if constexpr ((Upper & 0x40000000u) != 0u)
        VU->ebit = 2;
    if constexpr ((Upper & 0x10000000u) != 0u) {
        if (VU0.VI[REG_FBRST].UL & 0x400) {
            VU0.VI[REG_VPU_STAT].UL |= 0x200;
            hwIntcIrq(INTC_VU1);
            VU->ebit = 1;
        }
    }
    if constexpr ((Upper & 0x08000000u) != 0u) {
        if (VU0.VI[REG_FBRST].UL & 0x800) {
            VU0.VI[REG_VPU_STAT].UL |= 0x400;
            hwIntcIrq(INTC_VU1);
            VU->ebit = 1;
        }
    }
    VU->code = Upper;
    UpperRegs(&uregs);
    const u32 cyclesBeforeOp = VU1.cycle - 1;
    _vuTestUpperStalls(VU, &uregs);
    if constexpr ((Upper & 0x80000000u) != 0u) {
        _vuTestPipes(VU);
        if (VU->VIBackupCycles > 0)
            VU->VIBackupCycles -= std::min((u8)(VU1.cycle - cyclesBeforeOp), VU->VIBackupCycles);
        VU->code = Upper;
        UpperOp();
        VU->VI[REG_I].UL = Lower;
        std::memset(&lregs, 0, sizeof(lregs));
    } else {
        VECTOR savedVF;
        VECTOR currentVF;
        REG_VI savedVI;
        REG_VI currentVI;
        int vfreg = 0;
        int vireg = 0;
        int discard = 0;
        VU->code = Lower;
        lregs.cycles = 0;
        LowerRegs(&lregs);
        _vuTestLowerStalls(VU, &lregs);
        _vuTestPipes(VU);
        if (VU->VIBackupCycles > 0)
            VU->VIBackupCycles -= std::min((u8)(VU1.cycle - cyclesBeforeOp), VU->VIBackupCycles);
        if (uregs.VFwrite) {
            if (lregs.VFwrite == uregs.VFwrite)
                discard = 1;
            if (lregs.VFread0 == uregs.VFwrite || lregs.VFread1 == uregs.VFwrite) {
                savedVF = VU->VF[uregs.VFwrite];
                vfreg = uregs.VFwrite;
            }
        }
        if (uregs.VIwrite & (1 << REG_CLIP_FLAG)) {
            if (lregs.VIwrite & (1 << REG_CLIP_FLAG))
                discard = 1;
            if (lregs.VIread & (1 << REG_CLIP_FLAG)) {
                savedVI = VU->VI[REG_CLIP_FLAG];
                vireg = REG_CLIP_FLAG;
            }
        }
        VU->code = Upper;
        UpperOp();
        if (discard == 0) {
            if (vfreg) {
                currentVF = VU->VF[vfreg];
                VU->VF[vfreg] = savedVF;
            }
            if (vireg) {
                currentVI = VU->VI[vireg];
                VU->VI[vireg] = savedVI;
            }
            VU->code = Lower;
            LowerOp();
            if (vfreg)
                VU->VF[vfreg] = currentVF;
            if (vireg)
                VU->VI[vireg] = currentVI;
        }
    }
    if (uregs.pipe == VUPIPE_FMAC || lregs.pipe == VUPIPE_FMAC)
        _vuClearFMAC(VU);
    _vuAddUpperStalls(VU, &uregs);
    _vuAddLowerStalls(VU, &lregs);
    if (VU->branch > 0) {
        if (VU->branch-- == 1) {
            VU->VI[REG_TPC].UL = VU->branchpc;
            if (VU->takedelaybranch) {
                VU->branch = 1;
                VU->branchpc = VU->delaybranchpc;
                VU->takedelaybranch = false;
            }
        }
    }
    if (VU->ebit > 0) {
        if (VU->ebit-- == 1) {
            VU->VIBackupCycles = 0;
            _vuFlushAll(VU);
            VU0.VI[REG_VPU_STAT].UL &= ~0x100;
            vif1Regs.stat.VEW = false;
            if (VU1.xgkickenable)
                _vuXGKICKTransfer(0, true);
            if (INSTANT_VU1)
                VU1.xgkicklastcycle = cpuRegs.cycle;
        }
    }
    if (uregs.pipe == VUPIPE_FMAC || lregs.pipe == VUPIPE_FMAC)
        VU->fmacwritepos = (VU->fmacwritepos + 1) & 3;
}

using Handler = void (*)(VURegs *);
struct Entry {
    u64 pair;
    Handler run;
};
const Entry entries[] = {
#include "vu1_native_pairs.inc"
};
constexpr u32 entryCount =
#include "vu1_native_count.inc"
    ;
static_assert(entryCount <= sizeof(entries) / sizeof(entries[0]));

struct Slot {
    u64 pair = 0;
    Handler run = nullptr;
    bool resolved = false;
};
std::array<Slot, 2048> slots;
u64 nativeSteps = 0, interpretedSteps = 0;

Handler lookup(u64 pair) {
    const Entry *end = entries + entryCount;
    const Entry *found = std::lower_bound(entries, end, pair,
                                          [](const Entry &entry, u64 value) { return entry.pair < value; });
    return found != end && found->pair == pair ? found->run : nullptr;
}

void report(u64 total) {
    if (total < (1ull << 20) || (total & (total - 1)) != 0)
        return;
    std::cout << "[vector:compiled] native_steps=" << nativeSteps
              << " interpreted_steps=" << interpretedSteps << '\n';
}

void step() {
    VU1.VI[REG_TPC].UL &= VU1_PROGMASK;
    const u32 pc = VU1.VI[REG_TPC].UL;
    u64 pair;
    std::memcpy(&pair, VU1.Micro + pc, sizeof(pair));
    Slot &slot = slots[pc >> 3];
    if (!slot.resolved || slot.pair != pair) {
        slot.pair = pair;
        slot.run = lookup(pair);
        slot.resolved = true;
    }
    if (slot.run) {
        VU1.cycle++;
        slot.run(&VU1);
        ++nativeSteps;
    } else {
        vu1Exec(&VU1);
        ++interpretedSteps;
    }
    report(nativeSteps + interpretedSteps);
}

class CompiledVU1 final : public BaseVUmicroCPU {
  public:
    CompiledVU1() {
        m_Idx = 1;
        IsInterpreter = true;
    }
    const char *GetShortName() const override { return "nativeVU1"; }
    const char *GetLongName() const override { return "VU1 Native Programs"; }
    void Shutdown() override {}
    void Reset() override { CpuIntVU1.Reset(); }
    void SetStartPC(u32 startPC) override { CpuIntVU1.SetStartPC(startPC); }
    void Step() override { step(); }
    void Clear(u32, u32) override {}
    void Execute(u32 cycles) override {
        const FPControlRegisterBackup backup(EmuConfig.Cpu.VU1FPCR);
        VU1.VI[REG_TPC].UL <<= 3;
        const u32 start = VU1.cycle;
        while ((VU1.cycle - start) < cycles) {
            if (!(VU0.VI[REG_VPU_STAT].UL & 0x100)) {
                if (VU1.branch == 1) {
                    VU1.VI[REG_TPC].UL = VU1.branchpc;
                    VU1.branch = 0;
                }
                break;
            }
            step();
        }
        VU1.VI[REG_TPC].UL >>= 3;
        VU1.nextBlockCycles = (VU1.cycle - cpuRegs.cycle) + 1;
    }
};
CompiledVU1 compiled;
}

BaseVUmicroCPU *nativeProgramsVU1() { return &compiled; }

namespace openkai2 {
uint32_t vu1_native_handler_count() noexcept { return entryCount; }
bool vu1_native_handler_matches(uint64_t pair) noexcept { return lookup(pair) != nullptr; }
uint32_t vu1_native_pair(uint32_t index, uint64_t &pair) noexcept {
    if (index >= entryCount)
        return 0;
    pair = entries[index].pair;
    return 1;
}
bool vu1_native_matches_interpreter(uint32_t index, uint32_t seed) {
    if (index >= entryCount)
        return false;
    alignas(16) static std::array<u8, 0x4000> code, memory, startMemory, expectedMemory;
    u32 state = seed * 2654435761u + index + 1u;
    const auto next = [&state] {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    };
    VURegs saved = VU1;
    VURegs start;
    std::memset(&start, 0, sizeof(start));
    start.idx = 1;
    for (unsigned i = 1; i < 32; ++i)
        for (unsigned lane = 0; lane < 4; ++lane)
            start.VF[i].UL[lane] = next() & 0x7f7fffffu;
    start.VF[0].f.w = 1.0f;
    for (unsigned i = 1; i < 16; ++i)
        start.VI[i].UL = next() & 0xffffu;
    for (unsigned lane = 0; lane < 4; ++lane)
        start.ACC.UL[lane] = next() & 0x7f7fffffu;
    start.VI[REG_Q].UL = start.q.UL = start.pending_q = 0x3f800000u | (next() & 0x7fffffu);
    start.VI[REG_P].UL = start.p.UL = start.pending_p = 0x3f800000u | (next() & 0x7fffffu);
    start.VI[REG_I].UL = next() & 0x7f7fffffu;
    start.VI[REG_R].UL = 0x3f800000u | (next() & 0x7fffffu);
    start.VI[REG_STATUS_FLAG].UL = start.statusflag = next() & 0xfffu;
    start.VI[REG_MAC_FLAG].UL = start.macflag = next() & 0xffffu;
    start.VI[REG_CLIP_FLAG].UL = start.clipflag = next() & 0xffffffu;
    const u32 pc = (next() & 0x7ffu) << 3;
    start.VI[REG_TPC].UL = pc;
    start.cycle = next();
    for (auto &byte : startMemory)
        byte = u8(next());
    memory = startMemory;
    code.fill(0);
    std::memcpy(code.data() + pc, &entries[index].pair, 8);
    start.Micro = code.data();
    start.Mem = memory.data();
    const u32 status = VU0.VI[REG_VPU_STAT].UL, fbrst = VU0.VI[REG_FBRST].UL;
    VU0.VI[REG_VPU_STAT].UL = 0x100u;
    VU0.VI[REG_FBRST].UL = 0u;
    VU1 = start;
    vu1Exec(&VU1);
    VURegs expected = VU1;
    expectedMemory = memory;
    const u32 expectedStatus = VU0.VI[REG_VPU_STAT].UL;
    memory = startMemory;
    VU0.VI[REG_VPU_STAT].UL = 0x100u;
    VU1 = start;
    VU1.cycle++;
    entries[index].run(&VU1);
    const bool same = std::memcmp(&expected, &VU1, sizeof(VURegs)) == 0 && memory == expectedMemory &&
                      VU0.VI[REG_VPU_STAT].UL == expectedStatus;
    VU1 = saved;
    VU0.VI[REG_VPU_STAT].UL = status;
    VU0.VI[REG_FBRST].UL = fbrst;
    return same;
}
}
