// Same source in both binaries. Time only the batch, then check the entire output.
#include <citrogx/commands.hpp>
#include <citrogx/gba/tiles.h>
#include <citrogx/parameters.hpp>
#include <citrogx/snes/tiles.hpp>
#include <3ds.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>

namespace {
namespace m = citrogx::native;
constexpr unsigned calls = 512;
alignas(16) std::uint32_t words[392];
alignas(16) std::uint16_t colors[256];
alignas(16) std::uint16_t texels[256];
alignas(16) std::uint32_t palette[256];
alignas(16) std::uint32_t rows[384];
m::Registers registers[16];
m::Look looks[2];
std::uint8_t bytes[m::P_Count];
using Batch = void (*)(unsigned);

[[gnu::noinline]] void material(unsigned n) {
    m::parametersOf(looks[n & 1], registers[n & 15], bytes);
}
[[gnu::noinline]] void upload(unsigned n) {
    rows[1] = n;
    citrogx::Words dst(words, words + 392);
    dst.packedRows(0, 96, rows);
}
[[gnu::noinline]] void gba(unsigned n) {
    colors[1] = std::uint16_t(n);
    cgxGbaPalette(texels, colors, 256);
}
[[gnu::noinline]] void snes(unsigned n) {
    for (unsigned i = 0; i < 256; ++i) palette[i] = citrogx::snes::bgr555(colors[i], n & 15);
}

template <class T> void measure(const char* name, Batch batch, T& output) {
    Batch volatile run = batch;
    std::array<unsigned, 9> times;
    std::uint32_t hash = 2166136261u;
    for (unsigned n = 0; n < 10; ++n) {
        const u64 start = svcGetSystemTick();
        for (unsigned i = 0; i < calls; ++i) run(i + 13*n);
        const u64 ticks = svcGetSystemTick() - start;
        if (n) times[n-1] = unsigned(ticks / calls);
        const auto* data = reinterpret_cast<const unsigned char*>(&output);
        for (unsigned i = 0; i < sizeof(output); ++i) hash = (hash ^ data[i]) * 16777619u;
    }
    std::sort(times.begin(), times.end());
    std::printf(" %-8s %5u %5u %5u  %08lX\n", name, times[0], times[4], times[8],
                static_cast<unsigned long>(hash));
}
}

int main() {
    gfxInitDefault();
    consoleInit(GFX_TOP, nullptr);
    for (unsigned i = 0; i < 256; ++i) colors[i] = std::uint16_t(i * 6151u);
    for (unsigned i = 0; i < 384; ++i) rows[i] = 0x1020304u * i;
    for (unsigned n = 0; n < 16; ++n) {
        for (unsigned c = 0; c < 12; ++c) {
            registers[n].color[c / 4][c % 4] = std::int16_t(301*n - 127*c);
        }
    }
    looks[1].derivedCount = 4;
    for (auto& d : looks[1].derived) d = {12, 15, 0, 64, 0, 0, 0, 0};
#ifdef CITROGX_SCALAR
    std::puts("\n CitroGX 1.1   /   Scalar");
#else
    std::puts("\n CitroGX 1.1   /   ARM11");
#endif
    std::puts("\n 9 batches of 512 calls after warm-up\n System ticks per call\n");
    std::puts(" Routine    Min   Med   Max  Output");
    measure("Material", material, bytes);
    measure("Rows 96", upload, words);
    measure("GBA 256", gba, texels);
    measure("SNES 256", snes, palette);
    std::puts("\n START to exit");
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        gspWaitForVBlank();
    }
    gfxExit();
}
