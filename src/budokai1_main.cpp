// SPDX-License-Identifier: GPL-3.0-only
#include "budokai15.h"
#include "companion_game.h"
#include "disc_image.h"
#include "ps2_runtime.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <stdexcept>

namespace {
constexpr uint32_t set_double_buffers = 0x101248u, double_buffer_bytes = 0x330u, display_bytes = 0x50u;
constexpr uint64_t frame_1 = 0x4cu, frame_2 = 0x4du, zbuf_1 = 0x4eu, zbuf_2 = 0x4fu, page_mask = 0x1ffu;
PS2Runtime::RecompiledFunction originalSetDoubleBuffers = nullptr;

uint64_t guestDoubleword(const uint8_t *memory, uint32_t address) {
    uint64_t value = 0;
    std::memcpy(&value, memory + address, sizeof value);
    return value;
}

void setPage(uint8_t *memory, uint32_t address, uint64_t page) {
    const uint64_t value = (guestDoubleword(memory, address) & ~page_mask) | page;
    std::memcpy(memory + address, &value, sizeof value);
}

void setFieldDoubleBuffers(uint8_t *memory, R5900Context *context, PS2Runtime *runtime) {
    const uint32_t buffers = getRegU32(context, 4) & 0x1ffffffu;
    originalSetDoubleBuffers(memory, context, runtime);
    const uint32_t height = getRegU32(context, 7) & 0xffffu;
    if (buffers > PS2_RAM_SIZE - double_buffer_bytes || (guestDoubleword(memory, buffers + 8u) & 3u) != 3u) return;
    uint64_t depthPage = 0;
    for (uint32_t offset = display_bytes; offset + 16u <= double_buffer_bytes; offset += 16u) {
        const uint64_t reg = guestDoubleword(memory, buffers + offset + 8u);
        if (reg == zbuf_1 || reg == zbuf_2) depthPage = guestDoubleword(memory, buffers + offset) & page_mask;
    }
    if (!depthPage || depthPage & 1u) return;
    const uint64_t colourPage = depthPage / 2u;
    for (uint32_t offset = 0x10u; offset < display_bytes; offset += 0x28u) {
        if ((guestDoubleword(memory, buffers + offset) & page_mask) == depthPage) setPage(memory, buffers + offset, colourPage);
        uint64_t display = guestDoubleword(memory, buffers + offset + 8u);
        if (((display >> 44u) & 0x7ffu) + 1u != height) continue;
        display = (display & ~(0x7ffull << 44u)) | (uint64_t(height * 2u - 1u) << 44u);
        std::memcpy(memory + buffers + offset + 8u, &display, sizeof display);
    }
    for (uint32_t offset = display_bytes; offset + 16u <= double_buffer_bytes; offset += 16u) {
        const uint64_t reg = guestDoubleword(memory, buffers + offset + 8u);
        if ((reg == frame_1 || reg == frame_2) && (guestDoubleword(memory, buffers + offset) & page_mask) == depthPage)
            setPage(memory, buffers + offset, colourPage);
    }
}

void prepareBudokai1(PS2Runtime &runtime) {
    originalSetDoubleBuffers = runtime.lookupFunction(set_double_buffers);
    if (!originalSetDoubleBuffers || !runtime.replaceFunction(set_double_buffers, setFieldDoubleBuffers))
        throw std::runtime_error("Cannot bind the Budokai display buffers");
}
}

int main(int argc, char *argv[]) {
    openkai2::CompanionGame game;
    game.name = "Budokai";
    game.tag = "budokai1";
    game.mode = "Budokai 1 gameplay";
    game.windowTitle = "OpenKai2 | Dragon Ball Z: Budokai";
    game.executableName = "SLUS_205.91";
    game.executableSha256 = openkai2::budokai1_elf_sha256;
    game.starting = openkai2::discord::Scene::budokai1_start;
    game.playing = openkai2::discord::Scene::budokai1;
    game.cdRead = 0x10d2f0u;
    game.cdSync = 0x10cad0u;
    game.prepare = prepareBudokai1;
    game.variantFlag = "--budokai1.5";
    game.variantMode = "Budokai 1.5 gameplay";
    game.prepareVariant = openkai2::install_budokai15;
    game.variantOverlay = openkai2::draw_budokai15;
    game.highFrameRate.scheduler = 0x1533f0u;
    game.highFrameRate.taskHead = 0x4e8fd8u;
    game.highFrameRate.taskSentinel = 0x4e9030u;
    game.highFrameRate.battlePointer = 0x35e154u;
    game.highFrameRate.battleBytes = 0xe4e0u;
    game.highFrameRate.battleTask = "BTL MAIN";
    game.highFrameRate.drawTask = [](const char *name, uint32_t) {
        std::string lower(name);
        std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        return lower.find("draw") != std::string::npos || lower.find("disp") != std::string::npos || lower == "btbaftscr" ||
               lower == "buf efct";
    };
    return openkai2::run_companion_game(argc, argv, std::move(game));
}
